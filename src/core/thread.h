#pragma once

// A thread with a stack of a size given (std::thread cannot set one): the
// code Engstrom runs on its own threads (jobs, the sound's decoding, a
// movie's) was written for a main thread's stack, larger than some targets'
// default for a thread. Joined when it goes.

#include <cstddef>
#include <functional>
#include <memory>

namespace core {

class Thread {
public:
    static constexpr size_t kStackBytes = 1 << 20;

    Thread() = default;
    explicit Thread(std::function<void()> body, size_t stackBytes = kStackBytes);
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
