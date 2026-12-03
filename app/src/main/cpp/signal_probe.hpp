#pragma once

namespace switchruntime {

// Ordinary host-only SIGUSR2 delivery on sigaltstack.
bool run_host_signal_probe() noexcept;

// AArch64-only diagnostic: enters a short assembly window with a marker TP,
// triggers a self-directed raw tgkill, restores host TP before the C handler,
// and verifies the guest TP survives the kernel signal return.
bool run_guest_tp_signal_probe() noexcept;

} // namespace switchruntime
