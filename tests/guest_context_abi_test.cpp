#include "../app/src/main/cpp/aarch64_host_boundary.hpp"
#include "../app/src/main/cpp/guest_thread.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>

int main() {
    switchruntime::Aarch64HostCalleeSaved snapshot{};
    assert(reinterpret_cast<std::uintptr_t>(&snapshot) % 16 == 0);
    assert(sizeof(snapshot) == 176);
    assert(offsetof(switchruntime::Aarch64HostCalleeSaved, x30) == 88);
    assert(offsetof(switchruntime::Aarch64HostCalleeSaved, sp) == 96);
    assert(offsetof(switchruntime::Aarch64HostCalleeSaved, d8_d15) == 104);
    switchruntime::GuestAarch64Context guest{};
    assert(reinterpret_cast<std::uintptr_t>(&guest) % 16 == 0);
    assert(switchruntime::kGuestAarch64ContextAbiVersion == 2);
    assert(sizeof(guest) == 864);
    assert(offsetof(switchruntime::GuestAarch64Context, x) == 0);
    assert(offsetof(switchruntime::GuestAarch64Context, v) == 248);
    assert(offsetof(switchruntime::GuestAarch64Context, fpcr) == 760);
    assert(offsetof(switchruntime::GuestAarch64Context, sp) == 768);
    assert(offsetof(switchruntime::GuestAarch64Context, pc) == 776);
    assert(offsetof(switchruntime::GuestAarch64Context, guest_tp) == 792);\n    assert(offsetof(switchruntime::GuestAarch64Context, trap) == 824);
    return 0;
}
