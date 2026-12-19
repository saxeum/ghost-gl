cmake_minimum_required(VERSION 3.20)
project(zordak VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZORDAK_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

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
target_link_libraries(zordak_lib PRIVATE PkgConfig::FREETYPE ${GHOSTTY_VT_STATIC_TARGET})
if(UNIX AND NOT APPLE)
  target_link_libraries(zordak_lib PRIVATE util)
endif()
enable_warnings(zordak_lib)

add_library(zordak_app_lib STATIC src/app.cpp src/config.cpp src/gl.cpp src/input.cpp)
target_include_directories(zordak_app_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(zordak_app_lib PUBLIC zordak_lib PkgConfig::SDL2)
enable_warnings(zordak_app_lib)

add_executable(zordak src/main.cpp)
target_link_libraries(zordak PRIVATE zordak_app_lib)
enable_warnings(zordak)

include(CTest)
if(BUILD_TESTING)
  add_executable(zordak_tests tests/test_text.cpp)
  target_link_libraries(zordak_tests PRIVATE zordak_lib)
  target_compile_definitions(zordak_tests PRIVATE
    ZORDAK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf")
  enable_warnings(zordak_tests)
  add_test(NAME zordak_tests COMMAND zordak_tests)

  add_executable(zordak_zoom_tests tests/test_zoom.cpp)
  target_link_libraries(zordak_zoom_tests PRIVATE zordak_lib)
  enable_warnings(zordak_zoom_tests)
  add_test(NAME zordak_zoom_tests COMMAND zordak_zoom_tests)

  add_executable(zordak_event_tests tests/test_window.cpp)
  target_link_libraries(zordak_event_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_event_tests)
  add_test(NAME zordak_event_tests COMMAND zordak_event_tests)
  set_tests_properties(zordak_event_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen")

  pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
  add_executable(atlas_dump tests/test_atlas.cpp)
  target_link_libraries(atlas_dump PRIVATE zordak_lib PkgConfig::PNG)
  enable_warnings(atlas_dump)
  add_test(NAME atlas_dump
    COMMAND atlas_dump
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      120 ${CMAKE_CURRENT_BINARY_DIR}/atlas_120.png)
  set_tests_properties(atlas_dump PROPERTIES FIXTURES_SETUP atlas_png)

  add_executable(atlas_verify tests/test_atlas_image.cpp)
  target_link_libraries(atlas_verify PRIVATE zordak_lib PkgConfig::PNG)
  enable_warnings(atlas_verify)
  add_test(NAME atlas_verify
    COMMAND atlas_verify
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      120 ${CMAKE_CURRENT_BINARY_DIR}/atlas_120.png)
  set_tests_properties(atlas_verify PROPERTIES FIXTURES_REQUIRED atlas_png)

  add_executable(specimen_dump tests/test_specimen.cpp)
  target_link_libraries(specimen_dump PRIVATE zordak_lib PkgConfig::PNG)
  enable_warnings(specimen_dump)
  add_test(NAME specimen_dump
    COMMAND specimen_dump
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      40 ${CMAKE_CURRENT_BINARY_DIR}/specimen_40.png)

  add_executable(zordak_vt_smoke tests/test_vt_smoke.cpp)
  target_link_libraries(zordak_vt_smoke PRIVATE ${GHOSTTY_VT_STATIC_TARGET})
  enable_warnings(zordak_vt_smoke)
  add_test(NAME zordak_vt_smoke COMMAND zordak_vt_smoke)

  add_executable(zordak_terminal_tests tests/test_terminal.cpp)
  target_link_libraries(zordak_terminal_tests PRIVATE zordak_lib)
  enable_warnings(zordak_terminal_tests)
  add_test(NAME zordak_terminal_tests COMMAND zordak_terminal_tests)

  add_executable(zordak_terminal_frame_tests tests/test_terminal_frame.cpp)
  target_link_libraries(zordak_terminal_frame_tests PRIVATE zordak_lib)
  enable_warnings(zordak_terminal_frame_tests)
  add_test(NAME zordak_terminal_frame_tests COMMAND zordak_terminal_frame_tests)

  add_executable(zordak_pty_tests tests/test_pty.cpp)
  target_link_libraries(zordak_pty_tests PRIVATE zordak_lib)
  target_include_directories(zordak_pty_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  enable_warnings(zordak_pty_tests)
  add_test(NAME zordak_pty_tests COMMAND zordak_pty_tests)
  set_tests_properties(zordak_pty_tests PROPERTIES TIMEOUT 30)

  add_executable(zordak_pty_app_tests tests/test_app_pty.cpp)
  target_link_libraries(zordak_pty_app_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_pty_app_tests)
  add_test(NAME zordak_pty_app_tests COMMAND zordak_pty_app_tests)
  set_tests_properties(zordak_pty_app_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                       TIMEOUT 30)

  add_executable(zordak_resize_tests tests/test_resize.cpp)
  target_link_libraries(zordak_resize_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_resize_tests)
  add_test(NAME zordak_resize_tests COMMAND zordak_resize_tests)
  set_tests_properties(zordak_resize_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                    TIMEOUT 30)

  add_executable(zordak_keyboard_tests tests/test_keyboard.cpp)
  target_link_libraries(zordak_keyboard_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_keyboard_tests)
  add_test(NAME zordak_keyboard_tests COMMAND zordak_keyboard_tests)
  set_tests_properties(zordak_keyboard_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                         TIMEOUT 30)

  add_executable(zordak_mouse_tests tests/test_mouse.cpp)
  target_link_libraries(zordak_mouse_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_mouse_tests)
  add_test(NAME zordak_mouse_tests COMMAND zordak_mouse_tests)
  set_tests_properties(zordak_mouse_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                  TIMEOUT 30)

  add_executable(zordak_clipboard_tests tests/test_clipboard.cpp)
  target_link_libraries(zordak_clipboard_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_clipboard_tests)
  add_test(NAME zordak_clipboard_tests COMMAND zordak_clipboard_tests)
  set_tests_properties(zordak_clipboard_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                      TIMEOUT 30)

  add_executable(zordak_glyph_cache_tests tests/test_glyph_cache.cpp)
  target_link_libraries(zordak_glyph_cache_tests PRIVATE zordak_app_lib)
  target_compile_definitions(zordak_glyph_cache_tests PRIVATE
    ZORDAK_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf"
    ZORDAK_TEST_FONT_BOLD="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Bold.ttf"
    ZORDAK_TEST_FONT_ITALIC="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Italic.ttf")
  enable_warnings(zordak_glyph_cache_tests)
  add_test(NAME zordak_glyph_cache_tests COMMAND zordak_glyph_cache_tests)
  set_tests_properties(zordak_glyph_cache_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                         TIMEOUT 30)

  add_executable(zordak_zoom_app_tests tests/test_zoom_app.cpp)
  target_link_libraries(zordak_zoom_app_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_zoom_app_tests)
  add_test(NAME zordak_zoom_app_tests COMMAND zordak_zoom_app_tests)
  set_tests_properties(zordak_zoom_app_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                      TIMEOUT 30)

  add_executable(zordak_config_tests tests/test_config.cpp)
  target_link_libraries(zordak_config_tests PRIVATE zordak_app_lib)
  enable_warnings(zordak_config_tests)
  add_test(NAME zordak_config_tests COMMAND zordak_config_tests)
  set_tests_properties(zordak_config_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
                                                      TIMEOUT 30)
endif()

install(TARGETS zordak RUNTIME DESTINATION bin)
install(FILES
  assets/MonofurNerdFontMono-Regular.ttf
  assets/MonofurNerdFontMono-Bold.ttf
  assets/MonofurNerdFontMono-Italic.ttf
  assets/Monofur-LICENSE.txt
  DESTINATION bin)
