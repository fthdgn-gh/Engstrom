# Applies cmake/sdl3/*.patch to the SDL checkout FetchContent made (its
# PATCH_COMMAND, run in the source folder): cmake -DGIT=<git> -P this file.
# A patch already in place is left alone, so a reconfigure does not fail.
# --ignore-whitespace: the patches have LF ends, a Windows checkout CRLF.
file(GLOB patches "${CMAKE_CURRENT_LIST_DIR}/*.patch")
list(SORT patches)
foreach(patch IN LISTS patches)
    execute_process(COMMAND "${GIT}" apply --reverse --check --ignore-whitespace "${patch}"
                    RESULT_VARIABLE applied OUTPUT_QUIET ERROR_QUIET)
    if(applied EQUAL 0)
        continue()
    endif()
    execute_process(COMMAND "${GIT}" apply --ignore-whitespace "${patch}" RESULT_VARIABLE failed)
    if(NOT failed EQUAL 0)
        message(FATAL_ERROR "SDL patch did not apply: ${patch}")
    endif()
    message(STATUS "SDL patched: ${patch}")
endforeach()
