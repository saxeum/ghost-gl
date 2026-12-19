BUILD_DIR ?= build
BUILD_TYPE ?= Debug
WARNINGS_AS_ERRORS ?= OFF
LOG_EVENTS ?= 1
CMAKE ?= cmake
CTEST ?= ctest

.DEFAULT_GOAL := help

.PHONY: help configure build test run inspect format lint clean

help: ## Show this help message
	@echo "Usage: make [target] [BUILD_TYPE=Release] [BUILD_DIR=build-x]"
	@echo
	@awk 'BEGIN {FS = ":.*##"} /^[a-zA-Z_-]+:.*##/ {printf "  %-10s %s\n", $$1, $$2}' $(MAKEFILE_LIST)

configure: ## Configure the CMake build directory
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DZORDAK_WARNINGS_AS_ERRORS=$(WARNINGS_AS_ERRORS)

build: configure ## Configure and build the project
	$(CMAKE) --build $(BUILD_DIR) --parallel

test: build ## Build and run the whole test suite
	$(CTEST) --test-dir $(BUILD_DIR) --output-on-failure

run: build ## Build and run the OpenGL window (LOG_EVENTS=1 logs SDL events)
	./$(BUILD_DIR)/zordak $(if $(filter 1,$(LOG_EVENTS)),--log-events)

inspect: build ## Run one visual suite on screen (SUITE=render|input|layout|session)
	./$(BUILD_DIR)/zordak_$(SUITE)_tests

format: ## Format sources with clang-format
	clang-format -i src/*.cpp src/*.hpp include/zordak/*.hpp tests/*.cpp tests/*.hpp

lint: configure ## Run clang-tidy over the sources
	clang-tidy -p $(BUILD_DIR) src/*.cpp tests/*.cpp

clean: ## Remove the build directory
	rm -rf $(BUILD_DIR)
