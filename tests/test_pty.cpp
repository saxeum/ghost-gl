// POSIX PTY lifecycle: spawn, nonblocking drain, safe writes, winsize updates,
// child status reporting and cleanup on destruction.

#include <zordak/pty.hpp>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

std::string errno_text(const char* what, int err) {
  return std::string(what) + ": " + std::strerror(err);
}

bool wait_for_data(zordak::Pty& pty, std::string& out, std::string_view needle, int timeout_ms,
                   std::string& error) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    const auto status = pty.drain(out, error);
    if (status == zordak::Pty::ReadStatus::Error) {
      return false;
    }
    if (out.find(needle) != std::string::npos) {
      return true;
    }
    if (status == zordak::Pty::ReadStatus::Eof) {
      error = "EOF before expected data";
      return false;
    }
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                               deadline - std::chrono::steady_clock::now())
                               .count();
    if (remaining <= 0) {
      error = "timeout waiting for PTY data";
      return false;
    }
    pollfd pfd{};
    pfd.fd = pty.fd();
    pfd.events = POLLIN;
    const int ready = poll(&pfd, 1, static_cast<int>(std::min<long long>(remaining, 50)));
    if (ready < 0 && errno != EINTR) {
      error = errno_text("poll", errno);
      return false;
    }
  }
}

bool wait_for_eof(zordak::Pty& pty, std::string& out, int timeout_ms, std::string& error) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    const auto status = pty.drain(out, error);
    if (status == zordak::Pty::ReadStatus::Error) {
      return false;
    }
    if (status == zordak::Pty::ReadStatus::Eof) {
      return true;
    }
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                               deadline - std::chrono::steady_clock::now())
                               .count();
    if (remaining <= 0) {
      error = "timeout waiting for PTY EOF";
      return false;
    }
    pollfd pfd{};
    pfd.fd = pty.fd();
    pfd.events = POLLIN;
    const int ready = poll(&pfd, 1, static_cast<int>(std::min<long long>(remaining, 50)));
    if (ready < 0 && errno != EINTR) {
      error = errno_text("poll", errno);
      return false;
    }
  }
}

bool wait_for_child(zordak::Pty& pty, zordak::Pty::ChildStatus expected,
                    zordak::Pty::ChildResult& result, int timeout_ms, std::string& error) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    result = pty.poll_child();
    if (result.status == expected) {
      return true;
    }
    if (result.status != zordak::Pty::ChildStatus::Running) {
      error = "child ended with unexpected status";
      return false;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      error = "timeout waiting for child status";
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

zordak::Pty::Options shell_command(std::string command, std::uint16_t cols = 80,
                                   std::uint16_t rows = 24) {
  zordak::Pty::Options options;
  options.argv = {"/bin/sh", "-c", std::move(command)};
  options.cols = cols;
  options.rows = rows;
  return options;
}

void test_spawn_read_and_exit() {
  zordak::Pty pty;
  std::string error;
  const auto options = shell_command("printf 'hello pty'", 80, 24);
  expect(pty.spawn(options, error), "spawn command succeeds");
  if (!error.empty()) {
    std::fprintf(stderr, "spawn error: %s\n", error.c_str());
  }
  expect(pty.open() && pty.fd() >= 0 && pty.pid() > 0, "pty open with fd and pid");

  std::string out;
  expect(wait_for_data(pty, out, "hello pty", 2000, error), "read command output");
  if (!error.empty()) {
    std::fprintf(stderr, "read error: %s\n", error.c_str());
  }
  expect(out.find("hello pty") != std::string::npos, "output contains expected text");
  expect(wait_for_eof(pty, out, 2000, error), "EOF after child exits");

  zordak::Pty::ChildResult result;
  expect(wait_for_child(pty, zordak::Pty::ChildStatus::Exited, result, 2000, error),
         "child exited");
  expect(result.exit_code == 0, "child exit code 0");

  const pid_t pid = pty.pid();
  int status = 0;
  errno = 0;
  expect(waitpid(pid, &status, WNOHANG) == -1 && errno == ECHILD, "child reaped, no zombie");
}

void test_write_input() {
  zordak::Pty pty;
  std::string error;
  const auto options = shell_command("IFS= read -r line; printf 'got:%s' \"$line\"");
  expect(pty.spawn(options, error), "spawn read command");
  expect(pty.write("abc123\n", error), "write input to PTY");

  std::string out;
  expect(wait_for_data(pty, out, "got:abc123", 2000, error), "read command response");
  expect(wait_for_eof(pty, out, 2000, error), "EOF after write test");
  zordak::Pty::ChildResult result;
  expect(wait_for_child(pty, zordak::Pty::ChildStatus::Exited, result, 2000, error),
         "write test child exited");
  expect(result.exit_code == 0, "write test exit code 0");
}

void test_winsize_and_resize() {
  {
    zordak::Pty pty;
    std::string error;
    const auto options = shell_command("stty size", 100, 30);
    expect(pty.spawn(options, error), "spawn initial winsize command");
    std::string out;
    expect(wait_for_data(pty, out, "30 100", 2000, error), "initial winsize is 30 rows 100 cols");
    expect(wait_for_eof(pty, out, 2000, error), "initial winsize EOF");
  }
  {
    zordak::Pty pty;
    std::string error;
    const auto options = shell_command("read line; stty size", 100, 30);
    expect(pty.spawn(options, error), "spawn resize command");
    expect(pty.resize(120, 40, 1200, 800, &error), "resize winsize succeeds");
    expect(pty.write("\n", error), "write after resize");
    std::string out;
    expect(wait_for_data(pty, out, "40 120", 2000, error), "resized winsize is 40 rows 120 cols");
    expect(wait_for_eof(pty, out, 2000, error), "resize EOF");
  }
}

void test_nonblocking_wouldblock() {
  zordak::Pty pty;
  std::string error;
  const auto options = shell_command("sleep 0.3; printf late");
  expect(pty.spawn(options, error), "spawn delayed output command");
  std::string out;
  const auto first = pty.drain(out, error);
  expect(first == zordak::Pty::ReadStatus::WouldBlock, "empty drain is nonblocking WouldBlock");
  expect(wait_for_data(pty, out, "late", 3000, error), "delayed output arrives");
  expect(wait_for_eof(pty, out, 2000, error), "delayed output EOF");
}

void test_signal_status() {
  zordak::Pty pty;
  std::string error;
  const auto options = shell_command("exec sleep 5");
  expect(pty.spawn(options, error), "spawn sleeping child");
  expect(kill(pty.pid(), SIGTERM) == 0, "send SIGTERM to child");
  zordak::Pty::ChildResult result;
  expect(wait_for_child(pty, zordak::Pty::ChildStatus::Signaled, result, 2000, error),
         "child signaled status");
  expect(result.signal == SIGTERM, "child signal is SIGTERM");
  std::string out;
  expect(wait_for_eof(pty, out, 2000, error), "EOF after signaled child");
}

void test_destructor_cleanup() {
  pid_t pid = -1;
  int fd = -1;
  const auto start = std::chrono::steady_clock::now();
  {
    zordak::Pty pty;
    std::string error;
    const auto options = shell_command("exec sleep 30");
    expect(pty.spawn(options, error), "spawn long-running child");
    pid = pty.pid();
    fd = pty.fd();
  }
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - start)
                           .count();
  expect(elapsed < 2000, "destructor cleanup does not hang");
  expect(fd >= 0 && fcntl(fd, F_GETFD) == -1 && errno == EBADF, "master fd closed on destruction");
  int status = 0;
  errno = 0;
  expect(pid > 0 && waitpid(pid, &status, WNOHANG) == -1 && errno == ECHILD,
         "long-running child reaped on destruction");
}

