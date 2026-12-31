cmake_minimum_required(VERSION 3.20)
project(Mafia3SteamInputFix LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(M3SIF_BUILD_TESTS "Build the mock Steam DLLs and the test host" OFF)

if(NOT WIN32)
  message(FATAL_ERROR "This plugin targets Windows x64 (use cmake/mingw-w64-x86_64.cmake to cross-compile).")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Only x64 builds are supported.")
endif()

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra)
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

# MinHook v1.3.4, unmodified sources (see third_party/minhook/VERSION.txt).
add_library(minhook STATIC
  third_party/minhook/src/buffer.c
  third_party/minhook/src/hook.c
  third_party/minhook/src/trampoline.c
  third_party/minhook/src/hde/hde64.c)
target_include_directories(minhook PUBLIC third_party/minhook/include)
if(NOT MSVC)
  target_compile_options(minhook PRIVATE -w)
endif()

add_library(Mafia3SteamInputFix SHARED
  src/entry.cpp
  src/hooks.cpp
  src/log.cpp
  src/config.cpp)
target_include_directories(Mafia3SteamInputFix PRIVATE include)
target_link_libraries(Mafia3SteamInputFix PRIVATE minhook)
target_compile_definitions(Mafia3SteamInputFix PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
set_target_properties(Mafia3SteamInputFix PROPERTIES PREFIX "" SUFFIX ".asi")

if(M3SIF_BUILD_TESTS)
  add_subdirectory(tests/mock)
endif()
