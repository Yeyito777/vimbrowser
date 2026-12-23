// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/media/webrtc/webrtc_event_log_manager.h"

#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/logging.h"
#include "base/strings/stringprintf.h"
#include "base/task/thread_pool.h"
#include "base/threading/sequence_bound.h"
#include "base/time/time.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"

namespace webrtc_event_logging {

namespace {

constexpr size_t kMaxEventLogBytes = 60'000'000;
constexpr size_t kMaxDataChannelLogBytes = 100'000'000;

// At most this many event logs are active at a time, and at most this many
// DataChannel logs are created each time logging is enabled.
constexpr size_t kMaxLogs = 5;

constexpr int kEventLogOutputPeriodMs = 5000;

// [user_defined]_[date]_[time]_[render_process_id]_[lid].log
base::FilePath GetLogPath(const base::FilePath& base_path,
                          int render_process_id,
                          int lid) {
  const std::string timestamp = base::UnlocalizedTimeFormatWithPattern(
      base::Time::Now(), "yyyyMMdd_HHmm");
  return base_path.InsertBeforeExtension(FILE_PATH_LITERAL("_"))
      .AddExtension(FILE_PATH_LITERAL("log"))
      .InsertBeforeExtensionASCII(base::StringPrintf(
          "%s_%d_%d", timestamp.c_str(), render_process_id, lid));
}

}  // namespace

// Lives on `file_task_runner_`.
class WebRtcEventLogManager::LogFile {
 public:
  LogFile(const base::FilePath& path, size_t max_bytes)
      : path_(path), remaining_bytes_(max_bytes) {}
  LogFile(const LogFile&) = delete;
  LogFile& operator=(const LogFile&) = delete;
  ~LogFile() = default;

  bool Open() {
    path_ = base::GetUniquePath(path_);
    if (path_.empty()) {
      return false;
    }
    file_.Initialize(path_, base::File::FLAG_CREATE | base::File::FLAG_WRITE);
    if (!file_.IsValid()) {
      LOG(WARNING) << "Couldn't open " << path_ << " for logging.";
      return false;
    }
    return true;
  }

  // Returns whether the log can take more messages.
  bool Write(const std::string& message) {
    if (!file_.IsValid() || message.size() > remaining_bytes_) {
      // Messages may still arrive after a failure, until the manager hears of
      // it. A full file stays closed, so that it does not get later messages.
      file_.Close();
      return false;
    }
    if (!file_.WriteAtCurrentPosAndCheck(base::as_byte_span(message))) {
      LOG(WARNING) << "Couldn't write to " << path_ << ".";
      file_.Close();
      base::DeleteFile(path_);
      return false;
    }
    remaining_bytes_ -= message.size();
    return remaining_bytes_ > 0;
  }

 private:
  base::FilePath path_;
  size_t remaining_bytes_;
  base::File file_;
};

struct WebRtcEventLogManager::Log {
  // Tells this log's replies apart from those of an earlier, stopped log.
  uint64_t id = 0;
  // Whether the renderer has been told to send the log's contents.
  bool receiving = false;
  base::SequenceBound<LogFile> file;
};

struct WebRtcEventLogManager::PeerConnectionLogs {
  std::optional<Log> event;
  std::optional<Log> data_channel;
};

WebRtcEventLogManager::WebRtcEventLogManager()
    : file_task_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
           base::ThreadPolicy::PREFER_BACKGROUND,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN})) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
}

WebRtcEventLogManager::~WebRtcEventLogManager() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
}

void WebRtcEventLogManager::OnPeerConnectionAdded(
    content::GlobalRenderFrameHostId frame_id,
    int lid,
    base::ProcessId pid,
    const std::string& url,
    const std::string& rtc_configuration) {
  auto* host = content::RenderProcessHost::FromID(frame_id.child_id);
  if (!host) {
    return;  // The process died before this notification was handled.
  }
  if (!process_observations_.IsObservingSource(host)) {
    process_observations_.AddObservation(host);
  }

  const auto [it, inserted] = peer_connections_.try_emplace(Key(frame_id, lid));
  if (inserted) {
    MaybeStartLog(LogType::kEvent, it->first, it->second);
    MaybeStartLog(LogType::kDataChannel, it->first, it->second);
  }
}

