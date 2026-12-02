# Writes a file's bytes into a C++ source as an array (plain CMake, so every
# toolchain builds it): run as a script,
#   cmake -DIN=<file> -DOUT=<file.cpp> -DNAME=<symbol> -DNAMESPACE=<ns> -P EmbedFile.cmake
# giving `const unsigned char <ns>::<symbol>[]` and `<symbol>Size`.

file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" length)
math(EXPR size "${length} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
# Lines of 32 bytes (160 characters with "0x..,").
string(REGEX REPLACE "((0x..,){32})" "\\1\n" bytes "${bytes}")
get_filename_component(source "${IN}" NAME)
file(WRITE "${OUT}"
    "// Generated from ${source} by cmake/EmbedFile.cmake: do not edit.\n"
    "#include <cstddef>\n\n"
    "namespace ${NAMESPACE} {\n\n"
    "extern const unsigned char ${NAME}[];\n"
    "extern const std::size_t ${NAME}Size;\n"
    "const unsigned char ${NAME}[] = {\n${bytes}0};\n"
    "const std::size_t ${NAME}Size = ${size};\n\n"
    "} // namespace ${NAMESPACE}\n")
