#pragma once

#include "guest_memory.hpp"
#include "guest_thread.hpp"

#include <cstdint>

namespace switchruntime {

enum class GuestEntryStatus : std::uint8_t {
    Ready,
    InvalidThreadState,
    InvalidProgramCounter,
    EntryNotExecutable,
    NativeExecutableMappingUnavailable
};

struct GuestEntryCheck {
    GuestEntryStatus status = GuestEntryStatus::InvalidThreadState;
    std::uint32_t first_instruction = 0;
};

// Safety gate only: validates guest state and instruction-page permissions.
// GuestMemory now uses mmap-backed regions, but a complete native context
// switch, ABI/TLS setup, and exception boundary are not implemented. This
// gate therefore deliberately never transfers control to the guest entry.
class GuestExecutionGate final {
public:
    static GuestEntryCheck inspect(const GuestThread& thread,
                                   const GuestMemory& memory) {
        const auto& context = thread.context();
        if (!thread.initialized() ||
            (context.state != GuestThreadState::Runnable &&
             context.state != GuestThreadState::Running))
            return {GuestEntryStatus::InvalidThreadState, 0};
        if (context.pc == 0 || (context.pc & 3U) != 0)
            return {GuestEntryStatus::InvalidProgramCounter, 0};
        std::uint32_t instruction = 0;
        if (!memory.fetch_u32(context.pc, instruction))
            return {GuestEntryStatus::EntryNotExecutable, 0};
        return {GuestEntryStatus::NativeExecutableMappingUnavailable, instruction};
    }
};

} // namespace switchruntime
