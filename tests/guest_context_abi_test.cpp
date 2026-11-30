#include "../app/src/main/cpp/guest_thread.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <type_traits>

using switchruntime::GuestAarch64Context;

static_assert(std::is_standard_layout_v<GuestAarch64Context>);
static_assert(alignof(GuestAarch64Context) == alignof(std::uint64_t));
static_assert(sizeof(GuestAarch64Context) == 824);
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

int main() {
    GuestAarch64Context context{};
    assert(context.pc == 0);
    assert(context.sp == 0);
    assert(context.guest_tp == 0);
    assert(context.state == switchruntime::GuestThreadState::Created);
    return 0;
}
