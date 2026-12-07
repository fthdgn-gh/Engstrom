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
    if(VITA)
        # FFmpeg's enums are ints there too (tools/vita/build_ffmpeg.sh);
        # the linker's note that sizes differ between objects is expected.
        target_compile_options(engstrom_video PRIVATE -fno-short-enums)
        target_link_options(engstrom_video INTERFACE -Wl,--no-enum-size-warning)
        target_link_libraries(engstrom_video PRIVATE m)
    elseif(WIN32)
        target_link_libraries(engstrom_video PRIVATE bcrypt)  # libavutil's random seed
    elseif(ANDROID)
        # The game is a shared library there (libmain.so): FFmpeg's names
        # kept inside it, as its arm64 assembly reaches its tables directly
        # (a name another library could replace cannot be reached so).
        list(TRANSFORM _ffmpeg_libs PREPEND lib OUTPUT_VARIABLE _ffmpeg_archives)
        list(TRANSFORM _ffmpeg_archives APPEND .a)
        list(JOIN _ffmpeg_archives ":" _ffmpeg_archives)
        target_link_options(engstrom_video INTERFACE "-Wl,--exclude-libs,${_ffmpeg_archives}")
        target_link_libraries(engstrom_video PRIVATE m)
    else()
        target_link_libraries(engstrom_video PRIVATE m)
    endif()
else()
    message(STATUS "Movies: no FFmpeg found (run tools/build_ffmpeg.sh); movies will not play")
    add_library(engstrom_video STATIC none/decoder_none.cpp)
endif()
target_link_libraries(engstrom_video PUBLIC engstrom_core)
target_compile_options(engstrom_video PRIVATE ${ENGSTROM_WARNINGS})
