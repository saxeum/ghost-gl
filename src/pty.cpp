#include <zordak/pty.hpp>

#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>

#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif

namespace zordak {
namespace {

std::string default_shell() {
  const char* env_shell = std::getenv("SHELL");
  if (env_shell != nullptr && env_shell[0] != '\0') {
    return env_shell;
  }
  if (const passwd* pw = getpwuid(getuid());
      pw != nullptr && pw->pw_shell != nullptr && pw->pw_shell[0] != '\0') {
    return pw->pw_shell;
  }
  return "/bin/sh";
}

void sleep_ms(int ms) {
  timespec ts{};
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = static_cast<long>(ms % 1000) * 1000000L;
  while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {
  }
}

std::string errno_message(const char* what, int err) {
  return std::string(what) + ": " + std::strerror(err);
}

}  // namespace

Pty::~Pty() { close_and_reap(); }

Pty::Pty(Pty&& other) noexcept
    : master_fd_(other.master_fd_),
      child_pid_(other.child_pid_),
      child_reaped_(other.child_reaped_),
      eof_(other.eof_),
      child_result_(other.child_result_) {
  other.master_fd_ = -1;
  other.child_pid_ = -1;
  other.child_reaped_ = false;
  other.eof_ = false;
  other.child_result_ = {};
}

Pty& Pty::operator=(Pty&& other) noexcept {
  if (this != &other) {
    close_and_reap();
    master_fd_ = other.master_fd_;
    child_pid_ = other.child_pid_;
    child_reaped_ = other.child_reaped_;
    eof_ = other.eof_;
    child_result_ = other.child_result_;
    other.master_fd_ = -1;
    other.child_pid_ = -1;
    other.child_reaped_ = false;
    other.eof_ = false;
    other.child_result_ = {};
  }
  return *this;
}

bool Pty::spawn(const Options& options, std::string& error) {
  if (master_fd_ >= 0 || child_pid_ > 0) {
    error = "pty is already open";
    return false;
  }

  std::vector<std::string> argv = options.argv;
  if (argv.empty()) {
    argv.push_back(default_shell());
  }
  if (argv[0].empty()) {
    error = "pty command is empty";
    return false;
  }
  std::vector<char*> cargv;
  cargv.reserve(argv.size() + 1);
  for (std::string& arg : argv) {
    cargv.push_back(arg.data());
  }
  cargv.push_back(nullptr);

  winsize ws{};
  ws.ws_col = options.cols == 0 ? 1 : options.cols;
  ws.ws_row = options.rows == 0 ? 1 : options.rows;
  ws.ws_xpixel =
      static_cast<decltype(ws.ws_xpixel)>(std::min<std::uint32_t>(options.pixel_width, 65535u));
  ws.ws_ypixel =
      static_cast<decltype(ws.ws_ypixel)>(std::min<std::uint32_t>(options.pixel_height, 65535u));

  int master = -1;
  const pid_t pid = forkpty(&master, nullptr, nullptr, &ws);
  if (pid < 0) {
    error = errno_message("forkpty", errno);
    return false;
  }
  if (pid == 0) {
    setenv("TERM", "xterm-256color", 1);
    setenv("COLORTERM", "truecolor", 1);
    execvp(cargv[0], cargv.data());
    _exit(127);
  }

  const int flags = fcntl(master, F_GETFL, 0);
  if (flags < 0 || fcntl(master, F_SETFL, flags | O_NONBLOCK) < 0) {
    error = errno_message("fcntl(O_NONBLOCK)", errno);
    ::close(master);
    kill(pid, SIGKILL);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
    }
    return false;
  }
  const int fd_flags = fcntl(master, F_GETFD, 0);
  if (fd_flags >= 0) {
    fcntl(master, F_SETFD, fd_flags | FD_CLOEXEC);
  }

  master_fd_ = master;
  child_pid_ = pid;
  child_reaped_ = false;
  eof_ = false;
  child_result_ = {};
  return true;
}

Pty::ReadStatus Pty::drain(std::string& out, std::string& error) {
  if (master_fd_ < 0) {
    error = "pty is not open";
    return ReadStatus::Error;
  }
  bool got_data = false;
  for (;;) {
    char buffer[4096];
    const ssize_t n = ::read(master_fd_, buffer, sizeof(buffer));
    if (n > 0) {
      out.append(buffer, static_cast<std::size_t>(n));
      got_data = true;
      continue;
    }
    if (n == 0) {
      eof_ = true;
      break;
    }
    if (errno == EINTR) {
      continue;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      break;
    }
    // Linux PTY masters report EIO once the slave side is closed.
    if (errno == EIO) {
      eof_ = true;
      break;
    }
    error = errno_message("pty read", errno);
    return ReadStatus::Error;
  }
  if (got_data) {
    return ReadStatus::Data;
  }
  if (eof_) {
    return ReadStatus::Eof;
  }
  return ReadStatus::WouldBlock;
}

