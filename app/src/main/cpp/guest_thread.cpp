#include "guest_thread.hpp"

#include <limits>
#include <utility>

namespace switchruntime {

GuestThread::GuestThread(GuestThread&& other) noexcept
    : context_(other.context_), tls_(std::move(other.tls_)),
      stack_(std::move(other.stack_)), initialized_(other.initialized_) {
    other.initialized_ = false;
    other.context_ = GuestAarch64Context{};
    other.context_.state = GuestThreadState::Exited;
}

GuestThread& GuestThread::operator=(GuestThread&& other) noexcept {
    if (this == &other) return *this;
    exit();
    context_ = other.context_;
    tls_ = std::move(other.tls_);
    stack_ = std::move(other.stack_);
    initialized_ = other.initialized_;
    other.initialized_ = false;
    other.context_ = GuestAarch64Context{};
    other.context_.state = GuestThreadState::Exited;
    return *this;
}

bool GuestThread::initialize(std::uint64_t entry_point,
                             GuestStack&& stack,
                             std::uint64_t guest_tls_address,
                             GuestTlsBlock&& tls_block) {
    if (initialized_ || !stack.valid() || !tls_block || entry_point == 0 ||
        (entry_point & 3U) != 0)
        return false;
    if (tls_block.size() != 0 &&
        (guest_tls_address == 0 || (guest_tls_address & 15U) != 0))
        return false;

    const auto stack_top = stack.top();
    if ((stack_top & 15U) != 0 || stack.base() >= stack_top)
        return false;

    GuestAarch64Context next{};
    next.pc = entry_point;
    next.sp = stack_top;
    next.stack_base = stack.base();
    next.stack_size = stack.size();
    next.guest_tp = guest_tls_address;
    next.state = GuestThreadState::Created;

    context_ = next;
    stack_ = std::move(stack);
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
    stack_ = GuestStack{};
}

} // namespace switchruntime
