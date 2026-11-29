#pragma once

#include "elf_image.hpp"
#include "guest_memory.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace switchruntime {

struct GuestLoadResult {
    bool loaded = false;
    std::uint64_t entry_point = 0;
    std::vector<std::uint64_t> mapped_region_bases;
    std::vector<std::uint8_t> tls_template;
    std::uint64_t tls_memory_size = 0;
    std::uint64_t tls_alignment = 1;
    std::uint64_t tls_virtual_address = 0;
    std::string error;
};

// Maps already-validated ELF PT_LOAD segments into guest memory.
// Copies each file-backed segment in one bulk write; zero-filled vector backing
// supplies BSS. Final permissions are applied only after initialization.
// This does not resolve dynamic relocations, create TLS, or execute guest code.
GuestLoadResult load_elf_segments(
    const std::uint8_t* image_bytes,
    std::size_t image_size,
    const ElfImageInfo& image,
    GuestMemory& memory);

} // namespace switchruntime
