#pragma once

#include <csignal>
#include <cstddef>

namespace switchruntime {

// Installs an alternate signal stack and AArch64 guest-exit handlers on the
// current dedicated worker thread. Only one guest signal guard may be active
// process-wide. The guard must outlive every guest entry on that worker.
class GuestSignalGuard final {
public:
    GuestSignalGuard() = default;
    ~GuestSignalGuard();
    GuestSignalGuard(const GuestSignalGuard&) = delete;
    GuestSignalGuard& operator=(const GuestSignalGuard&) = delete;

    bool install() noexcept;
    void restore() noexcept;
    bool active() const noexcept { return active_; }

private:
#if defined(__aarch64__)
    static constexpr std::size_t kSignalCount = 5;
    struct sigaction old_actions_[kSignalCount]{};
    int signals_[kSignalCount]{};
    stack_t old_stack_{};
    void* alternate_stack_ = nullptr;
    bool stack_installed_ = false;
    std::size_t actions_installed_ = 0;
#endif
    bool active_ = false;\n    bool claimed_ = false;
};

} // namespace switchruntime
