# Windows build of Beautiful Katamari recomp.
# The upstream project license is retained in LICENSE.
cmake_minimum_required(VERSION 3.25)
project(beautiful_katamari LANGUAGES CXX)
if(NOT WIN32)
    message(FATAL_ERROR "This Windows configuration requires Windows x64.")
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(REXSDK_DIR "" CACHE PATH "Optional ReXGlue SDK source tree")
include(generated/rexglue.cmake)
# BK_WINDOWS_BASELINE
add_executable(beautiful_katamari WIN32 src/windows_boot_app.cpp)
rexglue_setup_target(beautiful_katamari GPU_PLUGINS xenos)
target_compile_options(beautiful_katamari PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-O2>)
target_compile_options(beautiful_katamari_recomp PRIVATE -O2)
set_target_properties(beautiful_katamari beautiful_katamari_recomp
    PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)
# BK_RELEASE_V6
enable_language(RC)
target_sources(beautiful_katamari PRIVATE src/bk_pc.rc)
target_include_directories(beautiful_katamari PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_property(SOURCE src/bk_pc.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/bk_pc.ico")
