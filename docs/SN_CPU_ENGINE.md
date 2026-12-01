# SN CPU Engine — implementation contract

This document is the implementation contract for the first CPU milestone. It deliberately separates a backend-selection policy from actual guest execution.

## Backend order

1. Native AArch64 only when module validation, host/guest ABI, TLS, signal boundary, and Horizon service bridge are all verified.
2. Dynarmic AArch64 JIT only when the module is supported by the JIT, TLS semantics are supported, and all required Horizon service calls are bridged.
3. Disabled otherwise.

The selector in `app/src/main/cpp/cpu_backend.hpp` is fail-closed. It does not itself execute guest code and is not wired into the current guest entry gate. This avoids accidentally enabling native or JIT execution from incomplete probes.

## Current known blocker

The existing target-device report says host executable-memory probes pass, but the controlled guest cooperative-yield/trap test reports InvalidTrap. General guest execution must remain disabled until the trap boundary is corrected and re-tested on the target phone.

## Next CPU implementation work

- Version and assert C++/assembly context offsets.
- Implement the dedicated guest worker lifecycle and host-state restoration.
- Test guest TPIDR_EL0 installation/restoration without Bionic calls during guest execution.
- Implement signal trampoline behavior and synchronous/asynchronous fault tests.
- Decode guest SVC sites and route only known Horizon services; unknown calls fail closed.
- Integrate Dynarmic behind a backend interface after dependency and Android ABI validation.
- Add native/JIT differential tests, invalidation tests, and controlled homebrew execution tests.

No retail game execution is claimed by this milestone.
