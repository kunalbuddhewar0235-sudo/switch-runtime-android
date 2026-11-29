#pragma once

namespace switchruntime {

// Runs a bounded host-only SIGUSR2 delivery test on the calling worker thread.
// Verifies SA_ONSTACK delivery and that host TPIDR_EL0 remains unchanged.
// This does not test guest TPIDR_EL0 switching or synchronous guest faults.
bool run_host_signal_probe() noexcept;

} // namespace switchruntime
