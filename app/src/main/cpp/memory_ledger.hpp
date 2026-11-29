#pragma once

#include <cstdint>
#include <mutex>

namespace switchruntime {

struct MemorySnapshot {
    std::uint64_t total_limit_bytes;
    std::uint64_t guest_limit_bytes;
    std::uint64_t total_used_bytes;
    std::uint64_t guest_used_bytes;
};

class MemoryLedger final {
public:
    static constexpr std::uint64_t GiB = 1024ULL * 1024ULL * 1024ULL;

    explicit MemoryLedger(std::uint64_t total_limit = 5 * GiB,
                          std::uint64_t guest_limit = 4 * GiB);

    bool reserve_guest(std::uint64_t bytes);
    bool reserve_runtime(std::uint64_t bytes);
    void release_guest(std::uint64_t bytes);
    void release_runtime(std::uint64_t bytes);
    MemorySnapshot snapshot() const;

private:
    mutable std::mutex mutex_;
    std::uint64_t total_limit_;
    std::uint64_t guest_limit_;
    std::uint64_t total_used_ = 0;
    std::uint64_t guest_used_ = 0;
};

} // namespace switchruntime
