#include "../app/src/main/cpp/signal_probe.hpp"
#include "../app/src/main/cpp/guest_worker.hpp"

#include <cassert>
#include <atomic>

int main() {
    switchruntime::GuestWorker worker;
    assert(worker.start());

    std::atomic<bool> probe_result{false};
    assert(worker.post([&] {
        probe_result.store(switchruntime::run_host_signal_probe(),
                           std::memory_order_release);
    }));
    worker.wait_idle();
    assert(probe_result.load(std::memory_order_acquire));
    worker.stop();
    return 0;
}
