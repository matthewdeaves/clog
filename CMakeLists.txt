cmake_minimum_required(VERSION 3.10)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(clog C)
endif()

# C89 strict mode
set(CMAKE_C_STANDARD 90)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Warnings
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Werror)
endif()

# Select platform implementation
# RetroCarbon (Retro68 Carbon/OS X target) uses the Mac File Manager backend
# too -- clog_posix.c would pull in fsync(), which the Carbon SDK lacks.
if(CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon")
    set(CLOG_PLATFORM_SRC src/clog_mac.c)
else()
    set(CLOG_PLATFORM_SRC src/clog_posix.c)
endif()

# Static library
if(NOT TARGET clog)
    add_library(clog STATIC ${CLOG_PLATFORM_SRC})
    target_include_directories(clog PUBLIC include)
endif()

# Compile levels above this out of clog's users (empty keeps all four).
# A release build passes -DCLOG_MIN_LEVEL=2: warnings and errors only, so
# the rest costs neither code, strings nor disk writes.
set(CLOG_MIN_LEVEL "" CACHE STRING "Highest log level compiled in (1-4)")
if(NOT CLOG_MIN_LEVEL STREQUAL "")
    target_compile_definitions(clog PUBLIC CLOG_MIN_LEVEL=${CLOG_MIN_LEVEL})
endif()

# Test executable (POSIX only)
option(CLOG_BUILD_TESTS "Build clog test applications" ON)
if(CLOG_BUILD_TESTS AND CLOG_MIN_LEVEL STREQUAL ""
   AND NOT CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon")
    enable_testing()
    add_executable(test_clog tests/test_clog.c)
    target_link_libraries(test_clog clog)
    add_test(NAME test_clog COMMAND test_clog)

    # The Mac backend against a fake File Manager
    add_executable(test_clog_mac tests/test_clog_mac.c src/clog_mac.c)
    target_include_directories(test_clog_mac PRIVATE include tests/mac_stubs)
    target_compile_options(test_clog_mac PRIVATE -Wno-multichar)
    add_test(NAME test_clog_mac COMMAND test_clog_mac)

    # The same tests over the Carbon calls (HCreate, HOpenDF, HGetFInfo)
    add_executable(test_clog_carbon tests/test_clog_mac.c src/clog_mac.c)
    target_include_directories(test_clog_carbon
                               PRIVATE include tests/mac_stubs)
    target_compile_definitions(test_clog_carbon PRIVATE TARGET_API_MAC_CARBON=1)
    target_compile_options(test_clog_carbon PRIVATE -Wno-multichar)
    add_test(NAME test_clog_carbon COMMAND test_clog_carbon)
endif()
