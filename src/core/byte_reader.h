#pragma once

// Bounds-checked little-endian reader for game files.
//
// Files are parsed field by field rather than by casting bytes to structs,
// so the code works the same on 32- and 64-bit targets of any alignment
// (docs/port/architecture.md, "Principles").

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace core {

// Thrown when a file is shorter than its own headers say, or a value is
// out of range. The message names the file and offset.
class ParseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// The text of a fixed-size field of `size` bytes: up to its first NUL, or
// all of it when there is none (strnlen, which is POSIX, not C++).
std::string fixedText(const char* field, size_t size);

class ByteReader {
public:
    ByteReader(const std::vector<uint8_t>& data, std::string sourceName);

    uint8_t u8();
    uint16_t u16();
    uint32_t u32();
    int32_t i32();
    float f32();

    // A fixed-size text field: reads `size` bytes and returns the text up to
    // the first NUL. Bytes after the NUL are ignored (they often hold
    // leftover memory from the original tools).
    std::string fixedString(size_t size);

    // Copies `count` raw bytes.
    std::vector<uint8_t> bytes(size_t count);

    void skip(size_t count);
    void seek(size_t offset);

    size_t offset() const { return offset_; }
    size_t size() const { return data_.size(); }
    size_t remaining() const { return data_.size() - offset_; }
    bool atEnd() const { return offset_ == data_.size(); }
    const std::string& sourceName() const { return sourceName_; }

    // Throws ParseError mentioning the current offset.
    [[noreturn]] void fail(const std::string& what) const;

private:
    void require(size_t count) const;

    const std::vector<uint8_t>& data_;
    std::string sourceName_;
    size_t offset_ = 0;
};

} // namespace core
