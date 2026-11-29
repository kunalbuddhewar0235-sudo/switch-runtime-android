#include "../app/src/main/cpp/memory_ledger.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

using switchruntime::MemoryLedger;

int main() {
    constexpr std::uint64_t MiB = 1024ULL * 1024ULL;
    MemoryLedger ledger(5 * MiB, 4 * MiB);

    assert(ledger.reserve_guest(3 * MiB));
    assert(!ledger.reserve_guest(2 * MiB));
    assert(ledger.reserve_runtime(2 * MiB));
    assert(!ledger.reserve_runtime(1));
    auto state = ledger.snapshot();
    assert(state.total_used_bytes == 5 * MiB);
    assert(state.guest_used_bytes == 3 * MiB);

    ledger.release_runtime(2 * MiB);
    ledger.release_guest(3 * MiB);
    state = ledger.snapshot();
    assert(state.total_used_bytes == 0);
    assert(state.guest_used_bytes == 0);

    bool rejected = false;
    try { MemoryLedger invalid(1 * MiB, 2 * MiB); (void)invalid; }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
    return 0;
}
