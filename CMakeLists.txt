cmake_minimum_required(VERSION 3.20)
project(zordak VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZORDAK_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
# Consumed as a library by another project (minority-bryce): build only
# zordak_lib plus an installable CMake package, so the app, its SDL/OpenGL
# layer and the test suite do not leak into the consumer's build.
option(ZORDAK_LIBRARY_ONLY "Build only zordak_lib and its installable package" OFF)

set(WARNINGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor)
if(ZORDAK_WARNINGS_AS_ERRORS)
  list(APPEND WARNINGS -Werror)
endif()

function(enable_warnings target)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "zordak supports GCC and Clang only")
  endif()
  target_compile_options(${target} PRIVATE ${WARNINGS})
endfunction()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)

# Pinned libghostty-vt 1.1.0. Use an installed package when present (the CI
# image prebuilds one); otherwise the Ghostty CMake wrapper builds it through
# Zig (0.17.x; see README), so Zig must be on PATH at build time.
find_package(ghostty-vt 1.1.0 CONFIG QUIET)
if(ghostty-vt_FOUND)
  set(GHOSTTY_VT_STATIC_TARGET ghostty-vt::ghostty-vt-static)
else()
  include(FetchContent)
  FetchContent_Declare(ghostty
    URL https://release.files.ghostty.org/libghostty-vt/1.1.0/libghostty-vt-1.1.0.tar.gz
    URL_HASH SHA256=e6bc7f1299b57c74c61fbf8d8a05cc102974d0a848731dae568bb7a362eee570
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(ghostty)
  set(GHOSTTY_VT_STATIC_TARGET ghostty-vt-static)
endif()

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
  ${CMAKE_CURRENT_BINARY_DIR}/MonofurNerdFontMono-Regular.ttf
  COPYONLY)
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Bold.ttf
  ${CMAKE_CURRENT_BINARY_DIR}/MonofurNerdFontMono-Bold.ttf
  COPYONLY)
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Italic.ttf
  ${CMAKE_CURRENT_BINARY_DIR}/MonofurNerdFontMono-Italic.ttf
  COPYONLY)

add_library(zordak_lib src/text.cpp src/zoom.cpp src/terminal.cpp src/terminal_frame.cpp
                       src/pty.cpp)
target_include_directories(zordak_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(ZORDAK_LIBRARY_ONLY)
  # In library-only mode zordak_lib is linked statically by the consumer, so
  # FreeType and util must be part of its interface to survive the final link.
  # This branch is the supported way minority-bryce consumes zordak: an
  # add_subdirectory() on a sibling checkout, which also builds the pinned
  # ghostty-vt here rather than requiring it to be installed first.
  target_link_libraries(zordak_lib PRIVATE ${GHOSTTY_VT_STATIC_TARGET})
  target_link_libraries(zordak_lib PUBLIC PkgConfig::FREETYPE)
  if(UNIX AND NOT APPLE)
    target_link_libraries(zordak_lib PUBLIC util)
  endif()
else()
  target_link_libraries(zordak_lib PRIVATE PkgConfig::FREETYPE ${GHOSTTY_VT_STATIC_TARGET})
  if(UNIX AND NOT APPLE)
    target_link_libraries(zordak_lib PRIVATE util)
  endif()
endif()
enable_warnings(zordak_lib)

if(NOT ZORDAK_LIBRARY_ONLY)
add_library(zordak_app_lib STATIC src/app.cpp src/config.cpp src/gl.cpp src/input.cpp)
target_include_directories(zordak_app_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(zordak_app_lib PUBLIC zordak_lib PkgConfig::SDL2)
enable_warnings(zordak_app_lib)

add_executable(zordak src/main.cpp)
target_link_libraries(zordak PRIVATE zordak_app_lib)
enable_warnings(zordak)

include(CTest)
if(BUILD_TESTING AND NOT ZORDAK_LIBRARY_ONLY)
  # Every test is a standalone executable with its own main(). Tests that need a
  # GL context run offscreen; the rest are headless.
  function(zordak_test name source library)
    add_executable(${name} tests/${source})
    target_link_libraries(${name} PRIVATE ${library})
    enable_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    if(ARGC GREATER 3)
      set_tests_properties(${name} PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen" TIMEOUT 60)
    endif()
  endfunction()

  # Headless: no SDL or OpenGL.
  zordak_test(zordak_terminal_tests test_terminal.cpp zordak_lib)
  zordak_test(zordak_pty_tests test_pty.cpp zordak_lib)
  target_include_directories(zordak_pty_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

  zordak_test(zordak_frame_tests test_frame.cpp zordak_app_lib)
  zordak_test(zordak_glyph_cache_tests test_glyph_cache.cpp zordak_lib)
  target_compile_definitions(zordak_glyph_cache_tests PRIVATE
    ZORDAK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf"
    ZORDAK_TEST_FONT_BOLD="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Bold.ttf"
    ZORDAK_TEST_FONT_ITALIC="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Italic.ttf")

  # Font-quality invariants: packing health, cell containment, cross-face metric
  # consistency, the known gamma error, and cache effectiveness. Headless, and
  # deliberately asserting properties rather than exact coverage values.
  zordak_test(zordak_font_quality_tests test_font_quality.cpp zordak_lib)
  target_include_directories(zordak_font_quality_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  # font_quality.hpp drives FreeType directly for the hinting-mode comparison.
  target_link_libraries(zordak_font_quality_tests PRIVATE PkgConfig::FREETYPE)
  target_compile_definitions(zordak_font_quality_tests PRIVATE
    ZORDAK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf"
    ZORDAK_TEST_FONT_BOLD="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Bold.ttf"
    ZORDAK_TEST_FONT_ITALIC="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Italic.ttf")

  # Offscreen SDL/OpenGL.
  zordak_test(zordak_input_tests test_input.cpp zordak_app_lib offscreen)
  zordak_test(zordak_render_tests test_render.cpp zordak_app_lib offscreen)
  # The pixel tests reuse the font-quality measurement helpers (tests/) to
  # compare rendered mid-coverage pixels against the glyph's coverage.
  target_include_directories(zordak_render_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(zordak_render_tests PRIVATE PkgConfig::FREETYPE)
  zordak_test(zordak_layout_tests test_layout.cpp zordak_app_lib offscreen)
  zordak_test(zordak_session_tests test_session.cpp zordak_app_lib offscreen)

  # End-to-end: runs the real binary against a real PTY child.
  zordak_test(zordak_cli_tests test_cli.cpp zordak_lib offscreen)
  target_compile_definitions(zordak_cli_tests PRIVATE
    ZORDAK_TEST_BINARY="$<TARGET_FILE:zordak>")
  add_dependencies(zordak_cli_tests zordak)
endif()

# Font-quality tooling: a metrics report and an on-demand coverage golden. These
# are developer tools, not test executables — `make test` does not run them (see
# README "Font quality"). font_metrics is safe to run anywhere; the golden tool
# is for deliberate before/after comparisons.
add_executable(font_metrics tools/font_metrics.cpp)
target_link_libraries(font_metrics PRIVATE zordak_lib PkgConfig::FREETYPE)
target_include_directories(font_metrics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
enable_warnings(font_metrics)

add_executable(font_quality_golden tools/font_quality_golden.cpp)
target_link_libraries(font_quality_golden PRIVATE zordak_lib PkgConfig::FREETYPE)
target_include_directories(font_quality_golden PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
enable_warnings(font_quality_golden)

install(TARGETS zordak RUNTIME DESTINATION bin)
endif()  # NOT ZORDAK_LIBRARY_ONLY

