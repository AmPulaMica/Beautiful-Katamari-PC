# beautiful_katamari - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(beautiful_katamari LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.15.0 REQUIRED CONFIG)
endif ()
rexglue_project(beautiful_katamari OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(BEAUTIFULKATAMARI_HOST_SOURCES src/beautiful_katamari_hooks.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(beautiful_katamari_common OBJECT ${BEAUTIFULKATAMARI_HOST_SOURCES})
rexglue_setup_host_library(beautiful_katamari_common)

if (WIN32)
  add_executable(beautiful_katamari WIN32 src/main.cpp)
else ()
  add_executable(beautiful_katamari src/main.cpp)
endif ()

rexglue_setup_target(beautiful_katamari)
target_link_libraries(beautiful_katamari PRIVATE beautiful_katamari_common)

# BK_STANDALONE_SETUP_V1
if(WIN32)
  target_link_libraries(beautiful_katamari PRIVATE ole32 uuid shell32 user32 bcrypt)
endif()
