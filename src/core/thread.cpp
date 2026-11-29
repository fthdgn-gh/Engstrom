#include "core/thread.h"

#include "core/log.h"

#include <utility>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif
#if defined(__vita__)
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>
#endif

namespace core {

namespace {

#if defined(_WIN32)
DWORD WINAPI entry(LPVOID body) {
    (*static_cast<std::function<void()>*>(body))();
    return 0;
}
void* start(std::function<void()>* body, size_t stack) {
    return CreateThread(nullptr, stack, entry, body, 0, nullptr);
}
void finish(void* handle) {
    WaitForSingleObject(static_cast<HANDLE>(handle), INFINITE);
    CloseHandle(static_cast<HANDLE>(handle));
}
#else
void* entry(void* body) {
    (*static_cast<std::function<void()>*>(body))();
    return nullptr;
}
void* start(std::function<void()>* body, size_t stack) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stack);
    auto* thread = new pthread_t;
    const bool ok = pthread_create(thread, &attr, entry, body) == 0;
    pthread_attr_destroy(&attr);
    if (!ok) {
        delete thread;
        return nullptr;
    }
    return thread;
}
void finish(void* handle) {
    auto* thread = static_cast<pthread_t*>(handle);
    pthread_join(*thread, nullptr);
    delete thread;
}
#endif

} // namespace

void placeThisThread(CoreUse use) {
#if defined(__vita__)
    const int mask = use == CoreUse::Main         ? SCE_KERNEL_CPU_MASK_USER_0
                     : use == CoreUse::Jobs       ? SCE_KERNEL_CPU_MASK_USER_1
                     : use == CoreUse::Background ? SCE_KERNEL_CPU_MASK_USER_2
                                                  : SCE_KERNEL_CPU_MASK_USER_ALL;
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), mask);
#else
    (void)use;
#endif
}

Thread::Thread(std::function<void()> body, CoreUse use, size_t stackBytes)
    : body_(std::make_unique<std::function<void()>>([use, body = std::move(body)] {
          placeThisThread(use);
          body();
      })) {
    handle_ = start(body_.get(), stackBytes);
    if (!handle_) logError("could not start a thread");
}

Thread::Thread(Thread&& other) noexcept
    : body_(std::move(other.body_)), handle_(std::exchange(other.handle_, nullptr)) {}

Thread& Thread::operator=(Thread&& other) noexcept {
    if (this != &other) {
        join();
        body_ = std::move(other.body_);
        handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
}

void Thread::join() {
    if (!handle_) return;
    finish(handle_);
    handle_ = nullptr;
}

} // namespace core
