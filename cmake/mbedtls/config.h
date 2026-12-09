/* Engstrom's changes to Mbed TLS's default config (its MBEDTLS_USER_CONFIG_FILE;
 * cmake/Dependencies.cmake). Only HTTPS as a client is used (src/net), on
 * every target alike.
 *
 * Random bytes: each target's own strong source (entropy.c, built into
 * mbedcrypto), not Mbed TLS's, which knows only Unix and Windows. */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT

/* Unix-and-Windows-only modules: src/net has its own sockets; no DTLS, no
 * files (the certificates are read by the port, then parsed from memory). */
#undef MBEDTLS_NET_C
#undef MBEDTLS_TIMING_C
#undef MBEDTLS_FS_IO
#undef MBEDTLS_PSA_ITS_FILE_C
#undef MBEDTLS_PSA_CRYPTO_STORAGE_C