void test_terminal_environment() {
  // Unset both in the parent so the child can only see them if spawn() sets them.
  const char* old_term = std::getenv("TERM");
  const char* old_colorterm = std::getenv("COLORTERM");
  const std::string saved_term = old_term != nullptr ? old_term : "";
  const std::string saved_colorterm = old_colorterm != nullptr ? old_colorterm : "";
  unsetenv("TERM");
  unsetenv("COLORTERM");

  zordak::Pty pty;
  std::string error;
  const auto options = shell_command(R"(printf 'TERM=%s COLORTERM=%s' "$TERM" "$COLORTERM")");
  expect(pty.spawn(options, error), "spawn env probe");
  std::string out;
  expect(wait_for_data(pty, out, "TERM=xterm-256color", 2000, error),
         "child sees TERM=xterm-256color");
  expect(wait_for_data(pty, out, "COLORTERM=truecolor", 2000, error),
         "child sees COLORTERM=truecolor");
  expect(wait_for_eof(pty, out, 2000, error), "env probe EOF");

  if (old_term != nullptr) setenv("TERM", saved_term.c_str(), 1);
  if (old_colorterm != nullptr) setenv("COLORTERM", saved_colorterm.c_str(), 1);
}

void test_spawn_twice_is_rejected() {
  zordak::Pty pty;
  std::string error;
  expect(pty.spawn(shell_command("sleep 1"), error), "first spawn succeeds");
  std::string second_error;
  expect(!pty.spawn(shell_command("true"), second_error), "a second spawn on a live PTY fails");
  expect(!second_error.empty(), "the second spawn reports why");
  zordak::Pty::ChildResult result;
  expect(wait_for_child(pty, zordak::Pty::ChildStatus::Exited, result, 3000, error),
         "the original child is unaffected");
}

void test_write_before_spawn_fails() {
  zordak::Pty pty;
  std::string error;
  expect(!pty.write("x", error), "writing to a closed PTY fails");
  expect(!error.empty(), "the write failure explains itself");
  expect(!pty.open() && pty.fd() == -1, "a fresh PTY reports itself closed");
}

void test_default_shell() {
  const char* old_shell = std::getenv("SHELL");
  const std::string saved = old_shell != nullptr ? old_shell : "";
  setenv("SHELL", "/bin/sh", 1);

  zordak::Pty pty;
  std::string error;
  zordak::Pty::Options options;
  expect(pty.spawn(options, error), "spawn default shell");
  expect(pty.write("exit 0\n", error), "write exit to default shell");
  std::string out;
  expect(wait_for_eof(pty, out, 3000, error), "default shell exits");
  zordak::Pty::ChildResult result;
  expect(wait_for_child(pty, zordak::Pty::ChildStatus::Exited, result, 2000, error),
         "default shell status");
  expect(result.exit_code == 0, "default shell exit code 0");

  if (saved.empty()) {
    unsetenv("SHELL");
  } else {
    setenv("SHELL", saved.c_str(), 1);
  }
}

}  // namespace

int main() {
  test_spawn_read_and_exit();
  test_write_input();
  test_winsize_and_resize();
  test_nonblocking_wouldblock();
  test_signal_status();
  test_destructor_cleanup();
  test_terminal_environment();
  test_spawn_twice_is_rejected();
  test_write_before_spawn_fails();
  test_default_shell();

  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("all PTY tests passed\n");
  return 0;
}
