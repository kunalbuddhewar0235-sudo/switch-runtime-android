#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace switchruntime {

enum class SwitchModuleFormat : std::uint8_t { Nso, Nro };

struct SwitchModuleSegment {
    std::uint64_t file_offset = 0;
    std::uint64_t file_size = 0;
    std::uint64_t memory_offset = 0;
    std::uint64_t memory_size = 0;
};

struct SwitchModuleInfo {
    bool valid = false;
    SwitchModuleFormat format = SwitchModuleFormat::Nso;
    std::uint32_t version = 0;
    std::uint32_t flags = 0;
    std::uint64_t declared_file_size = 0;
    std::uint64_t bss_size = 0;
    std::array<SwitchModuleSegment, 3> segments{};
    std::array<std::uint8_t, 32> build_id{};
    std::string error;
};

// Validates the fixed NSO0/NRO0 container headers and segment ranges.
// Compressed NSO payloads are identified but not decompressed here.
SwitchModuleInfo inspect_switch_module(const std::uint8_t* bytes,
                                       std::size_t size) noexcept;

} // namespace switchruntime
