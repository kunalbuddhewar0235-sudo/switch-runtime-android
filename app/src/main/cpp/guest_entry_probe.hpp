#pragma once

namespace switchruntime {

// Runs only a fixed, runtime-generated AArch64 test stub on the dedicated
// worker. It does not enable general guest execution or recover guest faults.
bool run_guest_entry_roundtrip_probe() noexcept;

} // namespace switchruntime
