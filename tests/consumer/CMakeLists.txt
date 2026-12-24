# A consumer of clog, built by ctest with -DCLOG_MIN_LEVEL=2
cmake_minimum_required(VERSION 3.10)
project(consumer C)

add_subdirectory(../.. clog)

add_executable(consumer ../test_strip.c)
target_link_libraries(consumer clog)
