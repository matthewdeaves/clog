# A consumer of clog, built by ctest: a C project with -DCLOG_MIN_LEVEL=2, and
# a C++-only one
cmake_minimum_required(VERSION 3.10)
set(CONSUMER_LANGUAGE C CACHE STRING "C or CXX")
project(consumer ${CONSUMER_LANGUAGE})

add_subdirectory(../.. clog)

if(CONSUMER_LANGUAGE STREQUAL "CXX")
    add_executable(consumer ../header.cpp)
else()
    add_executable(consumer ../test_strip.c)
endif()
target_link_libraries(consumer clog)
