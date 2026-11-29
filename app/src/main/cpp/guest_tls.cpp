#include "guest_tls.hpp"

#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace switchruntime {

GuestTlsBlock::~GuestTlsBlock() { reset(); }

GuestTlsBlock::GuestTlsBlock(GuestTlsBlock&& other) noexcept
    : ledger_(other.ledger_), storage_(std::move(other.storage_)),
      data_offset_(other.data_offset_), logical_size_(other.logical_size_),
      charged_size_(other.charged_size_), alignment_(other.alignment_),
      virtual_address_(other.virtual_address_) {
    other.ledger_ = nullptr;
    other.data_offset_ = 0;
    other.logical_size_ = 0;
    other.charged_size_ = 0;
    other.alignment_ = 1;
    other.virtual_address_ = 0;
}

GuestTlsBlock& GuestTlsBlock::operator=(GuestTlsBlock&& other) noexcept {
    if (this == &other) return *this;
    reset();
    ledger_ = other.ledger_;
    storage_ = std::move(other.storage_);
    data_offset_ = other.data_offset_;
    logical_size_ = other.logical_size_;
    charged_size_ = other.charged_size_;
    alignment_ = other.alignment_;
    virtual_address_ = other.virtual_address_;
    other.ledger_ = nullptr;
    other.data_offset_ = 0;
    other.logical_size_ = 0;
    other.charged_size_ = 0;
    other.alignment_ = 1;
    other.virtual_address_ = 0;
    return *this;
}

void GuestTlsBlock::reset() noexcept {
    if (ledger_ != nullptr) ledger_->release_guest(charged_size_);
    ledger_ = nullptr;
    storage_.clear();
    data_offset_ = 0;
    logical_size_ = 0;
    charged_size_ = 0;
    alignment_ = 1;
    virtual_address_ = 0;
}

std::uint8_t* GuestTlsBlock::data() noexcept {
    return storage_.empty() ? nullptr : storage_.data() + data_offset_;
}

const std::uint8_t* GuestTlsBlock::data() const noexcept {
    return storage_.empty() ? nullptr : storage_.data() + data_offset_;
}

GuestTlsAllocator::GuestTlsAllocator(
    MemoryLedger& ledger,
    const std::vector<std::uint8_t>& initialization_template,
    std::size_t alignment, std::uint64_t virtual_address)
    : ledger_(ledger), template_(initialization_template), alignment_(alignment),
      virtual_address_(virtual_address) {
    valid_ = alignment_ != 0 && (alignment_ & (alignment_ - 1)) == 0 &&
             alignment_ <= (1U << 20);
}

bool GuestTlsAllocator::allocate(GuestTlsBlock& output) const {
    if (!valid_ || output) return false;

    // Empty PT_TLS is valid and needs no backing allocation.
    if (template_.empty()) {
        output.ledger_ = &ledger_;
        output.alignment_ = alignment_;
        output.virtual_address_ = virtual_address_;
        return true;
    }

    const std::size_t padding = alignment_ - 1;
    if (template_.size() > std::numeric_limits<std::size_t>::max() - padding)
        return false;
    const std::size_t charged = template_.size() + padding;
    if (!ledger_.reserve_guest(charged)) return false;

    try {
        std::vector<std::uint8_t> storage(charged, 0);
        const auto base = reinterpret_cast<std::uintptr_t>(storage.data());
        if (base > std::numeric_limits<std::uintptr_t>::max() - padding) {
            ledger_.release_guest(charged);
            return false;
        }
        const auto aligned = (base + padding) & ~static_cast<std::uintptr_t>(padding);
        const auto offset = static_cast<std::size_t>(aligned - base);
        std::memcpy(storage.data() + offset, template_.data(), template_.size());

        output.storage_ = std::move(storage);
        output.data_offset_ = offset;
        output.logical_size_ = template_.size();
        output.charged_size_ = charged;
        output.alignment_ = alignment_;
        output.virtual_address_ = virtual_address_;
        output.ledger_ = &ledger_;
        return true;
    } catch (const std::bad_alloc&) {
        ledger_.release_guest(charged);
        return false;
    } catch (const std::length_error&) {
        ledger_.release_guest(charged);
        return false;
    }
}

} // namespace switchruntime
