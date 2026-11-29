#include "guest_thread.hpp"

#include <limits>
#include <utility>

namespace switchruntime {

bool GuestThread::initialize(std::uint64_t entry_point,
                             std::uint64_t stack_base,
                             std::uint64_t stack_size,
                             std::uint64_t guest_tls_address,
                             GuestTlsBlock&& tls_block) {
    if (initialized_ || !tls_block || entry_point == 0 ||
        (entry_point & 3U) != 0 || stack_size == 0 ||
        stack_base > std::numeric_limits<std::uint64_t>::max() - stack_size)
        return false;

    const auto stack_top = stack_base + stack_size;
    if ((stack_top & 15U) != 0 || stack_base >= stack_top ||
        (guest_tls_address != 0 && (guest_tls_address & 15U) != 0))
        return false;

    GuestAarch64Context next{};
    next.pc = entry_point;
    next.sp = stack_top;
    next.stack_base = stack_base;
    next.stack_size = stack_size;
    next.guest_tp = guest_tls_address;
    next.state = GuestThreadState::Created;

    context_ = next;
    tls_ = std::move(tls_block);
    initialized_ = true;
    return true;
}

bool GuestThread::make_runnable() noexcept {
    if (!initialized_ || context_.state != GuestThreadState::Created) return false;
    context_.state = GuestThreadState::Runnable;
    return true;
}

bool GuestThread::mark_running() noexcept {
    if (!initialized_ || context_.state != GuestThreadState::Runnable) return false;
    context_.state = GuestThreadState::Running;
    return true;
}

bool GuestThread::mark_blocked() noexcept {
    if (!initialized_ || context_.state != GuestThreadState::Running) return false;
    context_.state = GuestThreadState::Blocked;
    return true;
}

bool GuestThread::resume() noexcept {
    if (!initialized_ || context_.state != GuestThreadState::Blocked) return false;
    context_.state = GuestThreadState::Runnable;
    return true;
}

void GuestThread::exit() noexcept {
    if (!initialized_) return;
    context_.state = GuestThreadState::Exited;
    tls_ = GuestTlsBlock{};
}

} // namespace switchruntime
