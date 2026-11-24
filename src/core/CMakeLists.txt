# Core: files, archives, the install and mod layers, text, maths, logging.

add_library(engstrom_core STATIC
    byte_reader.cpp
    compress.cpp
    dat_archive.cpp
    game_files.cpp
    layers.cpp
    log.cpp
    png.cpp
    text.cpp
)
target_include_directories(engstrom_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_core PRIVATE ZLIB::ZLIB)
target_compile_options(engstrom_core PRIVATE ${ENGSTROM_WARNINGS})
