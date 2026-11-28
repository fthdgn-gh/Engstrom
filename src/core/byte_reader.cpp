#include "core/byte_reader.h"

#include <cstdint>
#include <cstring>

namespace core {

ByteReader::ByteReader(const std::vector<uint8_t>& data, std::string sourceName)
    : data_(data), sourceName_(std::move(sourceName)) {}

void ByteReader::require(size_t count) const {
    if (count > data_.size() - offset_) {
        fail("needs " + std::to_string(count) + " more bytes but only " + std::to_string(remaining()) +
             " remain");
    }
}

void ByteReader::fail(const std::string& what) const {
    throw ParseError(sourceName_ + " at offset " + std::to_string(offset_) + ": " + what);
}

uint8_t ByteReader::u8() {
    require(1);
    return data_[offset_++];
}

uint16_t ByteReader::u16() {
    require(2);
    uint16_t v = uint16_t(data_[offset_] | (data_[offset_ + 1] << 8));
    offset_ += 2;
    return v;
}

uint32_t ByteReader::u32() {
    require(4);
    uint32_t v = uint32_t(data_[offset_]) | (uint32_t(data_[offset_ + 1]) << 8) |
                 (uint32_t(data_[offset_ + 2]) << 16) | (uint32_t(data_[offset_ + 3]) << 24);
    offset_ += 4;
    return v;
}

int32_t ByteReader::i32() {
    return int32_t(u32());
}

float ByteReader::f32() {
    uint32_t bits = u32();
    float v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}

std::string fixedText(const char* field, size_t size) {
    const void* nul = std::memchr(field, 0, size);
    return std::string(field, nul ? size_t(static_cast<const char*>(nul) - field) : size);
}

std::string ByteReader::fixedString(size_t size) {
    require(size);
    std::string text = fixedText(reinterpret_cast<const char*>(data_.data() + offset_), size);
    offset_ += size;
    return text;
}

std::vector<uint8_t> ByteReader::bytes(size_t count) {
    require(count);
    std::vector<uint8_t> out(data_.begin() + std::ptrdiff_t(offset_), data_.begin() + std::ptrdiff_t(offset_ + count));
    offset_ += count;
    return out;
}

void ByteReader::skip(size_t count) {
    require(count);
    offset_ += count;
}

void ByteReader::seek(size_t offset) {
    if (offset > data_.size()) {
        fail("seek to " + std::to_string(offset) + " past the end (" + std::to_string(data_.size()) + ")");
    }
    offset_ = offset;
}

} // namespace core
