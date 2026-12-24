# What a log call costs a 68000 (tests/cycles.c), against tests/cycles.txt, in
# the Retro68 68k toolchain's build, on the simulator of a GameKit checkout.
# A new table is written to the build directory as cycles.txt: look at the
# difference, then copy it over tests/cycles.txt.  Included by CMakeLists.txt.
#
# Run as a script (-P), it makes that table and compares.
if(CMAKE_SCRIPT_MODE_FILE)
    execute_process(COMMAND ${SIM} ${ELF} OUTPUT_VARIABLE table RESULT_VARIABLE failed)
    execute_process(COMMAND ${SIZE} ${OBJECT} OUTPUT_VARIABLE sizes)
    if(failed OR NOT sizes MATCHES "\n *([0-9]+)\t *([0-9]+)\t *([0-9]+)")
        message(FATAL_ERROR "${ELF}: ${failed}")
    endif()
    file(WRITE cycles.txt "${table}code and data of clog_mac.c, bytes: \
${CMAKE_MATCH_1} + ${CMAKE_MATCH_2} + ${CMAKE_MATCH_3}\n")
    execute_process(COMMAND diff -u ${WANT} cycles.txt RESULT_VARIABLE differs)
    if(differs)
        message(FATAL_ERROR "not as in ${WANT}")
    endif()
    return()
endif()

enable_testing()
find_program(CLOG_HOST_CC NAMES gcc cc HINTS /usr/bin)
string(REGEX REPLACE "gcc$" "ld.real" ld ${CMAKE_C_COMPILER})
string(REGEX REPLACE "gcc$" "size" size ${CMAKE_C_COMPILER})
set(sim_dir ${GAMEKIT_DIR}/tools/sim68k)
add_custom_command(OUTPUT sim68k DEPENDS ${sim_dir}/sim.c
    COMMAND ${CLOG_HOST_CC} -O2 -o sim68k ${sim_dir}/sim.c)
foreach(lib c gcc)
    execute_process(COMMAND ${CMAKE_C_COMPILER} -print-file-name=lib${lib}.a
        OUTPUT_VARIABLE lib_${lib} OUTPUT_STRIP_TRAILING_WHITESPACE)
endforeach()

# -O2 as the games build; CLOG_MIN_LEVEL=2 to have a level compiled out
add_library(clog_cycles OBJECT src/clog_mac.c tests/cycles.c)
target_include_directories(clog_cycles PRIVATE include tests/mac_stubs ${sim_dir})
target_compile_definitions(clog_cycles PRIVATE CLOG_MIN_LEVEL=2)
target_compile_options(clog_cycles PRIVATE -std=gnu89 -O2 -Wno-multichar)
add_custom_command(OUTPUT cycles.elf COMMAND_EXPAND_LISTS
    DEPENDS clog_cycles $<TARGET_OBJECTS:clog_cycles> ${sim_dir}/link.ld
    COMMAND ${ld} -T ${sim_dir}/link.ld -o cycles.elf
        $<TARGET_OBJECTS:clog_cycles> ${lib_c} ${lib_gcc})
add_custom_target(cycles_elf ALL DEPENDS sim68k cycles.elf)
add_test(NAME cycles COMMAND ${CMAKE_COMMAND} -DSIM=./sim68k -DELF=cycles.elf
    -DSIZE=${size} -DWANT=${CMAKE_CURRENT_SOURCE_DIR}/tests/cycles.txt
    "-DOBJECT=$<FILTER:$<TARGET_OBJECTS:clog_cycles>,INCLUDE,clog_mac>"
    -P ${CMAKE_CURRENT_LIST_FILE})
