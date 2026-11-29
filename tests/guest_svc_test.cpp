#include "../app/src/main/cpp/guest_svc.hpp"

#include <cassert>
#include <cstdint>

namespace {
std::int64_t test_service(switchruntime::GuestAarch64Context& context,
                          void* opaque) noexcept {
    context.x[1] = 0x1234;
    return static_cast<std::int64_t>(
        reinterpret_cast<std::uintptr_t>(opaque)) + 7;
}
}

int main() {
    constexpr std::uint32_t svc_0x12 = 0xd4000001U | (0x12U << 5U);
    std::uint32_t code[] = {0xd503201fU, svc_0x12, 0xd65f03c0U};
    std::size_t rewritten = 0;
    assert(switchruntime::rewrite_aarch64_svc_instructions(
        code, 3, rewritten) == switchruntime::GuestSvcRewriteStatus::Ok);
    assert(rewritten == 1);
    assert(code[1] == (0xd4200000U | (0x8012U << 5U)));

    std::uint32_t invalid[] = {
        svc_0x12,
        0xd4000001U | (0x8000U << 5U)
    };
    const std::uint32_t before0 = invalid[0];
    const std::uint32_t before1 = invalid[1];
    assert(switchruntime::rewrite_aarch64_svc_instructions(
        invalid, 2, rewritten) ==
        switchruntime::GuestSvcRewriteStatus::ImmediateOutOfRange);
    assert(invalid[0] == before0 && invalid[1] == before1);
    assert(rewritten == 1);

    switchruntime::GuestAarch64Context context{};
    context.trap.kind = switchruntime::GuestTrapKind::ServiceCall;
    context.trap.service_number = 0x12;
    switchruntime::GuestSvcDispatcher dispatcher;
    assert(dispatcher.register_handler(0x12, test_service,
                                       reinterpret_cast<void*>(std::uintptr_t{35})));
    assert(!dispatcher.register_handler(0x12, test_service));
    assert(dispatcher.dispatch(context) ==
           switchruntime::GuestSvcDispatchStatus::Handled);
    assert(context.x[0] == 42);
    assert(context.x[1] == 0x1234);
    assert(context.trap.result == 42);

    context.trap.service_number = 0x13;
    assert(dispatcher.dispatch(context) ==
           switchruntime::GuestSvcDispatchStatus::UnknownService);
    assert(static_cast<std::int64_t>(context.x[0]) == -38);
    assert(context.trap.result == -38);

    context.trap.kind = switchruntime::GuestTrapKind::Yield;
    assert(dispatcher.dispatch(context) ==
           switchruntime::GuestSvcDispatchStatus::NotAServiceCall);
    return 0;
}
