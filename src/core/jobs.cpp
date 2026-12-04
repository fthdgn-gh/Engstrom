#include "core/jobs.h"

#include "core/log.h"

#include <chrono>
#include <cstdio>

namespace core {

struct Jobs::Ticket::State {
    std::mutex mutex;
    std::condition_variable doneSignal;
    bool done = false;
};

Jobs::Ticket& Jobs::Ticket::operator=(Ticket&& other) noexcept {
    if (this != &other) {
        wait();
        state_ = std::move(other.state_);
    }
    return *this;
}

void Jobs::Ticket::wait() {
    if (!state_) return;
    std::unique_lock<std::mutex> lock(state_->mutex);
    state_->doneSignal.wait(lock, [this] { return state_->done; });
    lock.unlock();
    state_.reset();
}

bool Jobs::Ticket::done() const {
    if (!state_) return true;
    const std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->done;
}

namespace {

// A fixed amount of arithmetic, for timing threads against each other.
double spin() {
    volatile double x = 1.0;
    for (int i = 0; i < 2000000; ++i) x = x * 1.0000001 + 0.0000001;
    return x;
}

double millisecondsOf(const std::function<void()>& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

Jobs::Jobs(int workers) {
    for (int i = 0; i < workers; ++i) {
        Thread t([this] { run(); }, CoreUse::Jobs);
        if (t.joinable()) threads_.push_back(std::move(t));
    }
}

Jobs::~Jobs() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    threads_.clear();  // (each joins as it goes)
}

Jobs::Ticket Jobs::start(std::function<void()> work) {
    Ticket ticket;
    ticket.state_ = std::make_shared<Ticket::State>();
    if (threads_.empty()) {  // no workers: run here
        work();
        ticket.state_->done = true;
        return ticket;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back({std::move(work), ticket.state_});
    }
    wake_.notify_one();
    return ticket;
}

void Jobs::run() {
    for (;;) {
        Queued job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || !queue_.empty(); });
            if (queue_.empty()) return;  // (quit, nothing left)
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        job.work();
        {
            const std::lock_guard<std::mutex> lock(job.state->mutex);
            job.state->done = true;
        }
        job.state->doneSignal.notify_all();
    }
}

Jobs& jobs() {
    static Jobs pool(1);
    static const bool checked = [] {
        if (!diagnosticsOn()) return true;  // (the check costs two spins)
        // Whether a job really runs beside the caller: the same arithmetic
        // alone, then on both threads at once (about as long: two cores;
        // about twice: one shared).
        const double alone = millisecondsOf([] { spin(); });
        const double together = millisecondsOf([] {
            Jobs::Ticket t = pool.start([] { spin(); });
            spin();
            t.wait();
        });
        char line[160];
        std::snprintf(line, sizeof line, "jobs: %d worker(s); a spin alone %.1f ms, beside a job %.1f ms (%s)",
                      pool.workers(), alone, together,
                      together < alone * 1.5 ? "in parallel" : "NOT in parallel: one core shared");
        logDiagnostic(line);
        return true;
    }();
    (void)checked;
    return pool;
}

} // namespace core
