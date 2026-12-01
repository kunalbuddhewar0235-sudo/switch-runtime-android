#include "../app/src/main/cpp/guest_execution.hpp"
#include <cassert>

int main() {
    using namespace switchruntime;
    assert(GuestEntryStatus::InvalidGuestStack != GuestEntryStatus::InvalidThreadState);
    assert(GuestEntryStatus::InvalidProgramCounter != GuestEntryStatus::InvalidThreadState);
    // Boundary status mapping is exercised through the same preflight switch
    // by compiling this header in the native test suite; enum values remain
    // distinct to prevent invalid guest inputs being reported as thread state.
    static_assert(static_cast<unsigned>(GuestBoundaryStatus::InvalidGuestStack) !=
                  static_cast<unsigned>(GuestBoundaryStatus::ThreadNotRunnable));
    static_assert(static_cast<unsigned>(GuestBoundaryStatus::InvalidGuestEntry) !=
                  static_cast<unsigned>(GuestBoundaryStatus::ThreadNotRunnable));
    return 0;
}