bool Pty::write(std::string_view data, std::string& error) {
  if (master_fd_ < 0) {
    error = "pty is not open";
    return false;
  }
  std::size_t offset = 0;
  while (offset < data.size()) {
    const ssize_t n = ::write(master_fd_, data.data() + offset, data.size() - offset);
    if (n > 0) {
      offset += static_cast<std::size_t>(n);
      continue;
    }
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      pollfd pfd{};
      pfd.fd = master_fd_;
      pfd.events = POLLOUT;
      const int ready = poll(&pfd, 1, -1);
      if (ready < 0) {
        if (errno == EINTR) {
          continue;
        }
        error = errno_message("poll(pty write)", errno);
        return false;
      }
      if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        error = "pty closed while writing";
        return false;
      }
      continue;
    }
    if (n == 0) {
      error = "pty write returned 0";
      return false;
    }
    error = errno_message("pty write", errno);
    return false;
  }
  return true;
}

bool Pty::resize(std::uint16_t cols, std::uint16_t rows, std::uint32_t pixel_width,
                 std::uint32_t pixel_height, std::string* error) {
  if (master_fd_ < 0) {
    if (error != nullptr) {
      *error = "pty is not open";
    }
    return false;
  }
  winsize ws{};
  ws.ws_col = cols == 0 ? 1 : cols;
  ws.ws_row = rows == 0 ? 1 : rows;
  ws.ws_xpixel = static_cast<decltype(ws.ws_xpixel)>(std::min<std::uint32_t>(pixel_width, 65535u));
  ws.ws_ypixel = static_cast<decltype(ws.ws_ypixel)>(std::min<std::uint32_t>(pixel_height, 65535u));
  if (ioctl(master_fd_, TIOCSWINSZ, &ws) != 0) {
    if (error != nullptr) {
      *error = errno_message("ioctl(TIOCSWINSZ)", errno);
    }
    return false;
  }
  return true;
}

void Pty::record_status(int status) {
  if (WIFEXITED(status)) {
    child_result_.status = ChildStatus::Exited;
    child_result_.exit_code = WEXITSTATUS(status);
    child_result_.signal = 0;
  } else if (WIFSIGNALED(status)) {
    child_result_.status = ChildStatus::Signaled;
    child_result_.exit_code = 0;
    child_result_.signal = WTERMSIG(status);
  }
}

Pty::ChildResult Pty::poll_child() {
  if (child_pid_ <= 0 || child_reaped_) {
    return child_result_;
  }
  int status = 0;
  pid_t result = -1;
  do {
    result = waitpid(child_pid_, &status, WNOHANG);
  } while (result < 0 && errno == EINTR);
  if (result == child_pid_) {
    child_reaped_ = true;
    record_status(status);
  } else if (result < 0 && errno == ECHILD) {
    child_reaped_ = true;
    child_result_.status = ChildStatus::Exited;
    child_result_.exit_code = -1;
  }
  return child_result_;
}

void Pty::close_and_reap() {
  if (master_fd_ >= 0) {
    ::close(master_fd_);
    master_fd_ = -1;
  }
  eof_ = false;
  if (child_pid_ <= 0 || child_reaped_) {
    child_pid_ = -1;
    return;
  }

  int status = 0;
  pid_t result = -1;
  const auto try_reap = [&]() {
    do {
      result = waitpid(child_pid_, &status, WNOHANG);
    } while (result < 0 && errno == EINTR);
  };
  try_reap();
  if (result == 0) {
    kill(child_pid_, SIGHUP);
    for (int i = 0; i < 20 && result == 0; ++i) {
      sleep_ms(10);
      try_reap();
    }
  }
  if (result == 0) {
    kill(child_pid_, SIGTERM);
    for (int i = 0; i < 20 && result == 0; ++i) {
      sleep_ms(10);
      try_reap();
    }
  }
  if (result == 0) {
    kill(child_pid_, SIGKILL);
    do {
      result = waitpid(child_pid_, &status, 0);
    } while (result < 0 && errno == EINTR);
  }
  if (result == child_pid_) {
    child_reaped_ = true;
    record_status(status);
  } else if (result < 0 && errno == ECHILD) {
    child_reaped_ = true;
  }
  child_pid_ = -1;
}

}  // namespace zordak
