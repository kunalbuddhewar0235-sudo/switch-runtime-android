#pragma once

#include <cstdint>

namespace switchruntime {

// Runs fixed, runtime-generated AArch64 stubs on the dedicated worker.
// Exercises cooperative yield/resume, one rewritten SVC dispatch, and one
// synchronous fault exit. It does not enable general Switch module execution.
// Zero means PASS; nonzero values identify the first failed stage.
enum class GuestEntryProbeStatus : unsigned {
    Pass = 0,
    CodeMapFailed = 1,
    CodeWriteOrProtectFailed = 2,
    TlsAllocationFailed = 3,
    TlsMappingFailed = 4,
    StackMappingFailed = 5,
    ThreadInitializationFailed = 6,
    SignalMaskFailed = 7,
    HostThreadPointerZero = 8,
    HostThreadPointerNotRestored = 9,
    GuestReturnValueMismatch = 10,
    ContextReturnRegisterMismatch = 11,
    GuestThreadPointerReadbackMismatch = 12,
    SignalMaskRestoreFailed = 13,
    Exception = 14,
    NotAarch64 = 15,
    HostFpStateNotRestored = 16,
    GuestGeneralRegisterMismatch = 17,
    GuestSimdRegisterMismatch = 18,
    GuestFpStateMismatch = 19,
    GuestStackPointerMismatch = 20,
    GuestSignalHandlerInstallFailed = 21,
    GuestYieldTrapMismatch = 22,
    GuestYieldRunStatusMismatch = 23,
    GuestYieldTrapKindMismatch = 24,
    GuestYieldPcMismatch = 25
};

struct GuestEntryProbeDiagnostics final {
    std::uint32_t run_status = 0xffffffffU;
    std::uint32_t trap_kind = 0xffffffffU;
    std::uint32_t signal_number = 0;
    std::int32_t signal_code = 0;
    std::uint64_t trap_pc = 0;
    std::uint64_t fault_address = 0;
    std::uint64_t guest_pc = 0;
    std::uint64_t guest_lr = 0;
    std::uint64_t guest_sp = 0;
    std::uint32_t trap_count = 0;
};

GuestEntryProbeStatus run_guest_entry_roundtrip_probe(
    GuestEntryProbeDiagnostics* diagnostics = nullptr) noexcept;
const char* guest_entry_probe_status_name(GuestEntryProbeStatus status) noexcept;

} // namespace switchruntime
