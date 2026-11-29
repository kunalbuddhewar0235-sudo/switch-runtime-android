#pragma once
#include <array>
#include <cstdint>

namespace switchruntime {
enum class CpuStepResult { Executed, Branch, SupervisorCall, Breakpoint, Unsupported };
struct Arm64State {
    std::array<std::uint64_t, 31> x{};
    std::uint64_t pc = 0;
    std::uint64_t sp = 0;
    bool n = false, z = false, c = false, v = false;
};
class Arm64Cpu final {
public:
    explicit Arm64Cpu(std::uint64_t entry = 0) { state_.pc = entry; }
    Arm64State& state() { return state_; }
    const Arm64State& state() const { return state_; }
    CpuStepResult execute(std::uint32_t instruction);
private:
    Arm64State state_;
};
} // namespace switchruntime
