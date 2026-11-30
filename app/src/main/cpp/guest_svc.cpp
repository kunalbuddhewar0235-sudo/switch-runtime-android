#include "guest_svc.hpp"

#include <cerrno>
#include <limits>

namespace switchruntime {

GuestSvcRewriteStatus rewrite_aarch64_svc_instructions(
    std::uint32_t* words,
    std::size_t word_count,
    std::size_t& rewritten_count) noexcept {
    rewritten_count = 0;
    if (words == nullptr && word_count != 0)
        return GuestSvcRewriteStatus::InvalidInput;

    constexpr std::uint32_t kOpcodeMask = 0xffe0001fU;
    constexpr std::uint32_t kSvcOpcode = 0xd4000001U;
    constexpr std::uint32_t kBrkOpcode = 0xd4200000U;
    constexpr std::uint16_t kServiceTag = 0x8000U;
    constexpr std::uint16_t kImmediateMask = 0x7fffU;

    // Validate the whole range first so an unsupported immediate never leaves
    // a partially rewritten instruction stream.
    for (std::size_t i = 0; i < word_count; ++i) {
        if ((words[i] & kOpcodeMask) == kSvcOpcode) {
            const auto immediate = static_cast<std::uint16_t>((words[i] >> 5U) & 0xffffU);
            if ((immediate & kServiceTag) != 0 ||
                immediate > kImmediateMask)
                return GuestSvcRewriteStatus::ImmediateOutOfRange;
            ++rewritten_count;
        }
    }

    for (std::size_t i = 0; i < word_count; ++i) {
        if ((words[i] & kOpcodeMask) == kSvcOpcode) {
            const auto immediate = static_cast<std::uint16_t>((words[i] >> 5U) & 0xffffU);
            const auto tagged = static_cast<std::uint16_t>(kServiceTag | immediate);
            words[i] = kBrkOpcode | (static_cast<std::uint32_t>(tagged) << 5U);
        }
    }
    return GuestSvcRewriteStatus::Ok;
}

bool GuestSvcDispatcher::register_handler(std::uint16_t service_number,
                                          Handler handler,
                                          void* opaque) noexcept {
    if (handler == nullptr || (service_number & 0x8000U) != 0)
        return false;
    for (std::size_t i = 0; i < count_; ++i) {
        if (entries_[i].service_number == service_number) return false;
    }
    if (count_ == kMaxHandlers) return false;
    entries_[count_++] = {service_number, handler, opaque};
    return true;
}

GuestSvcDispatchStatus GuestSvcDispatcher::dispatch(
    GuestAarch64Context& context) const noexcept {
    if (context.trap.kind != GuestTrapKind::ServiceCall)
        return GuestSvcDispatchStatus::NotAServiceCall;

    for (std::size_t i = 0; i < count_; ++i) {
        if (entries_[i].service_number == context.trap.service_number) {
            const std::int64_t result =
                entries_[i].handler(context, entries_[i].opaque);
            context.x[0] = static_cast<std::uint64_t>(result);
            context.trap.result = result;
            return GuestSvcDispatchStatus::Handled;
        }
    }

    constexpr std::int64_t kNoSys = -ENOSYS;
    context.x[0] = static_cast<std::uint64_t>(kNoSys);
    context.trap.result = kNoSys;
    return GuestSvcDispatchStatus::UnknownService;
}

} // namespace switchruntime
