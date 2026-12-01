#include "../app/src/main/cpp/guest_execution.hpp"
#include <cassert>

int main() {
    using namespace switchruntime;
    assert(map_guest_boundary_status(GuestBoundaryStatus::InvalidGuestStack) ==
           GuestEntryStatus::InvalidGuestStack);
    assert(map_guest_boundary_status(GuestBoundaryStatus::GuestStackNotMapped) ==
           GuestEntryStatus::InvalidGuestStack);
    assert(map_guest_boundary_status(GuestBoundaryStatus::InvalidGuestEntry) ==
           GuestEntryStatus::InvalidProgramCounter);
    assert(map_guest_boundary_status(GuestBoundaryStatus::GuestTlsNotMapped) ==
           GuestEntryStatus::InvalidGuestTls);
    assert(map_guest_boundary_status(GuestBoundaryStatus::EntryNotExecutable) ==
           GuestEntryStatus::EntryNotExecutable);
    assert(map_guest_boundary_status(GuestBoundaryStatus::ThreadNotRunnable) ==
           GuestEntryStatus::InvalidThreadState);
    return 0;
}
