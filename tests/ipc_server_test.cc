#include "ipc_server.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;
using vimbrowser::IpcServer;

struct Queue {
  std::mutex mutex;
  std::condition_variable ready;
  std::deque<IpcServer::Task> tasks;
  std::atomic<bool> accepting{true};

  bool Post(IpcServer::Task task) {
    if (!accepting) return false;
    std::lock_guard lock(mutex);
    tasks.push_back(std::move(task));
    ready.notify_one();
    return true;
  }

  IpcServer::Task Next() {
    std::unique_lock lock(mutex);
    assert(ready.wait_for(lock, 1500ms, [&] { return !tasks.empty(); }));
    auto task = std::move(tasks.front());
    tasks.pop_front();
    return task;
  }

  void CheckEmpty() {
    std::lock_guard lock(mutex);
    assert(tasks.empty());
  }
};

class Client {
 public:
  Client(const std::string& path, const std::string& bytes) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    assert(path.size() < sizeof(addr.sun_path));
    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    assert(fd_ >= 0);
    assert(connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    Write(bytes);
  }
  ~Client() { close(fd_); }

  void Write(const std::string& bytes) {
    size_t sent = 0;
    while (sent < bytes.size()) {
      auto n = write(fd_, bytes.data() + sent, bytes.size() - sent);
      assert(n > 0);
      sent += n;
    }
  }

  void FinishRequest() { assert(shutdown(fd_, SHUT_WR) == 0); }

  std::string Read(int timeout = 5000) {
    std::string data;
    for (;;) {
      pollfd watch{fd_, POLLIN, 0};
      assert(poll(&watch, 1, timeout) == 1);
      char buf[8192];
      auto n = read(fd_, buf, sizeof(buf));
      assert(n >= 0);
      if (!n) return data;
      data.append(buf, n);
    }
  }

 private:
  int fd_ = socket(AF_UNIX, SOCK_STREAM, 0);
};

bool Contains(const std::string& value, const std::string& part) {
  return value.find(part) != std::string::npos;
}

}  // namespace

