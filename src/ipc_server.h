#pragma once

#include <functional>
#include <memory>
#include <string>

namespace vimbrowser {

// Unix-domain control transport. A single I/O thread runs both sockets. The
// supplied scheduler posts work to the UI queue, where Handler runs serially.
// Wire protocol and cancellation semantics live in docs/ipc.md.
class IpcServer final {
 public:
  using Task = std::function<void()>;
  using Post = std::function<bool(Task)>;
  using Reply = std::function<void(std::string)>;
  using Handler = std::function<void(const std::string&, Reply)>;

  IpcServer(std::string socket_path, Post post, Handler handler);
  ~IpcServer();

  bool Start();
  void Stop();

 private:
  struct Transport;
  const std::string path_;
  const Post post_;
  const Handler handler_;
  std::unique_ptr<Transport> transport_;
};

}  // namespace vimbrowser
