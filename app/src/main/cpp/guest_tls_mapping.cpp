#include "guest_tls_mapping.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <utility>

namespace switchruntime {
namespace {
constexpr std::uint64_t kGuestPageSize = 4096;
constexpr std::uint64_t kAarch64TcbSize = 16;
constexpr std::uint64_t kDtvEntries = 2; // generation + initial module (module ID 1)
constexpr std::uint64_t kDtvSize = kDtvEntries * sizeof(std::uint64_t);
}

GuestTlsMapping::~GuestTlsMapping() { reset(); }

GuestTlsMapping::GuestTlsMapping(GuestTlsMapping&& other) noexcept
    : memory_(other.memory_), address_(other.address_), tls_address_(other.tls_address_),
      mapping_base_(other.mapping_base_), mapping_size_(other.mapping_size_),
      logical_size_(other.logical_size_) {
    other.memory_ = nullptr;
    other.address_ = 0;
    other.tls_address_ = 0;
    other.mapping_base_ = 0;
    other.mapping_size_ = 0;
    other.logical_size_ = 0;
}

GuestTlsMapping& GuestTlsMapping::operator=(GuestTlsMapping&& other) noexcept {
    if (this == &other) return *this;
    reset();
    memory_ = other.memory_;
    address_ = other.address_;
    tls_address_ = other.tls_address_;
    mapping_base_ = other.mapping_base_;
    mapping_size_ = other.mapping_size_;
    logical_size_ = other.logical_size_;
    other.memory_ = nullptr;
    other.address_ = 0;
    other.tls_address_ = 0;
    other.mapping_base_ = 0;
    other.mapping_size_ = 0;
    other.logical_size_ = 0;
    return *this;
}

bool GuestTlsMapping::map(GuestMemory& memory, std::uint64_t guest_address,
                          const GuestTlsBlock& source, GuestTlsMapping& output) {
    if (output.valid() || guest_address == 0 || !source || (source.size() != 0 && source.data() == nullptr))
        return false;

    const std::uint64_t alignment = std::max<std::uint64_t>(
        kGuestPageSize, static_cast<std::uint64_t>(source.alignment()));
    if ((alignment & (alignment - 1)) != 0 || (guest_address & (alignment - 1)) != 0)
        return false;

    // AArch64 Variant I: TP -> 16-byte TCB -> ABI padding -> static TLS.
    // PAD = (PT_TLS.p_vaddr - TCB_SIZE) modulo PT_TLS.p_align.
    const std::uint64_t tls_alignment =
        static_cast<std::uint64_t>(source.alignment());
    if (tls_alignment == 0 || (tls_alignment & (tls_alignment - 1)) != 0)
        return false;
    const std::uint64_t padding =
        (source.virtual_address() - kAarch64TcbSize) & (tls_alignment - 1);
    std::uint64_t tls_offset = 0;
    if (padding > std::numeric_limits<std::uint64_t>::max() - kAarch64TcbSize)
        return false;
    tls_offset = kAarch64TcbSize + padding;

    const std::uint64_t tls_size = source.size();
    if (tls_offset > std::numeric_limits<std::uint64_t>::max() - tls_size)
        return false;
    // Even with an empty PT_TLS image, reserve a distinct zero-length TLS
    // anchor before the DTV. Otherwise DTV begins exactly at tls_address and
    // its two entries overwrite the TLS pointer target.
    const std::uint64_t tls_storage_span = std::max<std::uint64_t>(tls_size, 1);
    if (tls_offset > std::numeric_limits<std::uint64_t>::max() - tls_storage_span)
        return false;
    const std::uint64_t dtv_offset_unaligned = tls_offset + tls_storage_span;
    if (dtv_offset_unaligned > std::numeric_limits<std::uint64_t>::max() - 7)
        return false;
    const std::uint64_t dtv_offset = (dtv_offset_unaligned + 7) & ~std::uint64_t{7};
    if (dtv_offset > std::numeric_limits<std::uint64_t>::max() - kDtvSize)
        return false;
    const std::uint64_t logical_end = dtv_offset + kDtvSize;
    if (logical_end > std::numeric_limits<std::uint64_t>::max() - (kGuestPageSize - 1) ||
        guest_address > std::numeric_limits<std::uint64_t>::max() - logical_end)
        return false;
    const std::uint64_t rounded =
        (logical_end + kGuestPageSize - 1) & ~(kGuestPageSize - 1);
    if (rounded == 0 || rounded > std::numeric_limits<std::size_t>::max())
        return false;

    std::uint64_t tls_address = 0;
    std::uint64_t dtv_address = 0;
    if (guest_address > std::numeric_limits<std::uint64_t>::max() - tls_offset ||
        guest_address > std::numeric_limits<std::uint64_t>::max() - dtv_offset)
        return false;
    tls_address = guest_address + tls_offset;
    dtv_address = guest_address + dtv_offset;

    if (!memory.map(guest_address, static_cast<std::size_t>(rounded),
                    GuestPermission::Read | GuestPermission::Write))
        return false;

    // TCB[0] points to DTV; TCB[1] is reserved. DTV[0] is generation,
    // DTV[1] is the static TLS block for the initial module (ID 1).
    const std::array<std::uint64_t, 2> tcb{dtv_address, 0};
    const std::array<std::uint64_t, 2> dtv{1, tls_address};
    if (!memory.write(guest_address, tcb.data(), sizeof(tcb)) ||
        (source.size() != 0 &&
         !memory.write(tls_address, source.data(), source.size())) ||
        !memory.write(dtv_address, dtv.data(), sizeof(dtv))) {
        memory.unmap(guest_address);
        return false;
    }

    output.memory_ = &memory;
    output.address_ = guest_address;
    output.tls_address_ = tls_address;
    output.mapping_base_ = guest_address;
    output.mapping_size_ = static_cast<std::size_t>(rounded);
    output.logical_size_ = source.size();
    return true;
}

void GuestTlsMapping::reset() noexcept {
    if (memory_ != nullptr) memory_->unmap(mapping_base_);
    memory_ = nullptr;
    address_ = 0;
    tls_address_ = 0;
    mapping_base_ = 0;
    mapping_size_ = 0;
    logical_size_ = 0;
}

} // namespace switchruntime
