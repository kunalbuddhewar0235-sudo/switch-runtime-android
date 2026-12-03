#include "../app/src/main/cpp/guest_worker.hpp"

#include <atomic>
#include <cassert>
#include <thread>

int main() {
    switchruntime::GuestWorker worker;
    assert(!worker.post([] {}));
    assert(worker.start());
    assert(worker.running());
    assert(!worker.start());
#if defined(__aarch64__)
    assert(worker.host_thread_pointer() != 0);
#else
    assert(worker.host_thread_pointer() == 0);
#endif

    const auto captured_host_tp = worker.host_thread_pointer();
    std::atomic<int> completed{0};
    std::thread::id task_thread{};
    assert(worker.post([&] {
        task_thread = std::this_thread::get_id();
        assert(worker.is_worker_thread());
        assert(worker.host_thread_pointer() == captured_host_tp);
        completed.fetch_add(1, std::memory_order_relaxed);
    }));
    assert(worker.post([] { throw 7; })); // a failed task must not kill the worker
    assert(worker.post([&] {
        assert(worker.is_worker_thread());
        assert(worker.host_thread_pointer() == captured_host_tp);
        completed.fetch_add(1, std::memory_order_relaxed);
    }));
    worker.wait_idle();
    assert(completed.load(std::memory_order_relaxed) == 2);
    assert(task_thread != std::this_thread::get_id());

    worker.stop();
    assert(!worker.running());
    assert(worker.host_thread_pointer() == 0);
    assert(!worker.post([] {}));
    return 0;
}
