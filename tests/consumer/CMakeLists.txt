# A consumer of clog, built by ctest: a C project with -DCLOG_MIN_LEVEL=2, one
# that sets the same here (CONSUMER_SETS), a C++-only one and one that sets
# nothing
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

# clog gives this project its library and no name of its own without CLOG_
get_cmake_property(cached CACHE_VARIABLES)
list(FILTER cached EXCLUDE REGEX "^(_?CMAKE_|RETRO68_|CLOG_|CONSUMER_|consumer_)")
if(cached)
    message(FATAL_ERROR "clog puts into the cache of a project: ${cached}")
endif()
get_directory_property(targets DIRECTORY ../.. BUILDSYSTEM_TARGETS)
if(NOT targets STREQUAL "clog")
    message(FATAL_ERROR "clog gives a project the targets: ${targets}")
endif()
if(CONSUMER_SETS)
    get_target_property(level clog INTERFACE_COMPILE_DEFINITIONS)
    if(NOT level STREQUAL "CLOG_MIN_LEVEL=2" OR TARGET test_clog)
        message(FATAL_ERROR "clog drops what a project sets: ${level}")
    endif()
endif()

# enable_testing() in clog would write a CTestTestfile.cmake into a project's
# build tree.  The file comes after this one is read; its cause is seen here
get_directory_property(testing DIRECTORY ../.. DEFINITION CMAKE_TESTING_ENABLED)
if(testing)
    message(FATAL_ERROR "clog enables testing in a project that adds it")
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
