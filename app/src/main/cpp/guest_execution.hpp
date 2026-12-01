#pragma once

#include "guest_memory.hpp"
#include "guest_thread.hpp"
#include "guest_context_boundary.hpp"

#include <cstdint>

namespace switchruntime {

enum class GuestEntryStatus : std::uint8_t {
    Ready,
    InvalidThreadState,
    InvalidProgramCounter,
    EntryNotExecutable,
    InvalidGuestStack,
    InvalidGuestTls,
    NativeContextBackendUnavailable
};

struct GuestEntryCheck {
    GuestEntryStatus status = GuestEntryStatus::InvalidThreadState;
    std::uint32_t first_instruction = 0;
};

// Full preflight only. Even when all guest mappings validate, this gate
// refuses control transfer until an ABI-correct context backend exists.
class GuestExecutionGate final {
public:
    static GuestEntryCheck inspect(const GuestThread& thread,
                                   const GuestMemory& memory) {
        const auto& context = thread.context();
        if (!thread.initialized() || context.state != GuestThreadState::Runnable)
            return {GuestEntryStatus::InvalidThreadState, 0};
        if (context.pc == 0 || (context.pc & 3U) != 0)
            return {GuestEntryStatus::InvalidProgramCounter, 0};

        const auto boundary = GuestContextBoundary::prepare(thread, memory);
        switch (boundary.status) {
            case GuestBoundaryStatus::InvalidGuestStack:
            case GuestBoundaryStatus::GuestStackNotMapped:
                return {GuestEntryStatus::InvalidGuestStack, 0};
            case GuestBoundaryStatus::InvalidGuestEntry:
                return {GuestEntryStatus::InvalidProgramCounter, 0};
            case GuestBoundaryStatus::GuestTlsNotMapped:
                return {GuestEntryStatus::InvalidGuestTls, 0};
            case GuestBoundaryStatus::EntryNotExecutable:
                return {GuestEntryStatus::EntryNotExecutable, 0};
            case GuestBoundaryStatus::NativeBackendUnavailable: {
                std::uint32_t instruction = 0;
                if (!memory.fetch_u32(context.pc, instruction))
                    return {GuestEntryStatus::EntryNotExecutable, 0};
                return {GuestEntryStatus::NativeContextBackendUnavailable, instruction};
            }
            default:
                return {GuestEntryStatus::InvalidThreadState, 0};
        }
    }
};

} // namespace switchruntime