void WebRtcEventLogManager::OnPeerConnectionRemoved(
    content::GlobalRenderFrameHostId frame_id,
    int lid) {
  auto it = peer_connections_.find(Key(frame_id, lid));
  if (it == peer_connections_.end()) {
    return;
  }
  // This may be called from the destructor of the document's tracker host, so
  // the frame must not be used.
  CloseLog(LogType::kEvent, it->second);
  CloseLog(LogType::kDataChannel, it->second);
  peer_connections_.erase(it);
}

void WebRtcEventLogManager::OnPeerConnectionUpdated(
    content::GlobalRenderFrameHostId frame_id,
    int lid,
    const std::string& type,
    const std::string& value) {
  if (type != "stop") {
    return;
  }
  // A stopped peer connection has nothing more to log, so forget about it.
  auto it = peer_connections_.find(Key(frame_id, lid));
  if (it == peer_connections_.end()) {
    return;
  }
  StopLog(LogType::kEvent, it->first, it->second);
  StopLog(LogType::kDataChannel, it->first, it->second);
  peer_connections_.erase(it);
}

void WebRtcEventLogManager::OnWebRtcEventLogWrite(
    content::GlobalRenderFrameHostId frame_id,
    int lid,
    const std::string& message) {
  Write(LogType::kEvent, {frame_id, lid}, message);
}

void WebRtcEventLogManager::OnWebRtcDataChannelLogWrite(
    content::GlobalRenderFrameHostId frame_id,
    int lid,
    const std::string& message) {
  Write(LogType::kDataChannel, {frame_id, lid}, message);
}

void WebRtcEventLogManager::EnableLocalLogging(
    const base::FilePath& base_path) {
  Enable(LogType::kEvent, base_path);
}

void WebRtcEventLogManager::DisableLocalLogging() {
  Disable(LogType::kEvent);
}

void WebRtcEventLogManager::EnableDataChannelLogging(
    const base::FilePath& base_path) {
  Enable(LogType::kDataChannel, base_path);
}

void WebRtcEventLogManager::DisableDataChannelLogging() {
  Disable(LogType::kDataChannel);
}

void WebRtcEventLogManager::RenderProcessExited(
    content::RenderProcessHost* host,
    const content::ChildProcessTerminationInfo& info) {
  RemoveProcess(host);
}

void WebRtcEventLogManager::RenderProcessHostDestroyed(
    content::RenderProcessHost* host) {
  RemoveProcess(host);
}

std::optional<WebRtcEventLogManager::Session>&
WebRtcEventLogManager::GetSession(LogType type) {
  return type == LogType::kEvent ? event_session_ : data_channel_session_;
}

// static
std::optional<WebRtcEventLogManager::Log>& WebRtcEventLogManager::GetLog(
    PeerConnectionLogs& logs,
    LogType type) {
  return type == LogType::kEvent ? logs.event : logs.data_channel;
}

void WebRtcEventLogManager::Enable(LogType type,
                                   const base::FilePath& base_path) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  DCHECK(!base_path.empty());
  std::optional<Session>& session = GetSession(type);
  if (session) {
    return;
  }
  session.emplace().base_path = base_path;
  for (auto& [key, logs] : peer_connections_) {
    MaybeStartLog(type, key, logs);
  }
}

void WebRtcEventLogManager::Disable(LogType type) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  for (auto& [key, logs] : peer_connections_) {
    StopLog(type, key, logs);
  }
  GetSession(type).reset();
}

void WebRtcEventLogManager::MaybeStartLog(LogType type,
                                          const Key& key,
                                          PeerConnectionLogs& logs) {
  std::optional<Session>& session = GetSession(type);
  std::optional<Log>& log = GetLog(logs, type);
  if (!session || session->num_logs >= kMaxLogs || log) {
    return;
  }
  ++session->num_logs;

  const auto& [frame_id, lid] = key;
  log.emplace();
  log->id = next_log_id_++;
  log->file = base::SequenceBound<LogFile>(
      file_task_runner_,
      GetLogPath(session->base_path, frame_id.child_id.GetUnsafeValue(), lid),
      type == LogType::kEvent ? kMaxEventLogBytes : kMaxDataChannelLogBytes);
  log->file.AsyncCall(&LogFile::Open)
      .Then(base::BindOnce(&WebRtcEventLogManager::OnLogOpened,
                           weak_factory_.GetWeakPtr(), type, key, log->id));
}

