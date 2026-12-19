#include <ghostty/vt.h>

#include <cstdio>

int main() {
  GhosttyTerminal terminal = nullptr;
  const GhosttyResult result = ghostty_terminal_new(nullptr, &terminal, 80, 24);
  if (result != GHOSTTY_SUCCESS || terminal == nullptr) {
    std::fprintf(stderr, "ghostty_terminal_new failed: %d\n", static_cast<int>(result));
    return 1;
  }
  ghostty_terminal_free(terminal);
  std::printf("libghostty-vt smoke test passed\n");
  return 0;
}
