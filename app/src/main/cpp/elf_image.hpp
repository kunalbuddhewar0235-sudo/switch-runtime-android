#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace switchruntime {

struct ElfLoadSegment {
    std::uint64_t virtual_address = 0;
    std::uint64_t memory_size = 0;
    std::uint64_t file_offset = 0;
    std::uint64_t file_size = 0;
    std::uint64_t alignment = 0;
    std::uint32_t flags = 0;
};

struct ElfImageInfo {
    std::uint16_t type = 0;
    std::uint64_t entry = 0;
    std::uint64_t load_bias = 0;
    bool has_dynamic_segment = false;
    bool has_tls_segment = false;
    std::uint64_t dynamic_virtual_address = 0;
    std::uint64_t dynamic_file_size = 0;
    std::uint64_t tls_virtual_address = 0;
    std::uint64_t tls_file_offset = 0;
    std::uint64_t tls_file_size = 0;
    std::uint64_t tls_memory_size = 0;
    std::uint64_t tls_alignment = 1;
    std::vector<ElfLoadSegment> load_segments;
    std::string error;

    bool valid() const { return error.empty() && !load_segments.empty(); }
};

// Performs bounded ELF64/AArch64 validation only. It does not map or execute code.
ElfImageInfo inspect_aarch64_elf(const std::uint8_t* bytes, std::size_t size);

} // namespace switchruntime
