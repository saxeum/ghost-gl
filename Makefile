BUILD_DIR ?= build
BUILD_TYPE ?= Debug
WARNINGS_AS_ERRORS ?= OFF
SIZE ?= 120
SPECIMEN_SIZE ?= 40
LOG_EVENTS ?= 1
WATCH_DELAY_MS ?= 250
CMAKE ?= cmake
CTEST ?= ctest

.DEFAULT_GOAL := help

.PHONY: help configure build test run event-test watch-events watch-keyboard atlas specimen format lint clean

help: ## Show this help message
	@echo "Usage: make [target] [BUILD_TYPE=Release] [BUILD_DIR=build-x]"
	@echo
	@awk 'BEGIN {FS = ":.*##"} /^[a-zA-Z_-]+:.*##/ {printf "  %-10s %s\n", $$1, $$2}' $(MAKEFILE_LIST)

configure: ## Configure the CMake build directory
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DZORDAK_WARNINGS_AS_ERRORS=$(WARNINGS_AS_ERRORS)

build: configure ## Configure and build the project
	$(CMAKE) --build $(BUILD_DIR) --parallel

test: build ## Build and run the test suite
	$(CTEST) --test-dir $(BUILD_DIR) --output-on-failure

run: build ## Build and run the OpenGL window (LOG_EVENTS=1 logs SDL events)
	./$(BUILD_DIR)/zordak $(if $(filter 1,$(LOG_EVENTS)),--log-events)

event-test: build ## Run synthetic SDL event + framebuffer test headlessly
	SDL_VIDEODRIVER=offscreen ./$(BUILD_DIR)/zordak_event_tests

watch-events: build ## Run the synthetic event test visibly (WATCH_DELAY_MS=250)
	./$(BUILD_DIR)/zordak_event_tests --watch --delay-ms $(WATCH_DELAY_MS)

watch-keyboard: build ## Run the synthetic keyboard test visibly (WATCH_DELAY_MS=250)
	./$(BUILD_DIR)/zordak_keyboard_tests --watch --delay-ms $(WATCH_DELAY_MS)

atlas: build ## Dump the full glyph atlas to build/atlas_<SIZE>.png
	./$(BUILD_DIR)/atlas_dump assets/MonofurNerdFontMono-Regular.ttf $(SIZE) $(BUILD_DIR)/atlas_$(SIZE).png

specimen: build ## Render a specimen sheet to build/specimen_<SPECIMEN_SIZE>.png
	./$(BUILD_DIR)/specimen_dump assets/MonofurNerdFontMono-Regular.ttf $(SPECIMEN_SIZE) $(BUILD_DIR)/specimen_$(SPECIMEN_SIZE).png

format: ## Format sources with clang-format
	clang-format -i src/*.cpp src/*.hpp include/zordak/*.hpp tests/*.cpp tests/*.hpp

lint: configure ## Run clang-tidy over the sources
	clang-tidy -p $(BUILD_DIR) src/*.cpp tests/*.cpp

clean: ## Remove the build directory
	rm -rf $(BUILD_DIR)
