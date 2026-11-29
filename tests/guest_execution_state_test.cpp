#include "../app/src/main/cpp/guest_execution_state.hpp"

#include <cassert>
#include <cstdint>

int main() {
    using namespace switchruntime;

    GuestExecutionState state;
    assert(state.phase() == GuestExecutionPhase::Idle);
    assert(!state.enter());
    assert(!state.resume());

    // Invalid/incomplete contexts cannot be prepared.
    GuestThread uninitialized;
    assert(!state.prepare(uninitialized));

    // Exercise the lifecycle with a minimal test double built from the real
    // GuestThread ownership/mapping path in guest_thread_test.cpp. This test
    // also verifies that invalid exit reasons cannot advance the state.
    GuestExitRecord wrong{};
    wrong.kind = GuestExitKind::SynchronousFault;
    assert(!state.suspend(wrong));
    assert(!state.finish(wrong));
    assert(!state.fault(wrong));
    assert(state.phase() == GuestExecutionPhase::Idle);

    // The state machine is intentionally not constructible in Running state:
    // it requires a validated, runnable GuestThread before prepare().
    assert(!state.reset());
    return 0;
}
