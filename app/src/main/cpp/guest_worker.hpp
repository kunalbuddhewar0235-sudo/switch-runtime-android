#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace switchruntime {

// Dedicated host pthread used to serialize guest-runtime preparation and
// lifecycle work. Tasks execute as ordinary Android/Bionic host code only.
// This worker deliberately has no guest-entry or TPIDR_EL0 switching API.
class GuestWorker final {
public:
    using Task = std::function<void()>;

    GuestWorker() = default;
    // The owner must stop/destroy this object from a non-worker host thread.
    ~GuestWorker();
    GuestWorker(const GuestWorker&) = delete;
    GuestWorker& operator=(const GuestWorker&) = delete;

    bool start();
    bool post(Task task);
    void wait_idle();
    void stop();

    bool running() const;
    bool is_worker_thread() const;

private:
    void run() noexcept;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable idle_;
    std::deque<Task> tasks_;
    std::thread thread_;
    std::thread::id worker_id_{};
    std::size_t active_tasks_ = 0;
    bool started_ = false;
    bool stopping_ = false;
};

} // namespace switchruntime
