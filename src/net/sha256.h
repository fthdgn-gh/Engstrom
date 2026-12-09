#pragma once

// SHA-256 as bytes come (a download checked against its catalog's sum).

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace net {

class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    void add(const uint8_t* data, size_t size);
    // The sum in lower-case hex (64 characters); ends the sum.
    std::string hex();

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace net
