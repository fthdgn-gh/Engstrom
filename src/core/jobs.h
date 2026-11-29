#pragma once

// Work handed to other threads while the caller goes on with its own: a
// small pool of worker threads (core::jobs()) that runs what it is given in
// turn. A job is started, the caller does something else, then waits for
// it (a Ticket); a ticket waits for its job when it goes, so a job never
// outlives the code that started it. What a job touches must be left alone
// by the caller until then (each use says what it may touch).
//
// Workers are made with a stack of their own size (kStackBytes): what runs
// as a job was written for the main thread's, larger than some targets'
// default for a thread.

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace core {

class Jobs {
public:
    static constexpr size_t kStackBytes = 1 << 20;

    explicit Jobs(int workers);
    ~Jobs();
    Jobs(const Jobs&) = delete;
    Jobs& operator=(const Jobs&) = delete;

    // A started job: wait() (or letting it go) waits till it has run.
    class Ticket {
    public:
        Ticket() = default;
        Ticket(Ticket&&) noexcept = default;
        Ticket& operator=(Ticket&& other) noexcept;
        ~Ticket() { wait(); }
        void wait();

    private:
        friend class Jobs;
        struct State;
        std::shared_ptr<State> state_;
    };

    Ticket start(std::function<void()> work);
    int workers() const { return int(threads_.size()); }

private:
    struct Queued {
        std::function<void()> work;
        std::shared_ptr<Ticket::State> state;
    };
    void run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Queued> queue_;
    bool quit_ = false;
    std::function<void()> body_;  // what each worker runs (run())
    std::vector<void*> threads_;  // the platform's thread handles (jobs.cpp)
};

// The program's pool, started on first use: one worker (the targets' spare
// cores also run the sound's mixing and decoding).
Jobs& jobs();

} // namespace core
