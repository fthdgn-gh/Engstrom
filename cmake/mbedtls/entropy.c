/* What Mbed TLS needs from each target (cmake/mbedtls/config.h), built into
 * mbedcrypto: random bytes (MBEDTLS_ENTROPY_HARDWARE_ALT), each target's own
 * strong source, and on the Vita and the Switch a clock. */

/* Mbed TLS builds as C99, where Linux's headers hide POSIX 2008 (O_CLOEXEC). */
#if (defined(__linux__) || defined(__ANDROID__)) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#elif defined(__vita__)
#include <psp2/kernel/rng.h>
#elif defined(__SWITCH__)
#include <switch/kernel/random.h>
#elif defined(__PROSPERO__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <stdlib.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen);

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
    (void)data;
    *olen = 0;
#if defined(_WIN32)
    if (BCryptGenRandom(NULL, output, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return -1;
#elif defined(__vita__)
    /* At most 64 bytes a call. */
    for (size_t done = 0; done < len;) {
        const size_t n = len - done < 64 ? len - done : 64;
        if (sceKernelGetRandomNumber(output + done, n) < 0) return -1;
        done += n;
    }
#elif defined(__SWITCH__)
    randomGet(output, len);
#elif defined(__PROSPERO__) || defined(__APPLE__) || defined(__FreeBSD__)
    arc4random_buf(output, len);
#else
    /* Linux and Android. */
    const int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    for (size_t done = 0; done < len;) {
        const ssize_t n = read(fd, output + done, len - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            close(fd);
            return -1;
        }
        done += (size_t)n;
    }
    close(fd);
#endif
    *olen = len;
    return 0;
}

#if defined(__vita__) || defined(__SWITCH__)
#include <mbedtls/platform_time.h>
#include <time.h>

/* (MBEDTLS_PLATFORM_MS_TIME_ALT, config.h.) Seconds are enough: only the
 * age of a TLS 1.3 session ticket is measured with it. */
mbedtls_ms_time_t mbedtls_ms_time(void) {
    return (mbedtls_ms_time_t)time(NULL) * 1000;
}
#endif
