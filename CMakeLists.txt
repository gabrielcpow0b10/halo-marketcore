cmake_minimum_required(VERSION 3.25)
project(halo_marketcore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

add_executable(itch_count src/itch_count.cpp)
add_executable(itch_count_mmap src/itch_count_mmap.cpp)
add_executable(itch_count_chunked src/itch_count_chunked.cpp)

add_executable(itch_show_adds src/itch_show_adds.cpp)
target_include_directories(itch_show_adds PRIVATE include)

add_executable(itch_decode_check src/itch_decode_check.cpp)
target_include_directories(itch_decode_check PRIVATE include)

add_executable(itch_lifetimes src/itch_lifetimes.cpp)
target_include_directories(itch_lifetimes PRIVATE include)

add_executable(itch_spikes src/itch_spikes.cpp)
target_include_directories(itch_spikes PRIVATE include)

add_executable(itch_book src/itch_book.cpp)
target_include_directories(itch_book PRIVATE include)

add_executable(itch_fills src/itch_fills.cpp)
target_include_directories(itch_fills PRIVATE include)

add_executable(itch_withdraw src/itch_withdraw.cpp)
target_include_directories(itch_withdraw PRIVATE include)

add_executable(itch_reactions src/itch_reactions.cpp)
target_include_directories(itch_reactions PRIVATE include)

option(BUILD_TESTING "Build the unit tests (downloads GoogleTest)" ON)
if(BUILD_TESTING)
  include(FetchContent)
  FetchContent_Declare(googletest SYSTEM
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926)
  # A new warning inside GoogleTest must not fail this build.
  set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
  FetchContent_MakeAvailable(googletest)
  unset(CMAKE_COMPILE_WARNING_AS_ERROR)  # back to the value given by the user
  enable_testing()
  add_executable(test_messages tests/test_messages.cpp tests/test_order_events.cpp
                 tests/test_lifetime_tracker.cpp tests/test_message_reader.cpp
                 tests/test_order_book.cpp tests/test_queue_probe.cpp
                 tests/test_reaction_counter.cpp tests/test_trading_status.cpp)
  target_include_directories(test_messages PRIVATE include)
  target_link_libraries(test_messages PRIVATE GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(test_messages)

  # Runs the built programs on generated files, both valid and damaged.
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME Programs.AgreeOnGeneratedFiles
           COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_programs.py
                   $<TARGET_FILE_DIR:itch_count>)
  # Computes every table a second time, with a slow engine that shares no code.
  add_test(NAME Programs.AgreeWithTheSlowEngine
           COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_slow_engine.py
                   $<TARGET_FILE_DIR:itch_count>)
  # The numbers in the documents must be the ones in results/ and bench/.
  add_test(NAME Documents.AgreeWithTheResults
           COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_documents.py)
endif()
