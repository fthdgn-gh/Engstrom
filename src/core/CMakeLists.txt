# Core: files, archives, the install and mod layers, config files, text, maths,
# logging.

add_library(engstrom_core STATIC
    byte_reader.cpp
    compress.cpp
    config_file.cpp
    dat_archive.cpp
    folders.cpp
    game_files.cpp
    storage.cpp
    jobs.cpp
    layers.cpp
    mod_tree.cpp
    version.cpp
    zip.cpp
    zip_tree.cpp
    log.cpp
    sections.cpp
    sound_files.cpp
    png.cpp
    text.cpp
    thread.cpp
)
target_include_directories(engstrom_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
find_package(Threads REQUIRED)
target_link_libraries(engstrom_core PUBLIC tomlplusplus::tomlplusplus Threads::Threads PRIVATE ZLIB::ZLIB)
# toml++ compiled once (config_file.cpp), without its writers.
target_compile_definitions(engstrom_core PUBLIC TOML_HEADER_ONLY=0 TOML_ENABLE_FORMATTERS=0)
if(ENGSTROM_LOGS)
    target_compile_definitions(engstrom_core PUBLIC ENGSTROM_LOGS=1)
endif()
target_compile_options(engstrom_core PRIVATE ${ENGSTROM_WARNINGS})
# Engstrom's version (core/version.h), for mods' `engstrom` requirement.
set_source_files_properties(version.cpp PROPERTIES COMPILE_DEFINITIONS "ENGSTROM_VERSION=\"${PROJECT_VERSION}\"")
