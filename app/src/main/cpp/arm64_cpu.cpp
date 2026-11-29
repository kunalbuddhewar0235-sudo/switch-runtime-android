#include "arm64_cpu.hpp"
#include <cstdint>

namespace switchruntime {
namespace {
std::int64_t sign_extend(std::uint64_t value, unsigned bits) {
    const std::uint64_t sign = 1ULL << (bits - 1);
    return static_cast<std::int64_t>((value ^ sign) - sign);
}
}
CpuStepResult Arm64Cpu::execute(std::uint32_t insn) {
    const std::uint64_t current_pc = state_.pc;
    state_.pc += 4;

    if (insn == 0xD503201FU) return CpuStepResult::Executed; // NOP

    if ((insn & 0xFFE0001FU) == 0xD4000001U) {
        state_.x[8] = (insn >> 5U) & 0xFFFFU; // SVC immediate for HLE dispatcher
        return CpuStepResult::SupervisorCall;
    }
    if ((insn & 0xFFE0001FU) == 0xD4200000U) return CpuStepResult::Breakpoint;

    if ((insn & 0xFFFFFC1FU) == 0xD65F0000U) {
        const unsigned rn = (insn >> 5U) & 31U;
        state_.pc = rn == 31U ? 0 : state_.x[rn];
        return CpuStepResult::Branch;
    }

    // MOVZ Xd/Wd, #imm16, LSL #(16 * hw)
    if ((insn & 0x7F800000U) == 0x52800000U) {
        const bool is_64 = (insn >> 31U) != 0;
        const unsigned hw = (insn >> 21U) & 3U;
        const unsigned rd = insn & 31U;
        if (!is_64 && hw > 1U) return CpuStepResult::Unsupported;
        const std::uint64_t value = static_cast<std::uint64_t>((insn >> 5U) & 0xFFFFU) << (hw * 16U);
        if (rd != 31U) state_.x[rd] = is_64 ? value : static_cast<std::uint32_t>(value);
        return CpuStepResult::Executed;
    }

    // ADD/SUB (immediate), with optional 12-bit shift.
    if ((insn & 0x1F000000U) == 0x11000000U) {
        const bool is_64 = (insn >> 31U) != 0;
        const bool subtract = ((insn >> 30U) & 1U) != 0;
        const bool set_flags = ((insn >> 29U) & 1U) != 0;
        const unsigned shift = ((insn >> 22U) & 1U) ? 12U : 0U;
        const std::uint64_t immediate = static_cast<std::uint64_t>((insn >> 10U) & 0xFFFU) << shift;
        const unsigned rn = (insn >> 5U) & 31U;
        const unsigned rd = insn & 31U;
        const std::uint64_t left = rn == 31U ? state_.sp : state_.x[rn];
        const std::uint64_t mask = is_64 ? UINT64_MAX : UINT32_MAX;
        const std::uint64_t a = left & mask;
        const std::uint64_t b = immediate & mask;
        const std::uint64_t result = (subtract ? a - b : a + b) & mask;
        if (rd == 31U) {
            if (!set_flags) state_.sp = result; // ADD/SUB writes SP when flags are not set.
        } else {
            state_.x[rd] = result;
        }
        if (set_flags) {
            state_.n = ((result >> (is_64 ? 63U : 31U)) & 1U) != 0;
            state_.z = result == 0;
            if (subtract) {
                state_.c = a >= b;
                state_.v = (((a ^ b) & (a ^ result)) >> (is_64 ? 63U : 31U)) != 0;
            } else {
                state_.c = result < a;
                state_.v = ((~(a ^ b) & (a ^ result)) >> (is_64 ? 63U : 31U)) != 0;
            }
        }
        return CpuStepResult::Executed;
    }

    // Unconditional immediate branch.
    if ((insn & 0xFC000000U) == 0x14000000U) { // B only; BL is deliberately unsupported until LR is modeled.
        const auto displacement = sign_extend(insn & 0x03FFFFFFU, 26) * 4;
        state_.pc = static_cast<std::uint64_t>(static_cast<std::int64_t>(current_pc) + displacement);
        return CpuStepResult::Branch;
    }
    return CpuStepResult::Unsupported;
}
} // namespace switchruntime
