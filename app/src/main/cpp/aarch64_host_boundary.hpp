#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace switchruntime {

// Exact AAPCS64 host callee-saved snapshot consumed by aarch64_boundary.S.
// This is a host diagnostic/test frame, NOT a guest register context.
struct alignas(16) Aarch64HostCalleeSaved final {
    std::uint64_t x19_x29[11]{};
    std::uint64_t x30 = 0;
    std::uint64_t sp = 0;
    std::uint64_t d8_d15[8]{};
};

static_assert(std::is_standard_layout_v<Aarch64HostCalleeSaved>);
static_assert(alignof(Aarch64HostCalleeSaved) == 16);
static_assert(offsetof(Aarch64HostCalleeSaved, x19_x29) == 0);
static_assert(offsetof(Aarch64HostCalleeSaved, x30) == 88);
static_assert(offsetof(Aarch64HostCalleeSaved, sp) == 96);
static_assert(offsetof(Aarch64HostCalleeSaved, d8_d15) == 104);
static_assert(sizeof(Aarch64HostCalleeSaved) == 176);

#if defined(__aarch64__)
using Aarch64BoundaryCallback = std::uint64_t (*)(void*) noexcept;

// Saves the host AAPCS64 callee-saved state, calls a leaf test callback on the
// same host stack, then restores the original state. It never changes SP,
// TPIDR_EL0, guest registers, signal masks, or execution privilege.
extern "C" std::uint64_t switchruntime_aarch64_host_boundary_probe(
    Aarch64HostCalleeSaved* snapshot,
    Aarch64BoundaryCallback callback,
    void* argument) noexcept;
#endif

} // namespace switchruntime
