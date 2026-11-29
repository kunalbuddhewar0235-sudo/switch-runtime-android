#pragma once

#include "memory_ledger.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace switchruntime {

// Owns one guest thread's TLS storage. Its bytes are aligned for the guest
// ABI, independently initialized from the module template, and released from
// the guest memory budget when the block is destroyed.
class GuestTlsBlock final {
public:
    GuestTlsBlock() = default;
    ~GuestTlsBlock();
    GuestTlsBlock(const GuestTlsBlock&) = delete;
    GuestTlsBlock& operator=(const GuestTlsBlock&) = delete;
    GuestTlsBlock(GuestTlsBlock&& other) noexcept;
    GuestTlsBlock& operator=(GuestTlsBlock&& other) noexcept;

    std::uint8_t* data() noexcept;
    const std::uint8_t* data() const noexcept;
    std::size_t size() const noexcept { return logical_size_; }
    std::size_t alignment() const noexcept { return alignment_; }
    std::uint64_t virtual_address() const noexcept { return virtual_address_; }
    explicit operator bool() const noexcept { return ledger_ != nullptr; }

private:
    friend class GuestTlsAllocator;
    void reset() noexcept;

    MemoryLedger* ledger_ = nullptr;
    std::vector<std::uint8_t> storage_;
    std::size_t data_offset_ = 0;
    std::size_t logical_size_ = 0;
    std::size_t charged_size_ = 0;
    std::size_t alignment_ = 1;
    std::uint64_t virtual_address_ = 0;
};

// Immutable TLS template; allocate() creates independent per-thread copies.
// No host thread pointer (including Android TPIDR_EL0) is read or modified.
class GuestTlsAllocator final {
public:
    GuestTlsAllocator(MemoryLedger& ledger,
                      const std::vector<std::uint8_t>& initialization_template,
                      std::size_t alignment,
                      std::uint64_t virtual_address = 0);

    bool valid() const noexcept { return valid_; }
    std::size_t template_size() const noexcept { return template_.size(); }
    std::size_t alignment() const noexcept { return alignment_; }
    std::uint64_t virtual_address() const noexcept { return virtual_address_; }

    bool allocate(GuestTlsBlock& output) const;

private:
    MemoryLedger& ledger_;
    std::vector<std::uint8_t> template_;
    std::size_t alignment_ = 1;
    std::uint64_t virtual_address_ = 0;
    bool valid_ = false;
};

} // namespace switchruntime
