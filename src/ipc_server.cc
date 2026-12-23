#include "ipc_server.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/un.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <iostream>
#include <list>
#include <mutex>
#include <thread>
#include <utility>

#include "platform_compat.h"

namespace vimbrowser {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr size_t kMaxCommand = 1024 * 1024;
constexpr int kCommandPeers = 16;
constexpr int kHealthPeers = 4;

bool Retry() {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

struct Listener {
  int fd = -1;
  std::string path;
  dev_t device = 0;
  ino_t inode = 0;

  ~Listener() {
    // The path may have moved or been rebound while the old server was alive.
    // Keep the original descriptor open until after the identity check.
    struct stat st;
    if (!path.empty() && lstat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode) &&
        st.st_dev == device && st.st_ino == inode) {
      unlink(path.c_str());
    }
    if (fd >= 0) close(fd);
  }

  bool Open(const std::string& name, int backlog) {
    sockaddr_un addr{};
    if (name.size() >= sizeof(addr.sun_path)) {
      errno = ENAMETOOLONG;
      return false;
    }
    fd = SocketCloseOnExec(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || !SetNonblocking(fd)) return false;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, name.c_str(), name.size() + 1);
    // A crashed browser may have left a socket. Never unlink a regular file.
    struct stat st;
    if (lstat(name.c_str(), &st) == 0 && S_ISSOCK(st.st_mode))
      unlink(name.c_str());
    const socklen_t len = offsetof(sockaddr_un, sun_path) + name.size() + 1;
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), len) != 0) return false;
    if (lstat(name.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode)) return false;
    device = st.st_dev;
    inode = st.st_ino;
    path = name;
    return chmod(path.c_str(), 0600) == 0 && listen(fd, backlog) == 0;
  }
};

// Callbacks may race Stop() or outlive a server restart. A locked weak pointer
// keeps both ends alive for one write, never a stale, reused descriptor.
struct Wake {
  int pipe[2] = {-1, -1};
  std::atomic<bool> stopping{false};

  ~Wake() {
    for (int fd : pipe)
      if (fd >= 0) close(fd);
  }

  void Notify() const {
    // EAGAIN means the loop already has a wakeup pending.
    while (write(pipe[1], ".", 1) < 0 && errno == EINTR) {
    }
  }
};

// The only shared per-command state. Do not hold this lock across dispatch,
// socket I/O, JSON serialization of page data or a call into application code.
struct Operation {
  Operation(uint64_t id, const std::string& line) : id(id) {
    const size_t end = line.find(' ');
    name = line.substr(0, std::min(end, size_t{65}));
    if (name.empty() || name.size() > 64 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") !=
            std::string::npos)
      name = "raw";
  }

  const uint64_t id;
  const Clock::time_point began = Clock::now();
  std::string name;
  std::mutex mutex;
  bool dispatched = false;
  bool disconnected = false;
  bool expired = false;
  bool completed = false;
  bool retired = false;
  std::string response;

  std::string Snapshot() {
    std::lock_guard lock(mutex);
    const char* state = completed               ? "completed"
                        : expired && dispatched ? "timeout_outcome_unknown"
                        : retired && dispatched ? "abandoned_outcome_unknown"
                        : retired               ? "cancelled_before_dispatch"
                        : dispatched            ? "in_flight"
                                                : "queued";
    const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - began);
    return "{\"id\":" + std::to_string(id) + ",\"command\":\"" + name +
           "\",\"state\":\"" + state +
           "\",\"age_ms\":" + std::to_string(age.count()) +
           ",\"client_disconnected\":" + (disconnected ? "true" : "false") +
           ",\"deadline_exceeded\":" + (expired ? "true" : "false") + "}";
  }
};

struct Peer {
  enum Phase { kRead, kQueued, kActive, kWrite, kDone };
  Peer(int socket, bool health) : fd(socket), health(health) {}
  ~Peer() { close(fd); }

  const int fd;
  const bool health;
  Phase phase = kRead;
  bool hangup = false;
  bool input_closed = false;
  bool append_lf = false;
  uint64_t order = 0;
  size_t written = 0;
  std::string data;
  Clock::time_point deadline = Clock::now() + Timeout();

  Clock::duration Timeout() const { return health ? 250ms : 2s; }
  size_t ReplySize() const { return data.size() + append_lf; }

  void Send(std::string response) {
    append_lf = response.empty() || response.back() != '\n';
    data = std::move(response);
    deadline = Clock::now() + Timeout();
    phase = kWrite;
    // The reply normally fits in the empty socket buffer. Only poll for
    // POLLOUT after a short write, EAGAIN or the per-turn byte budget.
    Write();
  }

