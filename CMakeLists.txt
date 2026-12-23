cmake_minimum_required(VERSION 3.25)
project(halo_marketcore LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

add_executable(itch_count src/itch_count.cpp)
add_executable(itch_count_mmap src/itch_count_mmap.cpp)
add_executable(itch_count_chunked src/itch_count_chunked.cpp)
