#include "elf_image.hpp"

#include <elf.h>
#include <algorithm>
#include <cstring>
#include <limits>

namespace switchruntime {
namespace {
template <typename T>
bool read_object(const std::uint8_t* bytes, std::size_t size, std::uint64_t offset, T& out) {
    if (offset > size || sizeof(T) > size - static_cast<std::size_t>(offset)) return false;
    std::memcpy(&out, bytes + offset, sizeof(T));
    return true;
}

bool range_fits(std::uint64_t offset, std::uint64_t length, std::size_t total) {
    return offset <= total && length <= static_cast<std::uint64_t>(total) - offset;
}

bool power_of_two(std::uint64_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}
} // namespace

ElfImageInfo inspect_aarch64_elf(const std::uint8_t* bytes, std::size_t size) {
    ElfImageInfo result;
    const auto fail = [&result](const char* message) {
        result.error = message;
        result.load_segments.clear();
        return result;
    };

    if (bytes == nullptr || size < sizeof(Elf64_Ehdr)) return fail("Input is null or shorter than an ELF64 header");

    Elf64_Ehdr header{};
    if (!read_object(bytes, size, 0, header)) return fail("Unable to read ELF header");
    if (std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0) return fail("Invalid ELF magic");
    if (header.e_ident[EI_CLASS] != ELFCLASS64) return fail("Only ELF64 images are supported");
    if (header.e_ident[EI_DATA] != ELFDATA2LSB) return fail("Only little-endian ELF images are supported");
    if (header.e_ident[EI_VERSION] != EV_CURRENT || header.e_version != EV_CURRENT)
        return fail("Unsupported ELF version");
    if (header.e_machine != EM_AARCH64) return fail("ELF machine is not AArch64");
    if (header.e_type != ET_EXEC && header.e_type != ET_DYN)
        return fail("Only ET_EXEC and ET_DYN images are supported");
    if (header.e_ehsize != sizeof(Elf64_Ehdr)) return fail("Unexpected ELF header size");
    if (header.e_phentsize != sizeof(Elf64_Phdr)) return fail("Unexpected program-header entry size");
    if (header.e_phnum == 0 || header.e_phnum > 1024) return fail("Invalid program-header count");

    const std::uint64_t table_bytes =
        static_cast<std::uint64_t>(header.e_phnum) * sizeof(Elf64_Phdr);
    if (!range_fits(header.e_phoff, table_bytes, size)) return fail("Program-header table is out of bounds");

    result.type = header.e_type;
    result.entry = header.e_entry;
    result.load_bias = header.e_type == ET_DYN ? 0x40000000ULL : 0ULL;

    for (std::uint16_t i = 0; i < header.e_phnum; ++i) {
        Elf64_Phdr phdr{};
        const std::uint64_t offset = header.e_phoff +
            static_cast<std::uint64_t>(i) * sizeof(Elf64_Phdr);
        if (!read_object(bytes, size, offset, phdr)) return fail("Unable to read program header");

        if (phdr.p_type == PT_INTERP) return fail("PT_INTERP dynamic host loader is not supported");
        if (phdr.p_type == PT_DYNAMIC) {
            if (result.has_dynamic_segment) return fail("Multiple PT_DYNAMIC segments are unsupported");
            if (!range_fits(phdr.p_offset, phdr.p_filesz, size)) return fail("Dynamic segment file range is out of bounds");
            result.has_dynamic_segment = true;
            result.dynamic_virtual_address = phdr.p_vaddr;
            result.dynamic_file_size = phdr.p_filesz;
        }
        if (phdr.p_type == PT_TLS) {
            if (result.has_tls_segment) return fail("Multiple PT_TLS segments are unsupported");
            if (phdr.p_filesz > phdr.p_memsz) return fail("TLS file size exceeds TLS memory size");
            if (!range_fits(phdr.p_offset, phdr.p_filesz, size))
                return fail("TLS template file range is out of bounds");
            if (phdr.p_align > 1 && !power_of_two(phdr.p_align))
                return fail("TLS alignment is not a power of two");
            result.has_tls_segment = true;
            result.tls_virtual_address = phdr.p_vaddr;
            result.tls_file_offset = phdr.p_offset;
            result.tls_file_size = phdr.p_filesz;
            result.tls_memory_size = phdr.p_memsz;
            result.tls_alignment = phdr.p_align > 1 ? phdr.p_align : 1;
        }
        if (phdr.p_type != PT_LOAD) continue;

        if (phdr.p_filesz > phdr.p_memsz) return fail("Load segment file size exceeds memory size");
        if (!range_fits(phdr.p_offset, phdr.p_filesz, size)) return fail("Load segment file range is out of bounds");
        if (phdr.p_memsz == 0) continue;
        if ((phdr.p_flags & (PF_W | PF_X)) == (PF_W | PF_X))
            return fail("Writable and executable load segments are rejected");
        if (phdr.p_align > 1 && !power_of_two(phdr.p_align))
            return fail("Load segment alignment is not a power of two");
        if (phdr.p_align > 1 && (phdr.p_vaddr % phdr.p_align) != (phdr.p_offset % phdr.p_align))
            return fail("Load segment address and file offset are incongruent");

        if (phdr.p_vaddr > std::numeric_limits<std::uint64_t>::max() - result.load_bias ||
            phdr.p_memsz > std::numeric_limits<std::uint64_t>::max() - (phdr.p_vaddr + result.load_bias))
            return fail("Load segment address overflows");

        result.load_segments.push_back({
            phdr.p_vaddr, phdr.p_memsz, phdr.p_offset, phdr.p_filesz, phdr.p_align, phdr.p_flags
        });
    }

    if (result.load_segments.empty()) return fail("ELF image contains no non-empty PT_LOAD segments");

    std::sort(result.load_segments.begin(), result.load_segments.end(),
        [](const ElfLoadSegment& a, const ElfLoadSegment& b) {
            return a.virtual_address < b.virtual_address;
        });
    for (std::size_t i = 1; i < result.load_segments.size(); ++i) {
        const auto& previous = result.load_segments[i - 1];
        const auto& current = result.load_segments[i];
        if (previous.memory_size > std::numeric_limits<std::uint64_t>::max() - previous.virtual_address ||
            previous.virtual_address + previous.memory_size > current.virtual_address)
            return fail("Load segments overlap or have overflowing address ranges");
    }

    const bool entry_is_executable = std::any_of(
        result.load_segments.begin(), result.load_segments.end(),
        [&result](const ElfLoadSegment& segment) {
            return (segment.flags & PF_X) != 0 &&
                result.entry >= segment.virtual_address &&
                result.entry - segment.virtual_address < segment.memory_size;
        });
    if (!entry_is_executable) return fail("Entry point is not inside an executable load segment");

    return result;
}
} // namespace switchruntime
