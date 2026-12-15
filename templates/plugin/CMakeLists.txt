# Build this native plugin against a ttmod checkout (SDK headers).
#   cmake -B build -DTTMOD_SDK_DIR=/path/to/ttmod -DCMAKE_TOOLCHAIN_FILE=<ttmod>/cmake/mingw-i686.cmake
#   cmake --build build
# The DLL is copied into ./plugins/ next to this file when built.
cmake_minimum_required(VERSION 3.20)
project(my.first.mod CXX)
if(NOT DEFINED TTMOD_SDK_DIR OR TTMOD_SDK_DIR STREQUAL "")
  set(TTMOD_SDK_DIR "$ENV{TTMOD_SDK_DIR}")
endif()
if(NOT TTMOD_SDK_DIR)
  message(FATAL_ERROR "set -DTTMOD_SDK_DIR=<ttmod checkout> (folder containing core/include)")
endif()
add_library(ttmod_plugin SHARED plugin.cpp)
target_include_directories(ttmod_plugin PRIVATE ${TTMOD_SDK_DIR}/core/include)
set_target_properties(ttmod_plugin PROPERTIES OUTPUT_NAME "my.first.mod" SUFFIX ".dll" PREFIX "")
add_custom_command(TARGET ttmod_plugin POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/plugins
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:ttmod_plugin> ${CMAKE_CURRENT_SOURCE_DIR}/plugins/)
