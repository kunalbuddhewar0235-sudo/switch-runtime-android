#pragma once

#include "guest_tls_mapping.hpp"
#include "guest_stack.hpp"

#include <array>
#include <cstdint>

namespace switchruntime {

enum class GuestThreadState : std::uint8_t {
    Created,
    Runnable,
    Running,
    Blocked,
    Exited
};

// Architecture-neutral ownership shell for an AArch64 guest thread.
// guest_tp is a guest virtual address only; it is never a host TLS pointer.
struct GuestAarch64Context {
    std::array<std::uint64_t, 31> x{};
    std::array<std::array<std::uint64_t, 2>, 32> v{};
    std::uint32_t fpcr = 0;
    std::uint32_t fpsr = 0;
    std::uint64_t sp = 0;
    std::uint64_t pc = 0;
    std::uint64_t pstate = 0;
    std::uint64_t guest_tp = 0;
    std::uint64_t stack_base = 0;
    std::uint64_t stack_size = 0;
    GuestThreadState state = GuestThreadState::Created;
};

class GuestThread final {
public:
    GuestThread() = default;
    GuestThread(const GuestThread&) = delete;
    GuestThread& operator=(const GuestThread&) = delete;
    GuestThread(GuestThread&& other) noexcept;
    GuestThread& operator=(GuestThread&& other) noexcept;

    // Both stack and TLS must already be mapped in GuestMemory.
    bool initialize(std::uint64_t entry_point,
                    GuestStack&& stack,
                    GuestTlsMapping&& tls_mapping);

    bool make_runnable() noexcept;
    bool mark_running() noexcept;
    bool mark_blocked() noexcept;
    bool resume() noexcept;
    void exit() noexcept;

    const GuestAarch64Context& context() const noexcept { return context_; }
    GuestAarch64Context& context_for_runtime() noexcept { return context_; }
    const GuestTlsMapping& tls_mapping() const noexcept { return tls_mapping_; }
    bool initialized() const noexcept { return initialized_; }

private:
    GuestAarch64Context context_{};
    GuestTlsMapping tls_mapping_{};
    GuestStack stack_{};
    bool initialized_ = false;
};

} // namespace switchruntime
