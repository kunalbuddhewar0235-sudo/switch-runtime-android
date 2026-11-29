#pragma once

#include "guest_tls_mapping.hpp"
#include "guest_stack.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace switchruntime {

enum class GuestThreadState : std::uint8_t {
    Created,
    Runnable,
    Running,
    Blocked,
    Exited
};

// Versioned in-memory AArch64 guest architectural context. The controlled
// cooperative entry/signal-return backend consumes the register prefix and
// trap metadata. x18 is platform-reserved by this ABI; guest_tp is a guest
// virtual address, never a host TLS pointer.
enum class GuestTrapKind : std::uint32_t {
    None,
    Yield,
    ServiceCall,
    SynchronousFault,
    InvalidTrap
};

struct GuestTrapRecord final {
    GuestTrapKind kind = GuestTrapKind::None;
    std::uint32_t signal_number = 0;
    std::int32_t signal_code = 0;
    std::uint32_t service_number = 0;
    std::uint64_t pc = 0;
    std::uint64_t fault_address = 0;
    std::int64_t result = 0;
};

inline constexpr std::uint32_t kGuestAarch64ContextAbiVersion = 2;

struct alignas(16) GuestAarch64Context {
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
    GuestTrapRecord trap{};
};

static_assert(std::is_standard_layout_v<GuestAarch64Context>);
static_assert(alignof(GuestAarch64Context) == 16);
static_assert(offsetof(GuestAarch64Context, x) == 0);
static_assert(offsetof(GuestAarch64Context, v) == 248);
static_assert(offsetof(GuestAarch64Context, fpcr) == 760);
static_assert(offsetof(GuestAarch64Context, fpsr) == 764);
static_assert(offsetof(GuestAarch64Context, sp) == 768);
static_assert(offsetof(GuestAarch64Context, pc) == 776);
static_assert(offsetof(GuestAarch64Context, pstate) == 784);
static_assert(offsetof(GuestAarch64Context, guest_tp) == 792);
static_assert(offsetof(GuestAarch64Context, stack_base) == 800);
static_assert(offsetof(GuestAarch64Context, stack_size) == 808);
static_assert(offsetof(GuestAarch64Context, state) == 816);
static_assert(offsetof(GuestAarch64Context, trap) == 824);
static_assert(sizeof(GuestAarch64Context) == 864);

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
