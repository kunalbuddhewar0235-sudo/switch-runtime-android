#pragma once

#include "guest_memory.hpp"

#include <cstddef>
#include <cstdint>

namespace switchruntime {

// Owns a guest virtual stack mapping. The page immediately below and above
// this range remains unmapped when the caller reserves those guard gaps.
class GuestStack final {
public:
    GuestStack() = default;
    ~GuestStack();
    GuestStack(const GuestStack&) = delete;
    GuestStack& operator=(const GuestStack&) = delete;
    GuestStack(GuestStack&& other) noexcept;
    GuestStack& operator=(GuestStack&& other) noexcept;

    static bool map(GuestMemory& memory, std::uint64_t base,
                    std::size_t size, GuestStack& output);

    bool valid() const noexcept { return memory_ != nullptr; }
    std::uint64_t base() const noexcept { return base_; }
    std::size_t size() const noexcept { return size_; }
    const GuestMemory* memory_owner() const noexcept { return memory_; }
    std::uint64_t top() const noexcept { return base_ + size_; }
    void reset() noexcept;

private:
    GuestMemory* memory_ = nullptr;
    std::uint64_t base_ = 0;
    std::size_t size_ = 0;
};

} // namespace switchruntime
