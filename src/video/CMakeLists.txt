# Movies (docs/port/frontend.md, "Movies"): the FFmpeg backend when a build
# of FFmpeg made by tools/build_ffmpeg.sh is found, else a stand-in that
# opens nothing.

set(ENGSTROM_FFMPEG_DIR "${PROJECT_SOURCE_DIR}/build/deps/ffmpeg-${ENGSTROM_TARGET}" CACHE PATH
    "FFmpeg built by tools/build_ffmpeg.sh (include/ and lib/); empty: no movies")

set(_ffmpeg_libs avformat avcodec swscale swresample avutil)
set(_ffmpeg_found FALSE)
if(ENGSTROM_FFMPEG_DIR AND EXISTS "${ENGSTROM_FFMPEG_DIR}/include/libavcodec/avcodec.h")
    set(_ffmpeg_found TRUE)
    foreach(lib ${_ffmpeg_libs})
        if(NOT EXISTS "${ENGSTROM_FFMPEG_DIR}/lib/lib${lib}.a")
            set(_ffmpeg_found FALSE)
        endif()
    endforeach()
endif()

if(_ffmpeg_found)
    message(STATUS "Movies: FFmpeg in ${ENGSTROM_FFMPEG_DIR}")
    add_library(engstrom_video STATIC ffmpeg/decoder_ffmpeg.cpp)
    target_include_directories(engstrom_video PRIVATE "${ENGSTROM_FFMPEG_DIR}/include")
    foreach(lib ${_ffmpeg_libs})
        target_link_libraries(engstrom_video PRIVATE "${ENGSTROM_FFMPEG_DIR}/lib/lib${lib}.a")
    endforeach()
    if(WIN32)
        target_link_libraries(engstrom_video PRIVATE bcrypt)  # libavutil's random seed
    else()
        target_link_libraries(engstrom_video PRIVATE m)
    endif()
else()
    message(STATUS "Movies: no FFmpeg found (run tools/build_ffmpeg.sh); movies will not play")
    add_library(engstrom_video STATIC none/decoder_none.cpp)
endif()
target_link_libraries(engstrom_video PUBLIC engstrom_core)
target_compile_options(engstrom_video PRIVATE ${ENGSTROM_WARNINGS})
