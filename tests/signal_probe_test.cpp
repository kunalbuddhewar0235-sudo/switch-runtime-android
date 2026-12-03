#include "../app/src/main/cpp/signal_probe.hpp"
#include "../app/src/main/cpp/guest_worker.hpp"

#include <cassert>
#include <atomic>

int main() {
    switchruntime::GuestWorker worker;
    assert(worker.start());

    std::atomic<bool> host_probe_result{false};
    assert(worker.post([&] {
        host_probe_result.store(switchruntime::run_host_signal_probe(),
                                std::memory_order_release);
    }));
    worker.wait_idle();
    assert(host_probe_result.load(std::memory_order_acquire));

#if !defined(__aarch64__)
    // The guest-TP trampoline is intentionally unavailable on host CI.
    assert(!switchruntime::run_guest_tp_signal_probe());
#endif

    worker.stop();
    return 0;
}
