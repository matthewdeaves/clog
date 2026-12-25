# clog takes no heap: no object in LIB may ask for an allocator.
# cmake -DNM=nm -DLIB=file -P no_heap.cmake
execute_process(COMMAND ${NM} -u ${LIB} OUTPUT_VARIABLE used
                RESULT_VARIABLE failed)
if(failed OR NOT used MATCHES "snprintf")   # the list must be a real one
    message(FATAL_ERROR "${NM} did not list what ${LIB} uses")
endif()
set(takes "malloc|calloc|realloc|reallocarray|free|strn?dup|v?asprintf|valloc|memalign")
set(takes "${takes}|posix_memalign|aligned_alloc|TempNewHandle|New(Empty)?(Ptr|Handle)[A-Za-z]*")
if(used MATCHES "[ _](${takes})(@[^\n]*)?\n")
    message(FATAL_ERROR "${LIB} uses the heap: ${CMAKE_MATCH_1}")
endif()
