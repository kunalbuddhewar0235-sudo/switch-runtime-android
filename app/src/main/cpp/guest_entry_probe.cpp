#include "guest_entry_probe.hpp"

#include "guest_memory.hpp"
#include "guest_stack.hpp"
#include "guest_thread.hpp"
#include "guest_tls.hpp"
#include "guest_tls_mapping.hpp"

#include <array>
#include <cstdint>
#include <csignal>
#include <pthread.h>
#include <utility>
#include <vector>

namespace switchruntime {
namespace {

#if defined(__aarch64__)
std::uint64_t read_thread_pointer() noexcept {
    std::uint64_t value = 0;
    asm volatile("mrs %0, tpidr_el0" : "=r"(value));
    return value;
}

extern "C" std::uint64_t switchruntime_aarch64_guest_entry_probe(
    GuestAarch64Context* context) noexcept;
#endif

} // namespace

bool run_guest_entry_roundtrip_probe() noexcept {
#if !defined(__aarch64__)
    return false;
#else
    // Keep this diagnostic isolated: block asynchronous signals on the worker
    // during the short guest-TP window. Synchronous faults are not recoverable
    // here, which is why the stub is fixed, tiny, and fully mapped beforehand.
    try {
        MemoryLedger ledger(1U << 20U, 1U << 20U);
        GuestMemory memory(ledger);
        constexpr std::uint64_t code_address = 0x40000000ULL;
        constexpr std::uint64_t stack_address = 0x70000000ULL;
        constexpr std::uint64_t tls_address = 0x71000000ULL;
        constexpr std::size_t page_size = 4096;

        if (!memory.map(code_address, page_size,
                        GuestPermission::Read | GuestPermission::Write))
            return false;
        // BTI c; MRS X1,TPIDR_EL0; MOV W0,#42; RET. No memory access, SVC,
        // or branch outside this fixed test stub.
        constexpr std::array<std::uint32_t, 4> code{
            0xD503245FU, 0xD53BD041U, 0x52800540U, 0xD65F03C0U
        };
        if (!memory.write(code_address, code.data(), sizeof(code)) ||
            !memory.protect(code_address,
                            GuestPermission::Read | GuestPermission::Execute))
            return false;
        __builtin___clear_cache(
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(code_address)),
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(code_address)) +
                sizeof(code));

        const std::vector<std::uint8_t> empty_tls;
        GuestTlsAllocator tls_allocator(ledger, empty_tls, 16, 0);
        GuestTlsBlock tls_block;
        if (!tls_allocator.allocate(tls_block)) return false;
        GuestTlsMapping tls_mapping;
        if (!GuestTlsMapping::map(memory, tls_address, tls_block, tls_mapping))
            return false;

        GuestStack stack;
        if (!GuestStack::map(memory, stack_address, page_size, stack))
            return false;
        GuestThread thread;
        if (!thread.initialize(code_address, std::move(stack),
                               std::move(tls_mapping)) ||
            !thread.make_runnable())
            return false;

        sigset_t all_signals{};
        sigset_t previous_mask{};
        if (::sigfillset(&all_signals) != 0 ||
            ::sigdelset(&all_signals, SIGSEGV) != 0 ||
            ::sigdelset(&all_signals, SIGBUS) != 0 ||
            ::sigdelset(&all_signals, SIGILL) != 0 ||
            ::sigdelset(&all_signals, SIGFPE) != 0 ||
            ::sigdelset(&all_signals, SIGTRAP) != 0 ||
            ::pthread_sigmask(SIG_SETMASK, &all_signals, &previous_mask) != 0)
            return false;

        auto& guest_context = thread.context_for_runtime();
        guest_context.x[0] = guest_context.guest_tp;
        const std::uint64_t host_tp_before = read_thread_pointer();
        const std::uint64_t result =
            switchruntime_aarch64_guest_entry_probe(&guest_context);
        const std::uint64_t host_tp_after = read_thread_pointer();

        const int restore_result =
            ::pthread_sigmask(SIG_SETMASK, &previous_mask, nullptr);
        return restore_result == 0 && host_tp_before != 0 &&
               host_tp_before == host_tp_after && result == 42 &&
               thread.context().x[0] == 42 &&
               thread.context().x[1] == thread.context().guest_tp;
    } catch (...) {
        return false;
    }
#endif
}

} // namespace switchruntime