  void Write() {
    // Limit a single turn so even a fast reader of a huge dump cannot starve
    // diagnostics or shutdown.
    constexpr size_t kTurn = 256 * 1024;
    const size_t size = std::min(data.size() - written, kTurn);
    // Keep an exact-size image or document in its original allocation.
    // A partial write can leave only the terminator for the next turn.
    char newline = '\n';
    iovec parts[] = {{data.data() + written, size}, {&newline, 1}};
    msghdr msg{};
    msg.msg_iov = parts;
    msg.msg_iovlen = append_lf && size < kTurn ? 2 : 1;
#ifdef MSG_NOSIGNAL
    const ssize_t n = sendmsg(fd, &msg, MSG_NOSIGNAL);
#else
    const ssize_t n = sendmsg(fd, &msg, 0);
#endif
    if (n <= 0) {
      if (!n || !Retry()) phase = kDone;
      return;
    }
    written += n;
    deadline = Clock::now() + Timeout();
    if (written == ReplySize()) phase = kDone;
  }
};

}  // namespace

struct IpcServer::Transport {
  explicit Transport(const IpcServer& server) : server(server) {}

  const IpcServer& server;
  Listener commands, health;
  std::shared_ptr<Wake> wake = std::make_shared<Wake>();
  std::thread thread;
  std::list<Peer> peers;
  uint64_t sequence = 0;
  std::deque<std::shared_ptr<Operation>> recent;
  Peer* active = nullptr;
  Clock::time_point accept_after{};

  std::string Health() const {
    std::string history = "[", last = "null";
    for (const auto& op : recent) {
      if (history.size() > 1) history += ',';
      last = op->Snapshot();
      history += last;
    }
    return "{\"ok\":true,\"protocol\":1,\"pid\":" + std::to_string(getpid()) +
           ",\"shell_build\":\"" __DATE__ " " __TIME__
           "\",\"serial_queue\":true,\"operation\":" +
           last + ",\"recent_operations\":" + history +
           "],\"history_limit\":16}";
  }

  void Accept(int listener, bool diagnostic) {
    const int fd = AcceptNonblockingCloseOnExec(listener);
    if (fd < 0) {
      // A full descriptor table leaves the listener readable. Continue
      // servicing clients and shutdown while waiting to retry admission.
      if (!Retry() && errno != ECONNABORTED)
        accept_after = Clock::now() + 100ms;
      return;
    }
#if !defined(MSG_NOSIGNAL) && defined(SO_NOSIGPIPE)
    const int yes = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes))) {
      close(fd);
      return;
    }
