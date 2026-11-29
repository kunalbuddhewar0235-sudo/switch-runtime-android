#pragma once

namespace switchruntime {

// Runs only a fixed, runtime-generated AArch64 test stub on the dedicated
// worker. It does not enable general guest execution or recover guest faults.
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
    GuestYieldTrapMismatch = 22
};

GuestEntryProbeStatus run_guest_entry_roundtrip_probe() noexcept;
const char* guest_entry_probe_status_name(GuestEntryProbeStatus status) noexcept;

} // namespace switchruntime
