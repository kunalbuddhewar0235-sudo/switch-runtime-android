#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace switchruntime {

// Versioned, data-only description of the AArch64 AAPCS64 callee-saved
// register snapshot. This is not an assembly context switch implementation.
struct alignas(16) Aarch64HostCalleeSaved final {
    std::uint64_t x19 = 0;
    std::uint64_t x20 = 0;
    std::uint64_t x21 = 0;
    std::uint64_t x22 = 0;
    std::uint64_t x23 = 0;
    std::uint64_t x24 = 0;
    std::uint64_t x25 = 0;
    std::uint64_t x26 = 0;
    std::uint64_t x27 = 0;
    std::uint64_t x28 = 0;
    std::uint64_t x29 = 0;
    std::uint64_t x30 = 0;
    std::uint64_t sp = 0;
    std::array<std::uint64_t, 8> d8_d15{};
};

inline constexpr std::uint32_t kAarch64HostBoundaryAbiVersion = 1;

static_assert(std::is_standard_layout_v<Aarch64HostCalleeSaved>);
static_assert(std::is_trivially_copyable_v<Aarch64HostCalleeSaved>);
static_assert(alignof(Aarch64HostCalleeSaved) == 16);
static_assert(sizeof(Aarch64HostCalleeSaved) == 176);
static_assert(offsetof(Aarch64HostCalleeSaved, x30) == 88);
static_assert(offsetof(Aarch64HostCalleeSaved, sp) == 96);
static_assert(offsetof(Aarch64HostCalleeSaved, d8_d15) == 104);

} // namespace switchruntime
