cmake_minimum_required(VERSION 3.10)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(clog VERSION 1.7.4 LANGUAGES C)
else()
    enable_language(C)          # the project adding clog may be C++ only
endif()

# C89 strict mode
set(CMAKE_C_STANDARD 90)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Warnings.  Errors only in clog's own build: a user's newer compiler must not
# stop over one.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
    if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
        add_compile_options(-Werror)
    endif()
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
add_library(clog STATIC ${CLOG_PLATFORM_SRC})
target_include_directories(clog PUBLIC include)

# Where nobody says how to optimise, -O2.  CMake's own default is nothing at all,
# and a program that sets its flags after it adds clog does not reach clog: that
# way unoptimised clogs went out in finished games.
get_directory_property(given COMPILE_OPTIONS)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT CMAKE_BUILD_TYPE
   AND NOT CMAKE_CONFIGURATION_TYPES
   AND NOT "${CMAKE_C_FLAGS};${given}" MATCHES "(^|[ ;])-O")
    target_compile_options(clog PRIVATE -O2)
endif()
# GCC 16.1's -O2 has a pass that loses the offset of some memory-to-memory moves
# on a 68000: they write elsewhere.  Older compilers do not know the option.
if(CMAKE_SYSTEM_NAME STREQUAL "Retro68")
    include(CheckCCompilerFlag)
    check_c_compiler_flag(-fno-fold-mem-offsets CLOG_HAS_NO_FOLD_MEM_OFFSETS)
    if(CLOG_HAS_NO_FOLD_MEM_OFFSETS)
        target_compile_options(clog PRIVATE -fno-fold-mem-offsets)
    endif()
endif()

# Compile levels less severe than this out of clog's users (empty keeps all
# four).  A release build passes -DCLOG_MIN_LEVEL=2: warnings and errors only,
# so the rest costs neither code, strings nor disk writes.
# A plain set() in the project that adds clog counts too: without the question,
# CMake's rules of 3.10 let the first configure throw it away.
if(NOT DEFINED CLOG_MIN_LEVEL)
    set(CLOG_MIN_LEVEL "" CACHE STRING "Least severe level compiled in (1-4)")
endif()
if(NOT CLOG_MIN_LEVEL STREQUAL "")
    target_compile_definitions(clog PUBLIC CLOG_MIN_LEVEL=${CLOG_MIN_LEVEL})
endif()

# Test executable (POSIX only).  Off in a project that adds clog, which would
# otherwise get its targets, its tests and enable_testing()
if(NOT DEFINED CLOG_BUILD_TESTS)
    set(alone OFF)
    if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
        set(alone ON)
    endif()
    option(CLOG_BUILD_TESTS "Build clog test applications" ${alone})
