#include "guest_signal.hpp"

#include "guest_thread.hpp"

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>

namespace switchruntime {

#if defined(__aarch64__)
extern "C" {
alignas(8) std::atomic<std::uint64_t> switchruntime_guest_active_frame{0};
void switchruntime_aarch64_guest_signal_handler(int, siginfo_t*, void*) noexcept;
void switchruntime_aarch64_guest_signal_return() noexcept;
}
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
#endif

namespace {

#if defined(__aarch64__)
constexpr std::size_t kAlternateStackSize = 64U * 1024U;
constexpr std::size_t kHostFrameContextOffset = 192;
constexpr std::uint16_t kGuestYieldImmediate = 0x7fff;
constexpr std::uint16_t kGuestServiceImmediateBit = 0x8000;
std::atomic_flag g_guest_signal_guard_active = ATOMIC_FLAG_INIT;
struct sigaction g_previous_process_actions[5]{};
bool g_previous_process_actions_initialized = false;

struct Aarch64ContextHeader {
    std::uint32_t magic;
    std::uint32_t size;
};

struct Aarch64EsrContext {
    Aarch64ContextHeader head;
    std::uint64_t esr;
};

constexpr std::uint32_t kEsrContextMagic = 0x45535201;
constexpr std::uint32_t kExceptionClassBrk64 = 0x3c;
constexpr std::uint32_t kBrkEncodingMask = 0xffe0001fU;
constexpr std::uint32_t kBrkEncoding = 0xd4200000U;

// Prefer decoding the actual instruction at the reported synchronous PC.
// Some Android kernels expose an ESR record whose contents are not useful for
// classifying the delivered SIGTRAP; the prior ESR-first implementation
// rejected the trap immediately when that record's EC was not BRK64, even
// when the faulting instruction was a valid BRK. If PC points past the BRK,
// use the optional ESR record as the fallback.
bool find_brk_immediate(const mcontext_t& mc, std::uint16_t& immediate) noexcept {
    if (mc.pc != 0 && (mc.pc & 3U) == 0) {
        const auto* instruction =
            reinterpret_cast<const volatile std::uint32_t*>(
                static_cast<std::uintptr_t>(mc.pc));
        const std::uint32_t word = *instruction;
        if (word != 0 && (word & kBrkEncodingMask) == kBrkEncoding) {
            immediate = static_cast<std::uint16_t>((word >> 5U) & 0xffffU);
            return true;
        }
    }

    const auto* cursor = reinterpret_cast<const std::uint8_t*>(mc.__reserved);
    const auto* end = cursor + sizeof(mc.__reserved);
    while (cursor + sizeof(Aarch64ContextHeader) <= end) {
        const auto* header = reinterpret_cast<const Aarch64ContextHeader*>(cursor);
        if (header->magic == 0 && header->size == 0) break;
        const auto remaining = static_cast<std::size_t>(end - cursor);
        if (header->size < sizeof(Aarch64ContextHeader) ||
            (header->size & 15U) != 0 ||
            header->size > remaining)
            break;
        if (header->magic == kEsrContextMagic &&
            header->size >= sizeof(Aarch64EsrContext)) {
            const auto* esr_context =
                reinterpret_cast<const Aarch64EsrContext*>(cursor);
            const std::uint64_t esr = esr_context->esr;
            const auto exception_class =
                static_cast<std::uint32_t>((esr >> 26U) & 0x3fU);
            if (exception_class == kExceptionClassBrk64) {
                immediate = static_cast<std::uint16_t>(esr & 0xffffU);
                return true;
            }
            return false;
        }
        cursor += header->size;
    }
    return false;
}
#endif

} // namespace

GuestSignalGuard::~GuestSignalGuard() {
    restore();
}

bool GuestSignalGuard::install() noexcept {
#if !defined(__aarch64__)
    return false;
#else
    if (active_ || g_guest_signal_guard_active.test_and_set(std::memory_order_acquire))
        return false;
    claimed_ = true;

    alternate_stack_ = ::mmap(nullptr, kAlternateStackSize,
                              PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (alternate_stack_ == MAP_FAILED) {
        alternate_stack_ = nullptr;
        g_guest_signal_guard_active.clear(std::memory_order_release);
        claimed_ = false;
        return false;
    }

    if (::sigaltstack(nullptr, &old_stack_) != 0) {
        ::munmap(alternate_stack_, kAlternateStackSize);
        alternate_stack_ = nullptr;
        g_guest_signal_guard_active.clear(std::memory_order_release);
        claimed_ = false;
        return false;
    }

    stack_t new_stack{};
    new_stack.ss_sp = alternate_stack_;
    new_stack.ss_size = kAlternateStackSize;
    new_stack.ss_flags = 0;
    if (::sigaltstack(&new_stack, nullptr) != 0) {
        ::munmap(alternate_stack_, kAlternateStackSize);
        alternate_stack_ = nullptr;
        g_guest_signal_guard_active.clear(std::memory_order_release);
        claimed_ = false;
        return false;
    }
    stack_installed_ = true;

    signals_[0] = SIGTRAP;
    signals_[1] = SIGSEGV;
    signals_[2] = SIGBUS;
    signals_[3] = SIGILL;
    signals_[4] = SIGFPE;

    struct sigaction action{};
    action.sa_sigaction = switchruntime_aarch64_guest_signal_handler;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    if (::sigfillset(&action.sa_mask) != 0) {
        restore();
        return false;
    }

    for (std::size_t i = 0; i < kSignalCount; ++i) {
        if (::sigaction(signals_[i], nullptr, &old_actions_[i]) != 0) {
            restore();
            return false;
        }
    }
    if (!g_previous_process_actions_initialized) {
        for (std::size_t i = 0; i < kSignalCount; ++i)
            g_previous_process_actions[i] = old_actions_[i];
        g_previous_process_actions_initialized = true;
    } else {
        for (std::size_t i = 0; i < kSignalCount; ++i) {
            if (old_actions_[i].sa_handler != g_previous_process_actions[i].sa_handler ||
                old_actions_[i].sa_flags != g_previous_process_actions[i].sa_flags) {
                restore();
                return false;
            }
        }
    }
    for (std::size_t i = 0; i < kSignalCount; ++i) {
        if (::sigaction(signals_[i], &action, nullptr) != 0) {
            restore();
            return false;
        }
        ++actions_installed_;
    }

    active_ = true;
    return true;
#endif
}

void GuestSignalGuard::restore() noexcept {
#if defined(__aarch64__)
    for (std::size_t i = actions_installed_; i > 0; --i) {
        if (::sigaction(signals_[i - 1], &old_actions_[i - 1], nullptr) != 0) {
        }
    }
    actions_installed_ = 0;
    switchruntime_guest_active_frame.store(0, std::memory_order_release);
    if (stack_installed_ && ::sigaltstack(&old_stack_, nullptr) == 0)
        stack_installed_ = false;
    if (alternate_stack_ != nullptr && !stack_installed_) {
        ::munmap(alternate_stack_, kAlternateStackSize);
        alternate_stack_ = nullptr;
    }
    if (claimed_) {
        g_guest_signal_guard_active.clear(std::memory_order_release);
        claimed_ = false;
    }
#endif
    active_ = false;
}

#if defined(__aarch64__)
extern "C" __attribute__((noinline))
void switchruntime_guest_signal_passthrough(int signal_number,
                                            siginfo_t* info,
                                            void* raw_context) noexcept {
    constexpr int signals[5] = {SIGTRAP, SIGSEGV, SIGBUS, SIGILL, SIGFPE};
    for (std::size_t i = 0; i < 5; ++i) {
        if (signals[i] != signal_number) continue;
        const struct sigaction& previous = g_previous_process_actions[i];
        if (previous.sa_handler == SIG_IGN) return;
        if (previous.sa_handler == SIG_DFL || previous.sa_handler == nullptr)
            ::_exit(128 + signal_number);
        if ((previous.sa_flags & SA_SIGINFO) != 0) {
            previous.sa_sigaction(signal_number, info, raw_context);
        } else {
            previous.sa_handler(signal_number);
        }
        return;
    }
    ::_exit(128 + signal_number);
}

extern "C" __attribute__((noinline))
void switchruntime_guest_signal_dispatch(int signal_number,
                                         siginfo_t* info,
                                         void* raw_context,
                                         std::uint64_t guest_tp,
                                         std::uint64_t host_frame) noexcept {
    if (raw_context == nullptr || host_frame == 0) return;

    auto* context_slot = reinterpret_cast<GuestAarch64Context**>(
        static_cast<std::uintptr_t>(host_frame + kHostFrameContextOffset));
    GuestAarch64Context* guest = *context_slot;
    if (guest == nullptr) return;

    auto* signal_context = static_cast<ucontext_t*>(raw_context);
    auto& machine = signal_context->uc_mcontext;
    const std::uint64_t fault_pc = machine.pc;

    guest->pstate = machine.pstate;
    guest->guest_tp = guest_tp;
    guest->trap = {};
    guest->trap.signal_number = static_cast<std::uint32_t>(signal_number);
    guest->trap.signal_code = info == nullptr ? 0 : info->si_code;
    guest->trap.pc = fault_pc;
    guest->trap.fault_address = info == nullptr ? 0 :
        static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(info->si_addr));

    if (signal_number == SIGTRAP) {
        std::uint16_t immediate = 0;
        if (info == nullptr || info->si_code != 1 ||
            !find_brk_immediate(machine, immediate)) {
            guest->trap.kind = GuestTrapKind::InvalidTrap;
        } else if (immediate == kGuestYieldImmediate) {
            guest->trap.kind = GuestTrapKind::Yield;
            guest->pc = fault_pc + 4U;
        } else if ((immediate & kGuestServiceImmediateBit) != 0) {
            guest->trap.kind = GuestTrapKind::ServiceCall;
            guest->trap.service_number =
                static_cast<std::uint32_t>(immediate & ~kGuestServiceImmediateBit);
            guest->pc = fault_pc + 4U;
        } else {
            guest->trap.kind = GuestTrapKind::InvalidTrap;
        }
    } else {
        guest->trap.kind = GuestTrapKind::SynchronousFault;
        guest->pc = fault_pc;
    }

    machine.regs[18] = host_frame;
    machine.pc = reinterpret_cast<std::uintptr_t>(
        &switchruntime_aarch64_guest_signal_return);
}
#endif

} // namespace switchruntime