#endif
    peers.emplace_back(fd, diagnostic);
    // Most callers have already written a complete command. A caller that
    // hasn't sent it yet simply remains in kRead with the original deadline.
    Read(peers.back());
  }

  void Read(Peer& p) {
    char buf[16384];
    const ssize_t n = read(p.fd, buf, sizeof(buf));
    if (n < 0) {
      if (!Retry()) p.phase = Peer::kDone;
      return;
    }
    if (p.health) {
      p.Send(Health());
      return;
    }
    const char* end = std::find(buf, buf + n, '\n');
    if (p.data.size() + (end - buf) > kMaxCommand) {
      p.Send("ERR command too large");
      return;
    }
    p.data.append(buf, end - buf);
    if (n && end == buf + n) return;
    while (!p.data.empty() && p.data.back() == '\r') p.data.pop_back();
    p.phase = p.data.empty() ? Peer::kDone : Peer::kQueued;
    p.order = ++sequence;
    p.deadline = Clock::time_point::max();
  }

  void Dispatch(Peer& p) {
    auto op = std::make_shared<Operation>(p.order, p.data);
    recent.push_back(op);
    if (recent.size() > 16) recent.pop_front();
    if (p.hangup) {
      op->disconnected = op->retired = true;
      p.phase = Peer::kDone;
      return;
    }
    p.phase = Peer::kActive;
    p.deadline = op->began + 35s;
    active = &p;
    std::weak_ptr<Wake> signal = wake;
    auto task = [op, signal, fd = p.fd, line = std::move(p.data),
                 handler = server.handler_] {
      auto channel = signal.lock();
      if (!channel || channel->stopping) return;
      {
        std::lock_guard lock(op->mutex);
        if (op->retired) return;
        if (Clock::now() >= op->began + 35s) {
          channel->Notify();
          return;
        }
        // The loop retires this operation before closing fd. A write half-close
        // signals EOF, not a full hangup, and must still receive its answer.
        pollfd peer{fd, 0, 0};
        if (poll(&peer, 1, 0) >= 0 && PeerClosed(fd, peer.revents)) {
          op->disconnected = true;
          channel->Notify();
          return;
        }
        op->dispatched = true;
      }
      handler(line, [op, signal](std::string answer) {
        {
          std::lock_guard lock(op->mutex);
          if (op->completed) return;
          op->completed = true;
          if (op->retired) return;  // Late completion updates metadata only.
          op->response = std::move(answer);
        }
        if (auto live = signal.lock()) live->Notify();
      });
    };
    if (!server.post_(std::move(task))) {
      p.Send("ERR failed to post ipc command");
      op->retired = true;
      active = nullptr;
    }
  }

  void Advance() {
    if (active) {
      auto& op = *recent.back();
      std::string response;
      {
        std::lock_guard lock(op.mutex);
        op.disconnected |= active->hangup;
        if (!op.completed && (op.dispatched || !op.disconnected)) {
          if (Clock::now() < active->deadline) return;
          op.expired = true;
          op.response = op.dispatched
                            ? "ERR ipc deadline exceeded; dispatched operation "
                              "outcome unknown; do not blindly retry"
                            : "ERR ipc deadline exceeded before dispatch; "
                              "command cancelled";
        }
        op.retired = true;
        response.swap(op.response);
        if (op.disconnected) active->phase = Peer::kDone;
      }
      if (active->phase != Peer::kDone) active->Send(std::move(response));
      active = nullptr;
    }

    // Limit pending replies to this budget plus a single command response.
    size_t buffered = 0;
    for (const auto& p : peers) {
      if (p.phase == Peer::kWrite) buffered += p.ReplySize();
    }
    while (!active && !wake->stopping && buffered < 16 * 1024 * 1024) {
      Peer* next = nullptr;
      for (auto& p : peers) {
        if (p.phase == Peer::kQueued && (!next || p.order < next->order))
          next = &p;
      }
      if (!next) break;
      Dispatch(*next);
    }
  }

  void Loop() {
    while (!wake->stopping) {
      Advance();
      peers.remove_if([](const Peer& p) { return p.phase == Peer::kDone; });
      std::array<pollfd, 3 + kCommandPeers + kHealthPeers> fds;
      fds[0] = {wake->pipe[0], POLLIN, 0};
      fds[1] = {commands.fd, POLLIN, 0};
      fds[2] = {health.fd, POLLIN, 0};
      auto deadline = Clock::time_point::max();
      int clients = 0, diagnostics = 0;
      size_t n = 3;
      for (const auto& p : peers) {
        ++(p.health ? diagnostics : clients);
        const short interest = p.phase == Peer::kRead    ? POLLIN
                               : p.phase == Peer::kWrite ? POLLOUT
                               : p.input_closed          ? 0
                                                         : kIdlePeerEvents;
        fds[n++] = {p.hangup ? -1 : p.fd, interest, 0};
        deadline = std::min(deadline, p.deadline);
      }
      if (Clock::now() < accept_after) {
        fds[1].fd = fds[2].fd = -1;
        deadline = std::min(deadline, accept_after);
      }
      if (clients >= kCommandPeers) fds[1].fd = -1;
      if (diagnostics >= kHealthPeers) fds[2].fd = -1;
      const int timeout =
          deadline == Clock::time_point::max()
              ? -1
              : std::max(0, int(std::chrono::ceil<std::chrono::milliseconds>(
                                    deadline - Clock::now())
                                    .count()));
      if (poll(fds.data(), n, timeout) < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (wake->stopping) break;
      if (fds[0].revents) {
        char buf[128];
        while (read(wake->pipe[0], buf, sizeof(buf)) > 0) {
        }
      }
      n = 3;
      for (auto& p : peers) {
        const short events = fds[n++].revents;
        p.hangup |= PeerClosed(p.fd, events);
        // Reported for as long as it is requested, so ask only once.
        p.input_closed |= (events & POLLHUP) != 0;
        if (p.phase == Peer::kRead || p.phase == Peer::kWrite) {
          if (p.deadline <= Clock::now())
            p.phase = Peer::kDone;
          else if (p.phase == Peer::kRead && events)
            Read(p);
          else if (p.phase == Peer::kWrite && events)
            p.Write();
          if (p.hangup && p.phase != Peer::kQueued) p.phase = Peer::kDone;
        }
      }
      if (fds[1].revents) Accept(commands.fd, false);
      if (fds[2].revents) Accept(health.fd, true);
    }
    if (active) {
      std::lock_guard lock(recent.back()->mutex);
      recent.back()->retired = true;
    }
  }
};

IpcServer::IpcServer(std::string path, Post post, Handler handler)
    : path_(std::move(path)),
      post_(std::move(post)),
      handler_(std::move(handler)) {}

IpcServer::~IpcServer() { Stop(); }

bool IpcServer::Start() {
  if (transport_) return true;
  std::error_code ec;
  std::filesystem::create_directories(
      std::filesystem::path(path_).parent_path(), ec);
  auto t = std::make_unique<Transport>(*this);
  if (!t->commands.Open(path_, kCommandPeers) ||
      !t->health.Open(path_ + ".health", kHealthPeers) ||
      PipeCloseOnExec(t->wake->pipe) != 0 ||
      !SetNonblocking(t->wake->pipe[0]) || !SetNonblocking(t->wake->pipe[1])) {
    std::cerr << "vimbrowser: ipc setup failed: " << std::strerror(errno)
              << '\n';
    return false;
  }
  t->thread = std::thread(&Transport::Loop, t.get());
  transport_ = std::move(t);
  return true;
}

void IpcServer::Stop() {
  if (!transport_) return;
  transport_->wake->stopping = true;
  transport_->wake->Notify();
  transport_->thread.join();
  transport_.reset();
}

}  // namespace vimbrowser
