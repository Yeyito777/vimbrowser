#pragma once

// Platform adapters preserve close-on-exec semantics for the shared Unix IPC
// implementation. Darwin lacks SOCK_CLOEXEC and accept4(), so apply FD_CLOEXEC
// explicitly there instead of weakening behavior or redefining system APIs.

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

inline bool SetNonblocking(int fd) {
  const int flags = fcntl(fd, F_GETFL);
  return flags >= 0 && ((flags & O_NONBLOCK) ||
                        fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}

#if defined(__APPLE__)
inline int SetCloseOnExecOrClose(int fd) {
  if (fd < 0) {
    return fd;
  }
  const int flags = fcntl(fd, F_GETFD);
  if (flags >= 0 && fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0) {
    return fd;
  }
  const int error = errno;
  close(fd);
  errno = error;
  return -1;
}
#endif

inline int SocketCloseOnExec(int domain, int type, int protocol) {
#if defined(__APPLE__)
  return SetCloseOnExecOrClose(socket(domain, type, protocol));
#else
  return socket(domain, type | SOCK_CLOEXEC, protocol);
#endif
}

inline int AcceptNonblockingCloseOnExec(int fd) {
#if defined(__APPLE__)
  const int peer = SetCloseOnExecOrClose(accept(fd, nullptr, nullptr));
  if (peer < 0 || SetNonblocking(peer)) return peer;
  const int error = errno;
  close(peer);
  errno = error;
  return -1;
#else
  return accept4(fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
#endif
}

inline int PipeCloseOnExec(int fds[2]) {
#if defined(__APPLE__)
  if (pipe(fds) != 0) {
    return -1;
  }
  if (SetCloseOnExecOrClose(fds[0]) < 0) {
    const int error = errno;
    close(fds[1]);
    fds[0] = fds[1] = -1;
    errno = error;
    return -1;
  }
  if (SetCloseOnExecOrClose(fds[1]) < 0) {
    const int error = errno;
    close(fds[0]);
    fds[0] = fds[1] = -1;
    errno = error;
    return -1;
  }
  return 0;
#else
  return pipe2(fds, O_CLOEXEC);
#endif
}

// Whether a stream peer closed both directions. A peer that only finished
// sending still waits for its answer. Linux raises POLLHUP for a full close
// alone and reports it unasked. Darwin also raises it for a write half-close,
// and only when some event is requested; there, only a full close detaches the
// peer address.
#if defined(__APPLE__)
inline constexpr short kIdlePeerEvents = POLLHUP;
inline bool PeerClosed(int fd, short revents) {
  sockaddr_storage peer;
  socklen_t size = sizeof(peer);
  return (revents & (POLLERR | POLLNVAL)) ||
         getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &size) != 0;
}
#else
inline constexpr short kIdlePeerEvents = 0;
inline bool PeerClosed(int, short revents) {
  return revents & (POLLHUP | POLLERR | POLLNVAL);
}
#endif