endif()
if(CLOG_BUILD_TESTS AND NOT CLOG_MIN_LEVEL STREQUAL ""
   AND CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    message(STATUS "CLOG_MIN_LEVEL is set: the tests are left out")
endif()
if(CLOG_BUILD_TESTS AND CLOG_MIN_LEVEL STREQUAL ""
   AND NOT CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon")
    enable_testing()
    # The POSIX backend over a clock the test can set back, an fsync and a
    # vsnprintf it can count and an fflush, fclose, fwrite, ftell and fopen it
    # can fail
    add_library(clog_faked STATIC src/clog_posix.c)
    target_include_directories(clog_faked PUBLIC include)
    target_compile_options(clog_faked PRIVATE
                           -include ${CMAKE_CURRENT_SOURCE_DIR}/tests/fakes.h)
    if(CMAKE_C_FLAGS MATCHES "mull")
        # a fortified vsnprintf or fwrite would go round the new symbol
        target_compile_options(clog_faked PRIVATE -U_FORTIFY_SOURCE)
        target_compile_definitions(clog_faked PRIVATE FAKE_BY_SYMBOL)
    else()
        target_compile_definitions(clog_faked PRIVATE
            gettimeofday=fake_gettimeofday fsync=fake_fsync
            fflush=fake_fflush fclose=fake_fclose fwrite=fake_fwrite
            ftell=fake_ftell fopen=fake_fopen)
    endif()
    add_executable(test_clog tests/test_clog.c)
    target_link_libraries(test_clog clog_faked)
    add_test(NAME test_clog COMMAND test_clog)

    # CLOG_STRIP, every CLOG_MIN_LEVEL and both: what the macros keep
    foreach(def CLOG_STRIP CLOG_STRIP,CLOG_MIN_LEVEL=2 CLOG_MIN_LEVEL=1 CLOG_MIN_LEVEL=2
                CLOG_MIN_LEVEL=3 CLOG_MIN_LEVEL=4)
        string(REGEX REPLACE "[=,]" "_" name "test_${def}")
        string(REPLACE "," ";" def "${def}")
        add_executable(${name} tests/test_strip.c)
        target_compile_definitions(${name} PRIVATE ${def})
        target_link_libraries(${name} clog)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()

    # A project that adds clog and sets the level for the whole build: its own
    # code must get the level too
    add_test(NAME test_consumer COMMAND ${CMAKE_CTEST_COMMAND}
             --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer
                              ${CMAKE_CURRENT_BINARY_DIR}/consumer
             --build-generator ${CMAKE_GENERATOR}
             --build-options -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
                             -DCLOG_MIN_LEVEL=2 -DCLOG_BUILD_TESTS=OFF
             --test-command consumer)
    # A project that sets nothing gets the library and only CLOG_ cache names
    add_test(NAME test_consumer_plain COMMAND ${CMAKE_CTEST_COMMAND}
             --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer
                              ${CMAKE_CURRENT_BINARY_DIR}/consumer_plain
             --build-generator ${CMAKE_GENERATOR}
             --build-options -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
             --test-command consumer)
    # The same, the level given by a plain set() in the project's own file
    add_test(NAME test_consumer_set COMMAND ${CMAKE_CTEST_COMMAND}
             --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer
                              ${CMAKE_CURRENT_BINARY_DIR}/consumer_set
             --build-generator ${CMAKE_GENERATOR}
             --build-options -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
                             -DCONSUMER_SETS=ON
             --test-command consumer)

    # clog is optimised in a project that says nothing of it, and as the project
    # says where it does
    foreach(case "plain;;-O2" "own;-DCMAKE_C_FLAGS=-O1;-O1"
                 "debug;-DCMAKE_BUILD_TYPE=Debug;none")
        list(GET case 0 name)
        list(GET case 1 option)
        list(GET case 2 want)
        add_test(NAME test_optimised_${name} COMMAND ${CMAKE_COMMAND}
                 -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer
                 -DBIN=${CMAKE_CURRENT_BINARY_DIR}/optimised_${name}
                 -DCC=${CMAKE_C_COMPILER} -DOPTION=${option} -DWANT=${want}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/optimised.cmake)
    endforeach()

    # The same for a C++-only project, where a C++ compiler is there
    include(CheckLanguage)
    check_language(CXX)
    if(CMAKE_CXX_COMPILER)
        add_test(NAME test_cxx_consumer COMMAND ${CMAKE_CTEST_COMMAND}
                 --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer
                                  ${CMAKE_CURRENT_BINARY_DIR}/cxx_consumer
                 --build-generator ${CMAKE_GENERATOR}
                 --build-options -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
                                 -DCONSUMER_LANGUAGE=CXX
                                 -DCLOG_BUILD_TESTS=OFF
                 --test-command consumer)
    endif()

    # clog.h, and calls to it, must compile without a warning under
    # -pedantic-errors in C89 and C++98, with gcc and with clang; a wrong
    # format argument must still be named; and a C++ program must link to the
    # C library.
    find_program(CLOG_GCC gcc)
    find_program(CLOG_GXX g++)
    find_program(CLOG_CLANG clang)
    find_program(CLOG_CLANGXX clang++)
    set(header ${CMAKE_CURRENT_SOURCE_DIR}/tests/header.cpp)
    set(wrong ${CMAKE_CURRENT_BINARY_DIR}/wrong.c)
    file(WRITE ${wrong}
         "#include \"clog.h\"\nvoid f(void) { CLOG_ERR(\"%d\", \"x\"); }\n")
    # clog.h quiets -Wvariadic-macros for itself only: after it, a variadic
    # macro of the caller's must still be named
    set(after ${CMAKE_CURRENT_BINARY_DIR}/after.c)
    file(WRITE ${after} "#include \"clog.h\"\n#define AFTER(...) __VA_ARGS__\n")
    set(strict -pedantic-errors -Wall -Wextra -Werror -Wvariadic-macros
        -I${CMAKE_CURRENT_SOURCE_DIR}/include)
    # a library built under the sanitizers links only with their run times
    string(REGEX MATCH "-fsanitize=[a-z,]+" sanitizers "${CMAKE_C_FLAGS}")
    foreach(name gcc clang)
        if(name STREQUAL "gcc")
            set(cc ${CLOG_GCC})
            set(cxx ${CLOG_GXX})
        else()
            set(cc ${CLOG_CLANG})
            set(cxx ${CLOG_CLANGXX})
        endif()
        if(NOT cc)
            message(STATUS "${name} not found: its header tests are left out")
            continue()
        endif()
        foreach(strip "" -DCLOG_STRIP)
            add_test(NAME test_header_${name}${strip} COMMAND ${cc} -std=c89
                     ${strict} ${strip} -x c -fsyntax-only ${header})
            if(cxx)
                add_test(NAME test_header_${name}_cxx${strip} COMMAND ${cxx}
                         -std=c++98 ${strict} ${strip} -fsyntax-only ${header})
            endif()
        endforeach()
        add_test(NAME test_header_${name}_format
                 COMMAND ${cc} -std=c89 ${strict} -fsyntax-only ${wrong})
        set_tests_properties(test_header_${name}_format PROPERTIES
                             PASS_REGULAR_EXPRESSION "error=format|Wformat")
        add_test(NAME test_header_${name}_after
                 COMMAND ${cc} -std=c89 ${strict} -fsyntax-only ${after})
        set_tests_properties(test_header_${name}_after PROPERTIES
                             PASS_REGULAR_EXPRESSION "variadic")
        if(cxx)
            # without extern "C" this does not link; the second test runs it
            set(program ${CMAKE_CURRENT_BINARY_DIR}/header_${name}_cpp)
            add_test(NAME test_header_${name}_link COMMAND ${cxx} -std=c++98
                     ${strict} ${sanitizers} ${header} $<TARGET_FILE:clog>
                     -o ${program})
            add_test(NAME test_header_${name}_run COMMAND ${program})
            set_tests_properties(test_header_${name}_link PROPERTIES
                                 FIXTURES_SETUP header_${name})
            set_tests_properties(test_header_${name}_run PROPERTIES
                                 FIXTURES_REQUIRED header_${name})
        endif()
    endforeach()

    # Anything but 1 to 4 must not compile: an enum name reads as 0
    foreach(bad CLOG_LVL_WARN 0 5)
        add_test(NAME test_bad_min_level_${bad}
                 COMMAND ${CMAKE_C_COMPILER} -fsyntax-only -DCLOG_MIN_LEVEL=${bad}
                         -I ${CMAKE_CURRENT_SOURCE_DIR}/include
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_strip.c)
        set_tests_properties(test_bad_min_level_${bad} PROPERTIES
                             PASS_REGULAR_EXPRESSION "must be a number")
    endforeach()

    # The Mac backend against a fake File Manager.  -Wno-multichar: Mac file
    # types such as 'TEXT' are multi-character constants, which GCC warns of
    add_library(clog_mac_faked STATIC src/clog_mac.c)
    target_include_directories(clog_mac_faked PUBLIC include tests/mac_stubs)
    target_compile_options(clog_mac_faked PUBLIC -Wno-multichar)
    add_executable(test_clog_mac tests/test_clog_mac.c)
    target_link_libraries(test_clog_mac clog_mac_faked)
    add_test(NAME test_clog_mac COMMAND test_clog_mac)

    # The same tests over the Carbon calls (HCreate, HOpenDF, HGetFInfo)
    add_executable(test_clog_carbon tests/test_clog_mac.c src/clog_mac.c)
    target_include_directories(test_clog_carbon
                               PRIVATE include tests/mac_stubs)
    target_compile_definitions(test_clog_carbon PRIVATE TARGET_API_MAC_CARBON=1)
    target_compile_options(test_clog_carbon PRIVATE -Wno-multichar)
    add_test(NAME test_clog_carbon COMMAND test_clog_carbon)

    # No heap, in either backend
    foreach(lib clog clog_mac_faked)
        add_test(NAME test_no_heap_${lib} COMMAND ${CMAKE_COMMAND}
                 -DNM=${CMAKE_NM} -DLIB=$<TARGET_FILE:${lib}>
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no_heap.cmake)
    endforeach()
endif()

# The cost of a log call on a 68000, where a GameKit checkout is at hand
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR AND CLOG_BUILD_TESTS
   AND CMAKE_SYSTEM_NAME STREQUAL "Retro68")
    set(GAMEKIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../gamekit" CACHE PATH
        "A GameKit checkout, for its 68000 simulator")
    if(EXISTS ${GAMEKIT_DIR}/tools/sim68k/sim.c)
        include(tests/cycles.cmake)
    else()
        message(STATUS "No GameKit at ${GAMEKIT_DIR}: the cycles test is left out")
    endif()
endif()

# cmake --build <dir> --target health: the 600 lines, function sizes (lizard),
# dead code and other findings (cppcheck, clang-tidy, shellcheck) and clones of
# 10 lines or more (jscpd).  Only when clog is the project, so that the name is
# not taken from a project that adds clog.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR
   AND NOT CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon")
    # complexity 15, 60 lines, 7 parameters; no clone at all.
    # The analyzer is told to look into headers: clog_write is in one.
    # One file a run: clang-tidy 18 invents a va_list finding in the second.
    # staticFunction is off: it asks for clog_shutdown to be static, which is
    # public and used by programs.
    set(tidy)
    foreach(file src/clog_posix.c src/clog_mac.c tests/test_clog.c
                 tests/test_clog_mac.c)
        list(APPEND tidy COMMAND clang-tidy --quiet --warnings-as-errors=* ${file}
             -- -std=gnu89 -Iinclude -Itests/mac_stubs -Wno-multichar
             -Xclang -analyzer-opt-analyze-headers)
    endforeach()
    add_custom_target(health
        COMMAND ${CMAKE_COMMAND} -P tools/line_limit.cmake
        COMMAND ${CMAKE_COMMAND} -P tools/unused.cmake
        COMMAND lizard -C 15 -L 60 -a 7 --warnings_only src include tests
        COMMAND cppcheck --quiet --error-exitcode=1 --enable=unusedFunction
                --check-level=exhaustive --suppress=staticFunction
                --suppress-xml=tools/cppcheck-unused.xml -Iinclude src
        COMMAND cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c89
                --enable=warning,style,performance,portability
                --check-level=exhaustive --suppress=missingIncludeSystem
                -Iinclude -Itests/mac_stubs src tests
        ${tidy}
        COMMAND clang-tidy --quiet --warnings-as-errors=* tests/test_strip.c
                -- -std=gnu89 -Iinclude -DCLOG_STRIP
        COMMAND shellcheck tests/old_gcc.sh
        COMMAND jscpd --min-lines 10 --ignore-identifiers --threshold 0
                --formats-exts c:c,h --reporters console
                src include
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM)
endif()

# cmake --build <dir> --target mutants: mutation testing (tools/mutants.cmake)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    add_custom_target(mutants COMMAND ${CMAKE_COMMAND} -DBIN=${CMAKE_BINARY_DIR}/mutants -DMIN=80 -P tools/mutants.cmake
                      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} USES_TERMINAL)
endif()
