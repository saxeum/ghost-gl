#include <SDL.h>

#include <cstdio>
#include <string>
#include <string_view>

#include "app.hpp"

int main(int argc, char** argv) {
  zordak::AppOptions options;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--log-events") {
      options.log_events = true;
    } else {
      std::fprintf(stderr, "usage: %s [--log-events]\n", argc > 0 ? argv[0] : "zordak");
      return 1;
    }
  }

  zordak::App app;
  std::string error;
  if (!app.init(options, error)) {
    std::fprintf(stderr, "zordak: init failed: %s\n", error.c_str());
    return 1;
  }

  bool running = true;
  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (!app.handle_event(event)) {
        running = false;
      }
    }
    if (!running) {
      break;
    }
    if (!app.update(error)) {
      std::fprintf(stderr, "zordak: update failed: %s\n", error.c_str());
      app.shutdown();
      return 1;
    }
    app.draw();
    app.present();
    if (app.should_close()) {
      running = false;
    }
  }

  app.shutdown();
  return 0;
}
