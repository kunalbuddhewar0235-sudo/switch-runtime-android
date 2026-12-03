#include "guest_worker.hpp"

#include <utility>

namespace switchruntime {
namespace {

std::uint64_t read_host_thread_pointer() noexcept {
#if defined(__aarch64__)
    std::uint64_t value = 0;
    // Read-only observation while this thread is still executing host code.
    // Never write TPIDR_EL0 here or while running Android/Bionic services.
    asm volatile("mrs %0, tpidr_el0" : "=r"(value));
    return value;
#else
    return 0;
#endif
}

} // namespace

GuestWorker::~GuestWorker() {
    stop();
}

bool GuestWorker::start() {
    std::unique_lock<std::mutex> lock(mutex_);
    if (started_ || thread_.joinable()) return false;
    stopping_ = false;
    worker_ready_ = false;
    host_thread_pointer_ = 0;
    try {
        thread_ = std::thread(&GuestWorker::run, this);
    } catch (...) {
        return false;
    }
    started_ = true;
    // Do not report a ready worker until its host TLS pointer has been
    // captured on the worker itself.
    ready_.wait(lock, [this] { return worker_ready_; });
    return true;
}

bool GuestWorker::post(Task task) {
    if (!task) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!started_ || stopping_ || !worker_ready_) return false;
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
    worker_ready_ = false;
    worker_id_ = {};
    host_thread_pointer_ = 0;
}

bool GuestWorker::running() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return started_ && !stopping_;
}

bool GuestWorker::is_worker_thread() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return worker_id_ == std::this_thread::get_id() && worker_id_ != std::thread::id{};
}

std::uint64_t GuestWorker::host_thread_pointer() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return host_thread_pointer_;
}

void GuestWorker::run() noexcept {
    const std::uint64_t host_tp = read_host_thread_pointer();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        worker_id_ = std::this_thread::get_id();
        host_thread_pointer_ = host_tp;
        worker_ready_ = true;
    }
    ready_.notify_all();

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
