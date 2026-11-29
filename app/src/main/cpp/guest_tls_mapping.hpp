#pragma once

#include "guest_memory.hpp"
#include "guest_tls.hpp"

#include <cstddef>
#include <cstdint>

namespace switchruntime {

// Guest-address mapping for one initialized TLS image. GuestMemory owns the
// authoritative bytes; the temporary host TLS block is released by the caller
// after map() succeeds. The mapping is writable and never executable.
class GuestTlsMapping final {
public:
    GuestTlsMapping() = default;
    ~GuestTlsMapping();
    GuestTlsMapping(const GuestTlsMapping&) = delete;
    GuestTlsMapping& operator=(const GuestTlsMapping&) = delete;
    GuestTlsMapping(GuestTlsMapping&& other) noexcept;
    GuestTlsMapping& operator=(GuestTlsMapping&& other) noexcept;

    static bool map(GuestMemory& memory, std::uint64_t guest_address,
                    const GuestTlsBlock& source, GuestTlsMapping& output);

    bool valid() const noexcept { return memory_ != nullptr; }
    std::uint64_t address() const noexcept { return address_; }
    std::size_t size() const noexcept { return logical_size_; }
    std::uint64_t tls_address() const noexcept { return tls_address_; }
    std::size_t region_size() const noexcept { return mapping_size_; }
    const GuestMemory* memory_owner() const noexcept { return memory_; }
    void reset() noexcept;

private:
    GuestMemory* memory_ = nullptr;
    std::uint64_t address_ = 0;
    std::uint64_t tls_address_ = 0;
    std::uint64_t mapping_base_ = 0;
    std::size_t mapping_size_ = 0;
    std::size_t logical_size_ = 0;
};

} // namespace switchruntime
