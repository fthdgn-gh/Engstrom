#pragma once

// A thread with a stack of a size given (std::thread cannot set one): the
// code Engstrom runs on its own threads (jobs, the sound's decoding, a
// movie's) was written for a main thread's stack, larger than some targets'
// default for a thread. Joined when it goes.
//
// A thread may say which core it belongs on. Only the Vita takes it (three
// cores, and its threads left alone crowd the main thread's): the main
// thread on the first, the jobs and a movie's decoding on the second, the
// sound's mixing and decoding on the third. Elsewhere the system places
// them.

#include <cstddef>
#include <functional>
#include <memory>

namespace core {

enum class CoreUse { Any, Main, Jobs, Background };

// Puts the calling thread on its core (the main thread, and threads made by
// others: SDL's sound threads).
void placeThisThread(CoreUse use);

class Thread {
public:
    static constexpr size_t kStackBytes = 1 << 20;

    Thread() = default;
    explicit Thread(std::function<void()> body, CoreUse use = CoreUse::Any, size_t stackBytes = kStackBytes);
    ~Thread() { join(); }
    Thread(Thread&& other) noexcept;
    Thread& operator=(Thread&& other) noexcept;
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    bool joinable() const { return handle_ != nullptr; }
    void join();

private:
    std::unique_ptr<std::function<void()>> body_;  // kept where the thread reads it
    void* handle_ = nullptr;                       // the platform's (thread.cpp)
};

} // namespace core
