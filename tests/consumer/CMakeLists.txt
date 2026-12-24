# A consumer of clog, built by ctest: a C project with -DCLOG_MIN_LEVEL=2, one
# that sets the same here (CONSUMER_SETS), and a C++-only one
cmake_minimum_required(VERSION 3.10)
set(CONSUMER_LANGUAGE C CACHE STRING "C or CXX")
project(consumer ${CONSUMER_LANGUAGE})

if(CONSUMER_SETS)
    # a first configure, also when the test runs again
    unset(CLOG_MIN_LEVEL CACHE)
    unset(CLOG_BUILD_TESTS CACHE)
    set(CLOG_MIN_LEVEL 2)
    set(CLOG_BUILD_TESTS OFF)
endif()
add_subdirectory(../.. clog)
if(CONSUMER_SETS)
    get_target_property(level clog INTERFACE_COMPILE_DEFINITIONS)
    if(NOT level STREQUAL "CLOG_MIN_LEVEL=2" OR TARGET test_clog)
        message(FATAL_ERROR "clog drops what a project sets: ${level}")
    endif()
endif()

# A user's newer compiler must not stop over a warning in clog
get_directory_property(options DIRECTORY ../.. COMPILE_OPTIONS)
if("-Werror" IN_LIST options)
    message(FATAL_ERROR "clog gives -Werror to a project that adds it")
endif()

if(CONSUMER_LANGUAGE STREQUAL "CXX")
    add_executable(consumer ../header.cpp)
else()
    add_executable(consumer ../test_strip.c)
endif()
target_link_libraries(consumer clog)
