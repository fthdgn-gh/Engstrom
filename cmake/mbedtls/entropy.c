/* Random bytes for Mbed TLS (MBEDTLS_ENTROPY_HARDWARE_ALT, cmake/mbedtls/config.h):
 * each target's own strong source. Built into mbedcrypto, which calls it. */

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
