#include "../app/src/main/cpp/aarch64_host_boundary.hpp"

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
    return 0;
}
