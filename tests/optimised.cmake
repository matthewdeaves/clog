# With which -O a project that adds clog gets it: WANT, or "none".
execute_process(COMMAND ${CMAKE_COMMAND} -S ${SOURCE} -B ${BIN}
                        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
                        -DCMAKE_C_COMPILER=${CC} -DCLOG_BUILD_TESTS=OFF ${OPTION}
                OUTPUT_QUIET RESULT_VARIABLE failed)
if(failed)
    message(FATAL_ERROR "the project does not configure")
endif()
file(STRINGS ${BIN}/compile_commands.json line REGEX "command.*clog_posix")
if(NOT line)
    message(FATAL_ERROR "the project does not compile clog")
endif()
string(REGEX MATCHALL " -O[0-9a-z]*" got "${line}")
string(STRIP "${got}" got)
if(NOT got)
    set(got none)
endif()
if(NOT "${got}" STREQUAL "${WANT}")
    message(FATAL_ERROR "clog is built with \"${got}\", not \"${WANT}\": ${line}")
endif()
