#include "../app/src/main/cpp/guest_entry_probe.hpp"

#include <cassert>

int main() {
#if !defined(__aarch64__)
    assert(switchruntime::run_guest_entry_roundtrip_probe() ==
           switchruntime::GuestEntryProbeStatus::NotAarch64);
#endif
    return 0;
}
