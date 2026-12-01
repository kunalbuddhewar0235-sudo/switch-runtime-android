#pragma once

#include "guest_thread.hpp"

#include <cstdint>
#include <type_traits>

namespace switchruntime {

// ABI payload expected from a future AArch64 exception/exit trampoline.
// It is deliberately data-only: no privileged exception vector or host
// register restoration is installed by this header.
struct alignas(16) GuestTrapFrame final {
    GuestAarch64Context guest{};
    std::uint64_t esr = 0;
    std::uint64_t far = 0;
    std::uint64_t host_return_pc = 0;
};

enum class GuestTrapKind : std::uint8_t {
    SupervisorCall,
    Breakpoint,
    InstructionAbort,
    DataAbort,
    Unsupported
};

enum class GuestTrapDisposition : std::uint8_t {
    HorizonServicePending,
    DebuggerPending,
    GuestMemoryFault,
    FatalUnsupportedTrap
};

struct GuestTrapResult final {
    GuestTrapKind kind = GuestTrapKind::Unsupported;
    GuestTrapDisposition disposition = GuestTrapDisposition::FatalUnsupportedTrap;
    std::uint8_t exception_class = 0;
};

constexpr GuestTrapResult classify_guest_trap(std::uint64_t esr) noexcept {
    const auto ec = static_cast<std::uint8_t>((esr >> 26U) & 0x3fU);
    switch (ec) {
        case 0x15: return {GuestTrapKind::SupervisorCall,
                           GuestTrapDisposition::HorizonServicePending, ec};
        case 0x3c: return {GuestTrapKind::Breakpoint,
                           GuestTrapDisposition::DebuggerPending, ec};
        case 0x20:
        case 0x21: return {GuestTrapKind::InstructionAbort,
                           GuestTrapDisposition::GuestMemoryFault, ec};
        case 0x24:
        case 0x25: return {GuestTrapKind::DataAbort,
                           GuestTrapDisposition::GuestMemoryFault, ec};
        default: return {GuestTrapKind::Unsupported,
                         GuestTrapDisposition::FatalUnsupportedTrap, ec};
    }
}

static_assert(std::is_standard_layout_v<GuestTrapFrame>);
static_assert(std::is_trivially_copyable_v<GuestTrapFrame>);
static_assert(alignof(GuestTrapFrame) == 16);

} // namespace switchruntime
