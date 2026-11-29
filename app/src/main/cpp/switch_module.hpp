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
// NSO LZ4 block payloads can be decoded into bounded segment buffers.
struct SwitchModuleImage {
    SwitchModuleInfo info;
    std::array<std::vector<std::uint8_t>, 3> segments;
};

// Parses and materializes each segment. Compressed NSO segments use the
// bounded raw-LZ4 block decoder; uncompressed NSO and NRO segments are copied.
SwitchModuleImage load_switch_module(const std::uint8_t* bytes,
                                     std::size_t size) noexcept;

SwitchModuleInfo inspect_switch_module(const std::uint8_t* bytes,
                                       std::size_t size) noexcept;

} // namespace switchruntime
