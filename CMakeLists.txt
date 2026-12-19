cmake_minimum_required(VERSION 3.20)
project(ghost_gl VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GHOST_GL_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

set(WARNINGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor)
if(GHOST_GL_WARNINGS_AS_ERRORS)
  list(APPEND WARNINGS -Werror)
endif()

function(enable_warnings target)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "ghost-gl supports GCC and Clang only")
  endif()
  target_compile_options(${target} PRIVATE ${WARNINGS})
endfunction()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
  ${CMAKE_CURRENT_BINARY_DIR}/MonofurNerdFontMono-Regular.ttf
  COPYONLY)

add_library(ghost_gl_lib src/text.cpp src/zoom.cpp)
target_include_directories(ghost_gl_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(ghost_gl_lib PRIVATE PkgConfig::FREETYPE)
enable_warnings(ghost_gl_lib)

add_library(ghost_gl_app_lib STATIC src/app.cpp src/gl.cpp)
target_include_directories(ghost_gl_app_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ghost_gl_app_lib PUBLIC ghost_gl_lib PkgConfig::SDL2)
enable_warnings(ghost_gl_app_lib)

add_executable(ghost_gl src/main.cpp)
target_link_libraries(ghost_gl PRIVATE ghost_gl_app_lib)
enable_warnings(ghost_gl)

include(CTest)
if(BUILD_TESTING)
  add_executable(ghost_gl_tests tests/test_text.cpp)
  target_link_libraries(ghost_gl_tests PRIVATE ghost_gl_lib)
  target_compile_definitions(ghost_gl_tests PRIVATE
    GHOST_GL_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf")
  enable_warnings(ghost_gl_tests)
  add_test(NAME ghost_gl_tests COMMAND ghost_gl_tests)

  add_executable(ghost_gl_zoom_tests tests/test_zoom.cpp)
  target_link_libraries(ghost_gl_zoom_tests PRIVATE ghost_gl_lib)
  enable_warnings(ghost_gl_zoom_tests)
  add_test(NAME ghost_gl_zoom_tests COMMAND ghost_gl_zoom_tests)

  add_executable(ghost_gl_event_tests tests/test_window.cpp)
  target_link_libraries(ghost_gl_event_tests PRIVATE ghost_gl_app_lib)
  enable_warnings(ghost_gl_event_tests)
  add_test(NAME ghost_gl_event_tests COMMAND ghost_gl_event_tests)
  set_tests_properties(ghost_gl_event_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen")

  pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
  add_executable(atlas_dump tests/test_atlas.cpp)
  target_link_libraries(atlas_dump PRIVATE ghost_gl_lib PkgConfig::PNG)
  enable_warnings(atlas_dump)
  add_test(NAME atlas_dump
    COMMAND atlas_dump
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      120 ${CMAKE_CURRENT_BINARY_DIR}/atlas_120.png)
  set_tests_properties(atlas_dump PROPERTIES FIXTURES_SETUP atlas_png)

  add_executable(atlas_verify tests/test_atlas_image.cpp)
  target_link_libraries(atlas_verify PRIVATE ghost_gl_lib PkgConfig::PNG)
  enable_warnings(atlas_verify)
  add_test(NAME atlas_verify
    COMMAND atlas_verify
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      120 ${CMAKE_CURRENT_BINARY_DIR}/atlas_120.png)
  set_tests_properties(atlas_verify PROPERTIES FIXTURES_REQUIRED atlas_png)

  add_executable(specimen_dump tests/test_specimen.cpp)
  target_link_libraries(specimen_dump PRIVATE ghost_gl_lib PkgConfig::PNG)
  enable_warnings(specimen_dump)
  add_test(NAME specimen_dump
    COMMAND specimen_dump
      ${CMAKE_CURRENT_SOURCE_DIR}/assets/MonofurNerdFontMono-Regular.ttf
      40 ${CMAKE_CURRENT_BINARY_DIR}/specimen_40.png)
endif()

install(TARGETS ghost_gl RUNTIME DESTINATION bin)
install(FILES assets/MonofurNerdFontMono-Regular.ttf DESTINATION bin)
