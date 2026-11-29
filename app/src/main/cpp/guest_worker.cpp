#include "guest_worker.hpp"

#include <utility>

namespace switchruntime {

GuestWorker::~GuestWorker() {
    stop();
}

bool GuestWorker::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_ || thread_.joinable()) return false;
    stopping_ = false;
    try {
        thread_ = std::thread(&GuestWorker::run, this);
    } catch (...) {
        return false;
    }
    started_ = true;
    return true;
}

bool GuestWorker::post(Task task) {
    if (!task) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!started_ || stopping_) return false;
        try {
            tasks_.push_back(std::move(task));
        } catch (...) {
            return false;
        }
    }
    wake_.notify_one();
    return true;
}

void GuestWorker::wait_idle() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this] { return tasks_.empty() && active_tasks_ == 0; });
}

void GuestWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!started_ && !thread_.joinable()) return;
        stopping_ = true;
    }
    wake_.notify_all();

    // stop() is an owner-thread operation. A worker task may request shutdown,
    // but joining itself is invalid; the owner must call stop() afterward.
    if (thread_.joinable() && thread_.get_id() == std::this_thread::get_id())
        return;
    if (thread_.joinable()) thread_.join();

    std::lock_guard<std::mutex> lock(mutex_);
    started_ = false;
    worker_id_ = {};
}

bool GuestWorker::running() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return started_ && !stopping_;
}

bool GuestWorker::is_worker_thread() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return worker_id_ == std::this_thread::get_id() && worker_id_ != std::thread::id{};
}

void GuestWorker::run() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        worker_id_ = std::this_thread::get_id();
    }

    for (;;) {
        Task task;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
            if (tasks_.empty() && stopping_) break;
            task = std::move(tasks_.front());
            tasks_.pop_front();
            ++active_tasks_;
        }

        try {
            task();
        } catch (...) {
            // A task failure must not terminate the runtime's worker pthread.
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            --active_tasks_;
            if (tasks_.empty() && active_tasks_ == 0) idle_.notify_all();
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        worker_id_ = {};
        if (tasks_.empty() && active_tasks_ == 0) idle_.notify_all();
    }
}

} // namespace switchruntime
