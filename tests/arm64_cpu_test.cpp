#include "../app/src/main/cpp/arm64_cpu.hpp"
#include <cassert>
#include <cstdint>

int main() {
    switchruntime::Arm64Cpu cpu(0x1000);
    auto& s = cpu.state();
    assert(cpu.execute(0xD2800540U) == switchruntime::CpuStepResult::Executed); // MOVZ X0,#42
    assert(s.x[0] == 42 && s.pc == 0x1004);
    assert(cpu.execute(0x91002001U) == switchruntime::CpuStepResult::Executed); // ADD X1,X0,#8
    assert(s.x[1] == 50 && s.pc == 0x1008);
    assert(cpu.execute(0xD4000041U) == switchruntime::CpuStepResult::SupervisorCall); // SVC #2
    assert(s.x[8] == 2 && s.pc == 0x100C);
    assert(cpu.execute(0x14000002U) == switchruntime::CpuStepResult::Branch); // B +8
    assert(s.pc == 0x1014);
    assert(cpu.execute(0xFFFFFFFFU) == switchruntime::CpuStepResult::Unsupported);
    assert(cpu.execute(0x94000001U) == switchruntime::CpuStepResult::Unsupported); // BL must not be mistaken for B
    s.x[30] = 0x2000;
    assert(cpu.execute(0xD65F03C0U) == switchruntime::CpuStepResult::Branch); // RET X30
    assert(s.pc == 0x2000);
    s.pc = 0x3000;
    assert(cpu.execute(0xD65F03FFU) == switchruntime::CpuStepResult::Branch); // RET XZR -> address zero
    assert(s.pc == 0);
    return 0;
}