bool WebRtcEventLogManager::CloseLog(LogType type, PeerConnectionLogs& logs) {
  std::optional<Log>& log = GetLog(logs, type);
  if (!log) {
    return false;
  }
  const bool was_receiving = log->receiving;
  log.reset();
  if (type == LogType::kEvent) {
    --GetSession(type)->num_logs;
  }
  return was_receiving;
}

void WebRtcEventLogManager::StopLog(LogType type,
                                    const Key& key,
                                    PeerConnectionLogs& logs) {
  if (!CloseLog(type, logs)) {
    return;
  }
  if (auto* frame = content::RenderFrameHost::FromID(key.first)) {
    if (type == LogType::kEvent) {
      frame->DisableWebRtcEventLogOutput(key.second);
    } else {
      frame->DisableWebRtcDataChannelLogOutput(key.second);
    }
  }
}

void WebRtcEventLogManager::Write(LogType type,
                                  const Key& key,
                                  const std::string& message) {
  auto it = peer_connections_.find(key);
  if (it == peer_connections_.end()) {
    return;
  }
  std::optional<Log>& log = GetLog(it->second, type);
  if (!log) {
    return;
  }
  log->file.AsyncCall(&LogFile::Write)
      .WithArgs(message)
      .Then(base::BindOnce(&WebRtcEventLogManager::OnLogWritten,
                           weak_factory_.GetWeakPtr(), type, key, log->id));
}

void WebRtcEventLogManager::OnLogOpened(LogType type,
                                        Key key,
                                        uint64_t id,
                                        bool success) {
  PeerConnectionLogs* logs = FindCurrentLog(type, key, id);
  if (!logs) {
    return;
  }
  if (!success) {
    CloseLog(type, *logs);
    if (type == LogType::kDataChannel) {
      // No file was created, so it does not count against the limit.
      --GetSession(type)->num_logs;
    }
    return;
  }

  GetLog(*logs, type)->receiving = true;
  if (auto* frame = content::RenderFrameHost::FromID(key.first)) {
    if (type == LogType::kEvent) {
      frame->EnableWebRtcEventLogOutput(key.second, kEventLogOutputPeriodMs);
    } else {
      frame->EnableWebRtcDataChannelLogOutput(key.second);
    }
  }
}

void WebRtcEventLogManager::OnLogWritten(LogType type,
                                         Key key,
                                         uint64_t id,
                                         bool can_continue) {
  if (can_continue) {
    return;
  }
  if (PeerConnectionLogs* logs = FindCurrentLog(type, key, id)) {
    StopLog(type, key, *logs);
  }
}

WebRtcEventLogManager::PeerConnectionLogs*
WebRtcEventLogManager::FindCurrentLog(LogType type,
                                      const Key& key,
                                      uint64_t id) {
  auto it = peer_connections_.find(key);
  if (it == peer_connections_.end()) {
    return nullptr;
  }
  const std::optional<Log>& log = GetLog(it->second, type);
  return log && log->id == id ? &it->second : nullptr;
}

void WebRtcEventLogManager::RemoveProcess(content::RenderProcessHost* host) {
  if (!process_observations_.IsObservingSource(host)) {
    return;
  }
  process_observations_.RemoveObservation(host);

  const content::ChildProcessId process_id = host->GetID();
  for (auto it = peer_connections_.begin(); it != peer_connections_.end();) {
    if (it->first.first.child_id == process_id) {
      CloseLog(LogType::kEvent, it->second);
      CloseLog(LogType::kDataChannel, it->second);
      it = peer_connections_.erase(it);
    } else {
      ++it;
    }
  }
}

}  // namespace webrtc_event_logging
