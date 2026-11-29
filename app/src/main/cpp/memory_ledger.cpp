#include "memory_ledger.hpp"

#include <stdexcept>

namespace switchruntime {

MemoryLedger::MemoryLedger(std::uint64_t total_limit, std::uint64_t guest_limit)
    : total_limit_(total_limit), guest_limit_(guest_limit) {
    if (guest_limit > total_limit) {
        throw std::invalid_argument("guest limit cannot exceed total limit");
    }
}

bool MemoryLedger::reserve_guest(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (bytes > guest_limit_ - guest_used_ || bytes > total_limit_ - total_used_) {
        return false;
    }
    guest_used_ += bytes;
    total_used_ += bytes;
    return true;
}

bool MemoryLedger::reserve_runtime(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (bytes > total_limit_ - total_used_) return false;
    total_used_ += bytes;
    return true;
}

void MemoryLedger::release_guest(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto released = bytes < guest_used_ ? bytes : guest_used_;
    guest_used_ -= released;
    total_used_ -= released;
}

void MemoryLedger::release_runtime(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto runtime_used = total_used_ - guest_used_;
    const auto released = bytes < runtime_used ? bytes : runtime_used;
    total_used_ -= released;
}

MemorySnapshot MemoryLedger::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {total_limit_, guest_limit_, total_used_, guest_used_};
}

} // namespace switchruntime
