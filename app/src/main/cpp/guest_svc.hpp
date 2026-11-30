#pragma once

#include "guest_thread.hpp"

#include <cstddef>
#include <cstdint>

namespace switchruntime {

enum class GuestSvcRewriteStatus : std::uint8_t {
    Ok,
    InvalidInput,
    ImmediateOutOfRange
};

// Rewrites SVC instructions in a caller-supplied instruction-only range to
// BRK #0x8000|imm. The caller must provide decoded executable instruction
// words, not an entire PT_LOAD segment that may contain literal-pool data.
GuestSvcRewriteStatus rewrite_aarch64_svc_instructions(
    std::uint32_t* instruction_words,
    std::size_t word_count,
    std::size_t& rewritten_count) noexcept;

enum class GuestSvcDispatchStatus : std::uint8_t {
    Handled,
    UnknownService,
    NotAServiceCall,
    HandlerTableFull
};

class GuestSvcDispatcher final {
public:
    using Handler = std::int64_t (*)(GuestAarch64Context&, void*) noexcept;

    bool register_handler(std::uint16_t service_number,
                          Handler handler,
                          void* opaque = nullptr) noexcept;
    GuestSvcDispatchStatus dispatch(GuestAarch64Context& context) const noexcept;

private:
    struct Entry {
        std::uint16_t service_number = 0;
        Handler handler = nullptr;
        void* opaque = nullptr;
    };
    static constexpr std::size_t kMaxHandlers = 32;
    Entry entries_[kMaxHandlers]{};
    std::size_t count_ = 0;
};

} // namespace switchruntime
