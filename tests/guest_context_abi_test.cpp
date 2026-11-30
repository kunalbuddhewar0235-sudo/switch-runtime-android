#include "../app/src/main/cpp/aarch64_host_boundary.hpp"
#include "../app/src/main/cpp/guest_thread.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <type_traits>

using switchruntime::Aarch64HostCalleeSaved;
using switchruntime::GuestAarch64Context;
using switchruntime::GuestTrapRecord;

static_assert(std::is_standard_layout_v<Aarch64HostCalleeSaved>);
static_assert(alignof(Aarch64HostCalleeSaved) == 16);
static_assert(sizeof(Aarch64HostCalleeSaved) == 176);
static_assert(offsetof(Aarch64HostCalleeSaved, x30) == 88);
static_assert(offsetof(Aarch64HostCalleeSaved, sp) == 96);
static_assert(offsetof(Aarch64HostCalleeSaved, d8_d15) == 104);

static_assert(std::is_standard_layout_v<GuestTrapRecord>);
static_assert(sizeof(GuestTrapRecord) == 40);
static_assert(offsetof(GuestTrapRecord, kind) == 0);
static_assert(offsetof(GuestTrapRecord, signal_number) == 4);
static_assert(offsetof(GuestTrapRecord, signal_code) == 8);
static_assert(offsetof(GuestTrapRecord, service_number) == 12);
static_assert(offsetof(GuestTrapRecord, pc) == 16);
static_assert(offsetof(GuestTrapRecord, fault_address) == 24);
static_assert(offsetof(GuestTrapRecord, result) == 32);

static_assert(std::is_standard_layout_v<GuestAarch64Context>);
static_assert(alignof(GuestAarch64Context) == 16);
static_assert(sizeof(GuestAarch64Context) == 864);
static_assert(offsetof(GuestAarch64Context, x) == 0);
static_assert(offsetof(GuestAarch64Context, v) == 248);
static_assert(offsetof(GuestAarch64Context, fpcr) == 760);
static_assert(offsetof(GuestAarch64Context, fpsr) == 764);
static_assert(offsetof(GuestAarch64Context, sp) == 768);
static_assert(offsetof(GuestAarch64Context, pc) == 776);
static_assert(offsetof(GuestAarch64Context, pstate) == 784);
static_assert(offsetof(GuestAarch64Context, guest_tp) == 792);
static_assert(offsetof(GuestAarch64Context, stack_base) == 800);
static_assert(offsetof(GuestAarch64Context, stack_size) == 808);
static_assert(offsetof(GuestAarch64Context, state) == 816);
static_assert(offsetof(GuestAarch64Context, trap) == 824);

int main() {
    Aarch64HostCalleeSaved host{};
    GuestAarch64Context guest{};
    assert(reinterpret_cast<std::uintptr_t>(&host) % 16 == 0);
    assert(reinterpret_cast<std::uintptr_t>(&guest) % 16 == 0);
    assert(switchruntime::kGuestAarch64ContextAbiVersion == 2);
    assert(guest.pc == 0);
    assert(guest.sp == 0);
    assert(guest.guest_tp == 0);
    assert(guest.trap.kind == switchruntime::GuestTrapKind::None);
    assert(guest.state == switchruntime::GuestThreadState::Created);
    return 0;
}