int main() {
  char dir[] = "/tmp/vb-ipc-XXXXXX";
  assert(mkdtemp(dir));
  const auto path = std::string(dir) + "/command";
  const auto health = path + ".health";
  Queue ui;
  int executed = 0;
  IpcServer::Reply held;
  IpcServer server(
      path, [&](IpcServer::Task task) { return ui.Post(std::move(task)); },
      [&](const std::string& line, IpcServer::Reply reply) {
        ++executed;
        if (line == "hold")
          held = std::move(reply);
        else if (line == "empty")
          reply({});
        else if (line == "terminated")
          reply(std::string("a\0b\n\n", 5));
        else if (line.starts_with("size "))
          reply(std::string(std::stoul(line.substr(5)), 'r'));
        else if (line == "large")
          reply(std::string(4 * 1024 * 1024, 'r'));
        else if (line.starts_with("max "))
          reply(std::to_string(line.size()));
        else
          reply(line);
      });
  assert(server.Start() && server.Start());
  for (const auto& name : {path, health}) {
    struct stat st;
    assert(stat(name.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  }
  auto status = [&] { return Client(health, "health\n").Read(); };
  assert(Contains(status(), "\"operation\":null"));

  // Incomplete input is never a command, and cannot block another connection.
  {
    Client idle(path, "");
    Client partial(path, "unfin");
    Client stalled_probe(health, "");
    Client eof(path, "status");
    eof.FinishRequest();
    ui.Next()();
    assert(eof.Read() == "status\n");
    assert(Contains(status(), "\"state\":\"completed\""));
    partial.Write("ished\r\nignored\n");
    ui.Next()();
    assert(partial.Read() == "unfinished\n");
    // Both admission and the first read can precede the first byte.
    idle.Write("late");
    idle.FinishRequest();
    ui.Next()();
    assert(idle.Read() == "late\n");
    ui.CheckEmpty();
  }
  {
    Client empty(path, "empty\n");
    ui.Next()();
    assert(empty.Read() == "\n");
    Client terminated(path, "terminated\n");
    ui.Next()();
    assert(terminated.Read() == std::string("a\0b\n\n", 5));
    for (int delta : {-1, 0, 1}) {
      const int size = 256 * 1024 + delta;
      Client boundary(path, "size " + std::to_string(size) + "\n");
      boundary.FinishRequest();
      ui.Next()();
      assert(boundary.Read() == std::string(size, 'r') + '\n');
    }
  }
  {
    Client large(path, "large\n");
    ui.Next()();
    Client small(path, "after\n");
    ui.Next()();
    assert(small.Read() == "after\n");
    assert(large.Read() == std::string(4 * 1024 * 1024, 'r') + '\n');
  }
  // A pending UI task can still be skipped, including on a full disconnect
  // between posting and UI entry. A dispatched operation must finish in order.
  {
    const int before = executed;
    IpcServer::Task cancelled;
    {
      Client peer(path, "mutation\n");
      cancelled = ui.Next();
    }
    cancelled();
    Client next(path, "ok\n");
    ui.Next()();
    assert(next.Read() == "ok\n");
    assert(Contains(status(), "cancelled_before_dispatch"));
    assert(executed == before + 1);
  }
  {
    {
      Client peer(path, "hold\n");
      ui.Next()();
      assert(held);
    }
    Client next(path, "second\n");
    std::string snapshot;
    const auto until = std::chrono::steady_clock::now() + 1s;
    do {
      snapshot = status();
      assert(std::chrono::steady_clock::now() < until);
    } while (!Contains(snapshot,
                       "\"client_disconnected\":true,\"deadline_exceeded\":"
                       "false},\"recent_operations\""));
    assert(Contains(snapshot, "\"state\":\"in_flight\""));
    ui.CheckEmpty();
    held("private data");
    held("duplicate");
    ui.Next()();
    assert(next.Read() == "second\n");
    assert(!Contains(status(), "private data"));
  }
  {
    Client max(path, "max " + std::string(1024 * 1024 - 4, 'x') + '\n');
    ui.Next()();
    assert(max.Read() == "1048576\n");
    Client too_big(path, "max " + std::string(1024 * 1024 - 3, 'x') + '\n');
    assert(too_big.Read().starts_with("ERR command too large"));
    ui.CheckEmpty();
  }
  {
    // A full queue with canceled entries still drains in order. Health has its
    // own admission limit, even while a UI callback is pending.
    Client slow(path, "hold\n");
    ui.Next()();
    std::vector<std::unique_ptr<Client>> burst;
    for (int i = 0; i < 15; ++i) {
      burst.emplace_back(
          std::make_unique<Client>(path, "burst " + std::to_string(i) + "\n"));
    }
    assert(Contains(status(), "in_flight"));
    ui.CheckEmpty();
    for (int i = 1; i < 15; i += 2) burst[i].reset();
    held("all clear");
    assert(slow.Read() == "all clear\n");
    for (int i = 0; i < 15; i += 2) {
      // A client that hung up before the server read its command still gets a
      // UI task, which then does nothing.
      const int before = executed;
      do ui.Next()();
      while (executed == before);
      assert(burst[i]->Read() == "burst " + std::to_string(i) + "\n");
    }
    ui.CheckEmpty();
  }
  for (int i = 0; i < 20; ++i) {
    Client peer(path, "status secret-" + std::to_string(i) + "\n");
    ui.Next()();
    assert(peer.Read().starts_with("status secret-"));
  }
  const auto history = status();
  assert(!Contains(history, "secret") && !Contains(history, "mutation"));
  assert(std::count(history.begin(), history.end(), '{') == 18);
  ui.accepting = false;
  assert(Client(path, "failure\n").Read().starts_with("ERR failed to post"));
  ui.accepting = true;
  {
    Client incomplete(path, "never-finish");
    assert(incomplete.Read(3500).empty());
    ui.CheckEmpty();
  }
  // Stop must not wait for an outstanding callback, and callbacks from an old
  // run cannot complete a command on a reused socket descriptor.
  Client old(path, "hold\n");
  ui.Next()();
  server.Stop();
  server.Stop();
  assert(access(path.c_str(), F_OK) != 0 && access(health.c_str(), F_OK) != 0);
  assert(server.Start());
  Client current(path, "current\n");
  auto task = ui.Next();
  held("late result");
  task();
  assert(current.Read() == "current\n");
  Client abandoned(path, "skipped\n");
  auto late = ui.Next();
  server.Stop();
  const int count = executed;
  late();
  assert(executed == count);
  // A renamed socket and the replacement files at the old paths belong to
  // someone else. Shutdown and a failed restart must leave them alone.
  assert(server.Start());
  const auto moved = path + ".old";
  assert(rename(path.c_str(), moved.c_str()) == 0);
  const int file = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
  assert(file >= 0);
  close(file);
  assert(unlink(health.c_str()) == 0);
  assert(rename(moved.c_str(), health.c_str()) == 0);
  server.Stop();
  assert(!server.Start());
  struct stat replacement;
  assert(lstat(path.c_str(), &replacement) == 0 && S_ISREG(replacement.st_mode));
  assert(lstat(health.c_str(), &replacement) == 0 && S_ISSOCK(replacement.st_mode));
  assert(unlink(health.c_str()) == 0);
  assert(unlink(path.c_str()) == 0);
  assert(rmdir(dir) == 0);
}
