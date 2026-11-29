#pragma once

#include "guest_thread.hpp"
#include "aarch64_host_boundary.hpp"
#include "guest_memory.hpp"

#include <cstdint>
#include <limits>

namespace switchruntime {

// Preflight descriptor for general guest module entry. The separate
// cooperative AArch64 diagnostic boundary does not make this general gate
// transfer control or expose arbitrary guest execution.
struct GuestHostBoundary final {
    std::uint64_t host_stack_pointer = 0;
    std::uint64_t host_frame_pointer = 0;
    std::uint64_t host_link_register = 0;
    std::uint64_t host_thread_pointer = 0; // opaque snapshot supplied by platform layer
    std::uint64_t guest_stack_pointer = 0;
    std::uint64_t guest_program_counter = 0;
    std::uint64_t guest_thread_pointer = 0;
    std::uint64_t guest_pstate = 0;
    bool host_state_captured = false;
    bool guest_state_validated = false;
};

enum class GuestBoundaryStatus : std::uint8_t {
    ReadyForNativeBackend,
    ThreadNotRunnable,
    InvalidGuestStack,
    InvalidGuestEntry,
    GuestStackNotMapped,
    GuestTlsNotMapped,
    EntryNotExecutable,
    NativeBackendUnavailable
};

struct GuestBoundaryCheck {
    GuestBoundaryStatus status = GuestBoundaryStatus::ThreadNotRunnable;
    GuestHostBoundary boundary{};
};

// Validates the contract inputs only. A real native backend must be supplied
// before this boundary can transfer control; this prevents unsafe C++ jumps.
class GuestContextBoundary final {
public:
    static GuestBoundaryCheck prepare(const GuestThread& thread, const GuestMemory& memory) noexcept {
        const auto& guest = thread.context();
        if (!thread.initialized() || guest.state != GuestThreadState::Runnable)
            return {GuestBoundaryStatus::ThreadNotRunnable, {}};
        if (guest.stack_base == 0 || guest.stack_size == 0 ||
            guest.stack_size > std::numeric_limits<std::uint64_t>::max() - guest.stack_base ||
            guest.sp <= guest.stack_base ||
            guest.sp > guest.stack_base + guest.stack_size ||
            (guest.sp & 15U) != 0)
            return {GuestBoundaryStatus::InvalidGuestStack, {}};
        if (guest.pc == 0 || (guest.pc & 3U) != 0)
            return {GuestBoundaryStatus::InvalidGuestEntry, {}};

        if (!memory.check_access(guest.sp - 16, 16, GuestPermission::Write))
            return {GuestBoundaryStatus::GuestStackNotMapped, {}};
        std::uint32_t first_instruction = 0;
        if (!memory.fetch_u32(guest.pc, first_instruction))
            return {GuestBoundaryStatus::EntryNotExecutable, {}};
        const auto& tls = thread.tls_mapping();
        if (guest.guest_tp == 0 || !tls.valid() || tls.address() != guest.guest_tp ||
            !memory.check_access(guest.guest_tp, tls.region_size(), GuestPermission::Read) ||
            !memory.check_access(guest.guest_tp, tls.region_size(), GuestPermission::Write))
            return {GuestBoundaryStatus::GuestTlsNotMapped, {}};

        GuestHostBoundary boundary{};
        boundary.guest_stack_pointer = guest.sp;
        boundary.guest_program_counter = guest.pc;
        boundary.guest_thread_pointer = guest.guest_tp;
        boundary.guest_pstate = guest.pstate;
        boundary.guest_state_validated = true;
        return {GuestBoundaryStatus::NativeBackendUnavailable, boundary};
    }
};

} // namespace switchruntime
