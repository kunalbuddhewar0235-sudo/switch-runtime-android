#include "signal_probe.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <csignal>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>

namespace switchruntime {
namespace {

constexpr std::size_t kAlternateStackSize = 64U * 1024U;
std::atomic_flag g_probe_active = ATOMIC_FLAG_INIT;
volatile sig_atomic_t g_signal_seen = 0;
volatile sig_atomic_t g_alt_stack_seen = 0;
volatile sig_atomic_t g_host_tp_seen = 0;
std::atomic<std::uintptr_t> g_alt_stack_low{0};
std::atomic<std::uintptr_t> g_alt_stack_high{0};
std::atomic<std::uint64_t> g_expected_host_tp{0};
static_assert(std::atomic<std::uintptr_t>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

std::uint64_t read_thread_pointer() noexcept {
#if defined(__aarch64__)
    std::uint64_t value = 0;
    asm volatile("mrs %0, tpidr_el0" : "=r"(value));
    return value;
#else
    return 0;
#endif
}

extern "C" __attribute__((noinline))
void host_signal_probe_handler(int, siginfo_t*, void*) noexcept {
    volatile unsigned char stack_marker = 0;
    const auto stack_address =
        reinterpret_cast<std::uintptr_t>(&stack_marker);
    g_alt_stack_seen =
        (stack_address >= g_alt_stack_low.load(std::memory_order_relaxed) &&
         stack_address < g_alt_stack_high.load(std::memory_order_relaxed))
            ? 1 : 0;
    g_host_tp_seen = read_thread_pointer() == g_expected_host_tp.load(std::memory_order_relaxed) ? 1 : 0;
    g_signal_seen = 1;
}

} // namespace

bool run_host_signal_probe() noexcept {
    if (g_probe_active.test_and_set(std::memory_order_acquire)) return false;
    // The probe is deliberately host-only and must be serialized. It does not
    // install a handler while any guest TPIDR_EL0 or guest code is active.
    void* stack_memory = ::mmap(nullptr, kAlternateStackSize,
                                PROT_READ | PROT_WRITE,
                                MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (stack_memory == MAP_FAILED) {
        g_probe_active.clear(std::memory_order_release);
        return false;
    }

    stack_t old_stack{};
    stack_t test_stack{};
    test_stack.ss_sp = stack_memory;
    test_stack.ss_size = kAlternateStackSize;
    test_stack.ss_flags = 0;

    struct sigaction old_action{};
    struct sigaction test_action{};
    sigset_t old_mask{};
    sigset_t test_mask{};
    bool stack_installed = false;
    bool action_installed = false;
    bool mask_saved = false;
    bool success = false;
    constexpr int kProbeSignal = SIGUSR2;

    if (::sigaltstack(nullptr, &old_stack) != 0) goto cleanup;
    if (::sigaltstack(&test_stack, nullptr) != 0) goto cleanup;
    stack_installed = true;

    g_alt_stack_low.store(reinterpret_cast<std::uintptr_t>(stack_memory), std::memory_order_relaxed);
    g_alt_stack_high.store(reinterpret_cast<std::uintptr_t>(stack_memory) + kAlternateStackSize, std::memory_order_relaxed);
    g_expected_host_tp.store(read_thread_pointer(), std::memory_order_relaxed);
    g_signal_seen = 0;
    g_alt_stack_seen = 0;
    g_host_tp_seen = 0;

    test_action = {};
    test_action.sa_sigaction = host_signal_probe_handler;
    test_action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
    ::sigemptyset(&test_action.sa_mask);
    if (::sigaction(kProbeSignal, &test_action, &old_action) != 0) goto cleanup;
    action_installed = true;

    // Worker threads inherit the creator's signal mask. Temporarily unblock
    // only this self-directed diagnostic signal so delivery is synchronous.
    if (::pthread_sigmask(SIG_SETMASK, nullptr, &old_mask) != 0) goto cleanup;
    mask_saved = true;
    ::sigemptyset(&test_mask);
    ::sigaddset(&test_mask, kProbeSignal);
    if (::pthread_sigmask(SIG_UNBLOCK, &test_mask, nullptr) != 0) goto cleanup;

    if (::pthread_kill(::pthread_self(), kProbeSignal) != 0) goto cleanup;
    success = g_signal_seen == 1 && g_alt_stack_seen == 1 &&
              g_host_tp_seen == 1;

cleanup:
    if (action_installed && ::sigaction(kProbeSignal, &old_action, nullptr) != 0)
        success = false;
    if (mask_saved && ::pthread_sigmask(SIG_SETMASK, &old_mask, nullptr) != 0)
        success = false;
    if (stack_installed && ::sigaltstack(&old_stack, nullptr) != 0)
        success = false;
    if (::munmap(stack_memory, kAlternateStackSize) != 0)
        success = false;
    g_alt_stack_low.store(0, std::memory_order_relaxed);
    g_alt_stack_high.store(0, std::memory_order_relaxed);
    g_expected_host_tp.store(0, std::memory_order_relaxed);
    g_probe_active.clear(std::memory_order_release);
    return success;
}

} // namespace switchruntime
