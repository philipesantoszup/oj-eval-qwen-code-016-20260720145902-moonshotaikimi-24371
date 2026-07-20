cmake_minimum_required(VERSION 3.16)
project(FileStorageBPT)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use O2 optimization and ensure compatibility
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall")

add_executable(code main.cpp)
