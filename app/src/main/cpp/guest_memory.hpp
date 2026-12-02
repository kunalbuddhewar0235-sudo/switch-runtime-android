#pragma once
#include "memory_ledger.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace switchruntime {
enum class GuestPermission : std::uint8_t { None=0, Read=1, Write=2, Execute=4 };
constexpr GuestPermission operator|(GuestPermission a, GuestPermission b) {
    return static_cast<GuestPermission>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}
constexpr bool has_permission(GuestPermission value, GuestPermission bit) {
    return (static_cast<unsigned>(value) & static_cast<unsigned>(bit)) != 0;
}

class GuestMemory final {
public:
    explicit GuestMemory(MemoryLedger& ledger);
    ~GuestMemory();
    GuestMemory(const GuestMemory&) = delete;
    GuestMemory& operator=(const GuestMemory&) = delete;
    bool map(std::uint64_t address, std::size_t size, GuestPermission permissions);
    bool unmap(std::uint64_t address);
    bool protect(std::uint64_t address, GuestPermission permissions);
    bool protect_page(std::uint64_t page_address, GuestPermission permissions);
    bool read(std::uint64_t address, void* output, std::size_t size) const;
    bool write(std::uint64_t address, const void* input, std::size_t size);
    bool fetch_u32(std::uint64_t address, std::uint32_t& instruction) const;
    bool check_access(std::uint64_t address, std::size_t size, GuestPermission required) const;
    class HostAddressLease final {
    public:
        HostAddressLease() = default;
        HostAddressLease(const HostAddressLease&) = delete;
        HostAddressLease& operator=(const HostAddressLease&) = delete;
        HostAddressLease(HostAddressLease&&) noexcept = default;
        HostAddressLease& operator=(HostAddressLease&&) noexcept = default;
        explicit operator bool() const noexcept { return address_ != nullptr; }
        const void* get() const noexcept { return address_; }
    private:
        friend class GuestMemory;
        HostAddressLease(std::unique_lock<std::mutex>&& lock, const void* address)
            : lock_(std::move(lock)), address_(address) {}
        std::unique_lock<std::mutex> lock_{};
        const void* address_ = nullptr;
    };
    // The lease holds GuestMemory's mutex for the pointer's entire lifetime,
    // preventing concurrent unmap/protect while a caller uses the address.
    HostAddressLease host_address_lease(std::uint64_t address, std::size_t size,
                                        GuestPermission required) const;
    std::size_t region_count() const;

private:
    struct Region { std::size_t size; std::vector<GuestPermission> page_permissions; void* bytes; };
    MemoryLedger& ledger_;
    mutable std::mutex mutex_;
    std::map<std::uint64_t, Region> regions_;
};
} // namespace switchruntime
