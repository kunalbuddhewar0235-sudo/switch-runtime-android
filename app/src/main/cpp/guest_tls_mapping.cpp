#include "guest_tls_mapping.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace switchruntime {
namespace {
constexpr std::uint64_t kGuestPageSize = 4096;
}

GuestTlsMapping::~GuestTlsMapping() { reset(); }

GuestTlsMapping::GuestTlsMapping(GuestTlsMapping&& other) noexcept
    : memory_(other.memory_), address_(other.address_),
      mapping_base_(other.mapping_base_), mapping_size_(other.mapping_size_),
      logical_size_(other.logical_size_) {
    other.memory_ = nullptr;
    other.address_ = 0;
    other.mapping_base_ = 0;
    other.mapping_size_ = 0;
    other.logical_size_ = 0;
}

GuestTlsMapping& GuestTlsMapping::operator=(GuestTlsMapping&& other) noexcept {
    if (this == &other) return *this;
    reset();
    memory_ = other.memory_;
    address_ = other.address_;
    mapping_base_ = other.mapping_base_;
    mapping_size_ = other.mapping_size_;
    logical_size_ = other.logical_size_;
    other.memory_ = nullptr;
    other.address_ = 0;
    other.mapping_base_ = 0;
    other.mapping_size_ = 0;
    other.logical_size_ = 0;
    return *this;
}

bool GuestTlsMapping::map(GuestMemory& memory, std::uint64_t guest_address,
                          const GuestTlsBlock& source, GuestTlsMapping& output) {
    if (output.valid() || !source || source.size() == 0 || source.data() == nullptr)
        return false;

    const std::uint64_t alignment = std::max<std::uint64_t>(
        kGuestPageSize, static_cast<std::uint64_t>(source.alignment()));
    if ((alignment & (alignment - 1)) != 0 || (guest_address & (alignment - 1)) != 0)
        return false;

    const std::uint64_t logical_size = source.size();
    if (logical_size > std::numeric_limits<std::uint64_t>::max() - (kGuestPageSize - 1))
        return false;
    const std::uint64_t rounded = (logical_size + kGuestPageSize - 1) &
                                  ~(kGuestPageSize - 1);
    if (rounded == 0 || rounded > std::numeric_limits<std::size_t>::max() ||
        guest_address > std::numeric_limits<std::uint64_t>::max() - rounded)
        return false;

    if (!memory.map(guest_address, static_cast<std::size_t>(rounded),
                    GuestPermission::Read | GuestPermission::Write))
        return false;
    if (!memory.write(guest_address, source.data(), source.size())) {
        memory.unmap(guest_address);
        return false;
    }

    output.memory_ = &memory;
    output.address_ = guest_address;
    output.mapping_base_ = guest_address;
    output.mapping_size_ = static_cast<std::size_t>(rounded);
    output.logical_size_ = source.size();
    return true;
}

void GuestTlsMapping::reset() noexcept {
    if (memory_ != nullptr) memory_->unmap(mapping_base_);
    memory_ = nullptr;
    address_ = 0;
    mapping_base_ = 0;
    mapping_size_ = 0;
    logical_size_ = 0;
}

} // namespace switchruntime
