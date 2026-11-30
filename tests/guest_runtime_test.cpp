#include "../app/src/main/cpp/guest_runtime.hpp"

#include <cassert>

int main() {
#if !defined(__aarch64__)
    switchruntime::GuestAarch64Context context{};
    switchruntime::GuestSvcDispatcher dispatcher;
    const auto result = switchruntime::run_guest_cooperative(context, dispatcher);
    assert(result.status == switchruntime::GuestRunStatus::NotAarch64);
    assert(result.trap_count == 0);
#endif
    return 0;
}
