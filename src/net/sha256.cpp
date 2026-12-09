#include "net/sha256.h"

#include <mbedtls/sha256.h>

namespace net {

struct Sha256::State {
    mbedtls_sha256_context context;
};

Sha256::Sha256() : state_(std::make_unique<State>()) {
    mbedtls_sha256_init(&state_->context);
    mbedtls_sha256_starts(&state_->context, 0);
}

Sha256::~Sha256() {
    mbedtls_sha256_free(&state_->context);
}

void Sha256::add(const uint8_t* data, size_t size) {
    mbedtls_sha256_update(&state_->context, data, size);
}

std::string Sha256::hex() {
    unsigned char sum[32];
    mbedtls_sha256_finish(&state_->context, sum);
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (const unsigned char b : sum) {
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return out;
}

} // namespace net
