#pragma once

#include <sys/types.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace zordak {

/// POSIX pseudo-terminal: spawns a child on a PTY master, with nonblocking
/// reads, safe writes, window-size updates, and child reaping.
class Pty {
 public:
  enum class ReadStatus {
    Data,        ///< Bytes were appended to the caller's buffer.
    WouldBlock,  ///< No bytes available right now; child may still be running.
    Eof,         ///< Slave side closed (EOF or EIO).
    Error,       ///< Unexpected read error; `error` is set.
  };

  enum class ChildStatus {
    Running,
    Exited,    ///< Normal exit; `exit_code` is valid.
    Signaled,  ///< Terminated by signal; `signal` is valid.
  };

  struct ChildResult {
    ChildStatus status = ChildStatus::Running;
    int exit_code = 0;
    int signal = 0;
  };

  struct Options {
    /// Command and arguments. Empty spawns the user's shell ($SHELL, passwd
    /// fallback, then /bin/sh).
    std::vector<std::string> argv;
    std::uint16_t cols = 80;
    std::uint16_t rows = 24;
    /// Total terminal size in pixels for the PTY winsize.
    std::uint32_t pixel_width = 0;
    std::uint32_t pixel_height = 0;
  };

  Pty() = default;
  ~Pty();

  Pty(Pty&& other) noexcept;
  Pty& operator=(Pty&& other) noexcept;
  Pty(const Pty&) = delete;
  Pty& operator=(const Pty&) = delete;

  /// Spawns the child on a new PTY master fd (nonblocking, close-on-exec).
  /// Sets TERM=xterm-256color and COLORTERM=truecolor for the child.
  [[nodiscard]] bool spawn(const Options& options, std::string& error);

  /// Drains currently available bytes, appending them to `out`. Never blocks.
  [[nodiscard]] ReadStatus drain(std::string& out, std::string& error);

  /// Writes all bytes, retrying EINTR/EAGAIN and partial writes.
  [[nodiscard]] bool write(std::string_view data, std::string& error);

  /// Updates the PTY window size (TIOCSWINSZ).
  [[nodiscard]] bool resize(std::uint16_t cols, std::uint16_t rows, std::uint32_t pixel_width = 0,
                            std::uint32_t pixel_height = 0, std::string* error = nullptr);

  /// Nonblocking child status check (waitpid WNOHANG), reaping the child once
  /// it exits. Results are cached after reaping.
  [[nodiscard]] ChildResult poll_child();

  /// Master fd suitable for poll()/select(); -1 when not open.
  [[nodiscard]] int fd() const { return master_fd_; }
  [[nodiscard]] pid_t pid() const { return child_pid_; }
  [[nodiscard]] bool open() const { return master_fd_ >= 0; }

 private:
  void close_and_reap();
  void record_status(int status);

  int master_fd_ = -1;
  pid_t child_pid_ = -1;
  bool child_reaped_ = false;
  bool eof_ = false;
  ChildResult child_result_{};
};

}  // namespace zordak
