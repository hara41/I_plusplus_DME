# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(I_plusplus_DME
    VERSION 1.7.0
    LANGUAGES CXX
    DESCRIPTION "I++ DME (Dimensional Measurement Equipment) protocol library, v1.7"
)

# ------------------------------------------------------------------------------
# Compiler / language settings
# ------------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD          17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)

if(MSVC)
    add_compile_options(/W4 /permissive-)
    add_compile_definitions(_WIN32_WINNT=0x0601 NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ------------------------------------------------------------------------------
# Library
# ------------------------------------------------------------------------------
add_library(iplusplusdme STATIC
    src/Tag.cpp
    src/Errors.cpp
    src/Parser.cpp
    src/Formatter.cpp
    src/TcpConnection.cpp
    src/Client.cpp
    src/Server.cpp
    src/Simulator.cpp
)

target_include_directories(iplusplusdme PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Threads (for std::thread / std::mutex)
find_package(Threads REQUIRED)
target_link_libraries(iplusplusdme PUBLIC Threads::Threads)

# Winsock on Windows
if(WIN32)
    target_link_libraries(iplusplusdme PUBLIC ws2_32)
endif()

# ------------------------------------------------------------------------------
# Apps & tests
# ------------------------------------------------------------------------------
option(IPLUSPLUSDME_BUILD_APPS  "Build sample apps (CLI client / simulator)" ON)
option(IPLUSPLUSDME_BUILD_TESTS "Build unit tests"                            ON)

if(IPLUSPLUSDME_BUILD_APPS)
    add_subdirectory(apps/simulator)
    add_subdirectory(apps/client_cli)
endif()

if(IPLUSPLUSDME_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
