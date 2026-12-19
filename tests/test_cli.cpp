// End-to-end smoke test of the shipped binary: launches ./zordak offscreen as a
// real process with a real PTY child, and checks the startup banner, the exit
// path when the child exits, and argument handling. Anything that hangs or
// crashes here shows up as a ctest timeout or a non-zero exit.

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  }
}

#ifndef ZORDAK_TEST_BINARY
#error "ZORDAK_TEST_BINARY must name the built zordak executable"
#endif

struct Run {
  int exit_code = -1;
  std::string stderr_text;
  bool timed_out = false;
};

/// Runs `zordak <args>` offscreen with SHELL set to `shell`, capturing stderr.
/// Kills the process and marks a timeout when it outlives `timeout_ms`.
Run run_zordak(const std::vector<std::string>& args, const std::string& shell, int timeout_ms) {
  Run run;
  int pipe_fds[2] = {-1, -1};
  if (pipe(pipe_fds) != 0) {
    std::fprintf(stderr, "FAIL pipe: %s\n", std::strerror(errno));
    ++failures;
    return run;
  }

  const pid_t pid = fork();
  if (pid < 0) {
    std::fprintf(stderr, "FAIL fork: %s\n", std::strerror(errno));
    ++failures;
    return run;
  }
  if (pid == 0) {
    // Child: redirect stdout and stderr into the pipe and exec the app.
    dup2(pipe_fds[1], STDOUT_FILENO);
    dup2(pipe_fds[1], STDERR_FILENO);
    close(pipe_fds[0]);
    close(pipe_fds[1]);
    setenv("SDL_VIDEODRIVER", "offscreen", 1);
    setenv("SHELL", shell.c_str(), 1);
    setenv("XDG_CONFIG_HOME", "/nonexistent-zordak-test-config", 1);
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(ZORDAK_TEST_BINARY));
    for (const std::string& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    execv(ZORDAK_TEST_BINARY, argv.data());
    _exit(127);
  }

  close(pipe_fds[1]);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  bool child_done = false;
  int status = 0;
  while (std::chrono::steady_clock::now() < deadline) {
    const pid_t reaped = waitpid(pid, &status, WNOHANG);
    if (reaped == pid) {
      child_done = true;
      break;
    }
    pollfd pfd{};
    pfd.fd = pipe_fds[0];
    pfd.events = POLLIN;
    poll(&pfd, 1, 20);
    char buffer[4096];
    const ssize_t n = read(pipe_fds[0], buffer, sizeof(buffer));
    if (n > 0) run.stderr_text.append(buffer, static_cast<std::size_t>(n));
  }
  if (!child_done) {
    run.timed_out = true;
    kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
  }

  // Drain whatever the app wrote before dying.
  for (;;) {
    char buffer[4096];
    const ssize_t n = read(pipe_fds[0], buffer, sizeof(buffer));
    if (n <= 0) break;
    run.stderr_text.append(buffer, static_cast<std::size_t>(n));
  }
  close(pipe_fds[0]);
  run.exit_code = child_done && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return run;
}

void startup_banner_and_child_exit() {
  // A child shell that exits immediately: zordak must notice EOF, reap it and
  // leave on its own with a success status.
  const Run run = run_zordak({"--log-events"}, "/bin/sh -c true", 15000);
  expect(!run.timed_out, "zordak exits on its own when the PTY child exits");
  expect(run.exit_code == 0, "clean exit status when the child exits");
  expect(run.stderr_text.find("logging SDL events") != std::string::npos,
         "--log-events prints the startup banner");
  expect(run.stderr_text.find("[resize] grid=") != std::string::npos,
         "initial grid sizing is logged");
}

void long_lived_child_keeps_running_then_closes() {
  // Child stays up for a moment: the app must keep running (not exit early)
  // and then leave cleanly once the child closes the PTY.
  const Run run = run_zordak({}, "/bin/sh -c 'sleep 1'", 15000);
  expect(!run.timed_out, "zordak stays up while the child runs and then exits");
  expect(run.exit_code == 0, "clean exit status after the child exits");
  expect(run.stderr_text.find("logging SDL events") == std::string::npos,
         "without --log-events the app is silent");
}

void unknown_flag_is_rejected() {
  const Run run = run_zordak({"--bogus"}, "/bin/sh -c true", 5000);
  expect(!run.timed_out, "an unknown flag does not hang");
  expect(run.exit_code != 0, "an unknown flag exits non-zero");
  expect(run.stderr_text.find("usage:") != std::string::npos, "an unknown flag prints usage");
}

}  // namespace

int main() {
  startup_banner_and_child_exit();
  long_lived_child_keeps_running_then_closes();
  unknown_flag_is_rejected();
  if (failures != 0) {
    std::fprintf(stderr, "cli: %d failure(s)\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("cli: all checks passed\n");
  return EXIT_SUCCESS;
}
