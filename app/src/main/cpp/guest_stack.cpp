#include "guest_stack.hpp"

#include <limits>
#include <utility>

namespace switchruntime {
namespace {
constexpr std::uint64_t kGuestPageSize = 4096;
}

GuestStack::~GuestStack() { reset(); }

GuestStack::GuestStack(GuestStack&& other) noexcept
    : memory_(other.memory_), base_(other.base_), size_(other.size_) {
    other.memory_ = nullptr;
    other.base_ = 0;
    other.size_ = 0;
}

GuestStack& GuestStack::operator=(GuestStack&& other) noexcept {
    if (this == &other) return *this;
    reset();
    memory_ = other.memory_;
    base_ = other.base_;
    size_ = other.size_;
    other.memory_ = nullptr;
    other.base_ = 0;
    other.size_ = 0;
    return *this;
}

bool GuestStack::map(GuestMemory& memory, std::uint64_t base,
                     std::size_t size, GuestStack& output) {
    if (output.valid() || base == 0 || size == 0 || (base & (kGuestPageSize - 1)) != 0 ||
        (size & (kGuestPageSize - 1)) != 0 ||
        size > std::numeric_limits<std::uint64_t>::max() - base)
        return false;
    if (!memory.map(base, size, GuestPermission::Read | GuestPermission::Write))
        return false;
    output.memory_ = &memory;
    output.base_ = base;
    output.size_ = size;
    return true;
}

void GuestStack::reset() noexcept {
    if (memory_ != nullptr) memory_->unmap(base_);
    memory_ = nullptr;
    base_ = 0;
    size_ = 0;
}

} // namespace switchruntime
