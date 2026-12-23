// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MEDIA_WEBRTC_WEBRTC_EVENT_LOG_MANAGER_H_
#define CHROME_BROWSER_MEDIA_WEBRTC_WEBRTC_EVENT_LOG_MANAGER_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <optional>
#include <string>
#include <utility>

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/peer_connection_tracker_host_observer.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_process_host_observer.h"
#include "content/public/browser/webrtc_event_logger.h"

namespace webrtc_event_logging {

// Writes the WebRTC event logs and DataChannel logs which the user asks for on
// chrome://webrtc-internals to local files.
//
// Lives on the UI thread. The files are only touched on `file_task_runner_`,
// which gets no work unless one of the two kinds of logging is enabled.
class WebRtcEventLogManager final
    : public content::RenderProcessHostObserver,
      public content::PeerConnectionTrackerHostObserver,
      public content::WebRtcEventLogger {
 public:
  WebRtcEventLogManager();
  WebRtcEventLogManager(const WebRtcEventLogManager&) = delete;
  WebRtcEventLogManager& operator=(const WebRtcEventLogManager&) = delete;
  ~WebRtcEventLogManager() override;

  // content::PeerConnectionTrackerHostObserver:
  void OnPeerConnectionAdded(content::GlobalRenderFrameHostId frame_id,
                             int lid,
                             base::ProcessId pid,
                             const std::string& url,
                             const std::string& rtc_configuration) override;
  void OnPeerConnectionRemoved(content::GlobalRenderFrameHostId frame_id,
                               int lid) override;
  void OnPeerConnectionUpdated(content::GlobalRenderFrameHostId frame_id,
                               int lid,
                               const std::string& type,
                               const std::string& value) override;
  void OnWebRtcEventLogWrite(content::GlobalRenderFrameHostId frame_id,
                             int lid,
                             const std::string& message) override;
  void OnWebRtcDataChannelLogWrite(content::GlobalRenderFrameHostId frame_id,
                                   int lid,
                                   const std::string& message) override;

  // content::WebRtcEventLogger:
  void EnableLocalLogging(const base::FilePath& base_path) override;
  void DisableLocalLogging() override;
  void EnableDataChannelLogging(const base::FilePath& base_path) override;
  void DisableDataChannelLogging() override;

 private:
  class LogFile;

  // A peer connection: its frame, and its ID within the renderer process.
  using Key = std::pair<content::GlobalRenderFrameHostId, int>;

  enum class LogType { kEvent, kDataChannel };

  // A log being written for one peer connection.
  struct Log;
  struct PeerConnectionLogs;

  // Set while the corresponding type of logging is enabled.
  struct Session {
    base::FilePath base_path;
    // Counts the active logs for kEvent, and all the logs created since
    // logging was enabled for kDataChannel.
    size_t num_logs = 0;
  };

  // content::RenderProcessHostObserver:
  void RenderProcessExited(
      content::RenderProcessHost* host,
      const content::ChildProcessTerminationInfo& info) override;
  void RenderProcessHostDestroyed(content::RenderProcessHost* host) override;

  std::optional<Session>& GetSession(LogType type);
  static std::optional<Log>& GetLog(PeerConnectionLogs& logs, LogType type);

  void Enable(LogType type, const base::FilePath& base_path);
  void Disable(LogType type);

  void MaybeStartLog(LogType type, const Key& key, PeerConnectionLogs& logs);

  // Closes the log, if there is one, and returns whether the renderer is still
  // sending its contents. Used alone once the peer connection is gone.
  bool CloseLog(LogType type, PeerConnectionLogs& logs);

  // Closes the log and tells the renderer to stop sending its contents. Must
  // not be called while the frame's document is being destroyed.
  void StopLog(LogType type, const Key& key, PeerConnectionLogs& logs);

  void Write(LogType type, const Key& key, const std::string& message);

  // Replies from the log file.
  void OnLogOpened(LogType type, Key key, uint64_t id, bool success);
  void OnLogWritten(LogType type, Key key, uint64_t id, bool can_continue);

  // Returns the logs of `key` if its log of `type` is still the one with `id`.
  PeerConnectionLogs* FindCurrentLog(LogType type, const Key& key, uint64_t id);

  void RemoveProcess(content::RenderProcessHost* host);

  const scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  std::optional<Session> event_session_;
  std::optional<Session> data_channel_session_;

  // Every live peer connection, whether or not anything is being logged.
  std::map<Key, PeerConnectionLogs> peer_connections_;

  uint64_t next_log_id_ = 1;

  // The processes which have, or have had, peer connections.
  base::ScopedMultiSourceObservation<content::RenderProcessHost,
                                     content::RenderProcessHostObserver>
      process_observations_{this};

  base::WeakPtrFactory<WebRtcEventLogManager> weak_factory_{this};
};

}  // namespace webrtc_event_logging

#endif  // CHROME_BROWSER_MEDIA_WEBRTC_WEBRTC_EVENT_LOG_MANAGER_H_
