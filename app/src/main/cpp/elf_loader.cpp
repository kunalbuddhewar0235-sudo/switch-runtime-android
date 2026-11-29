#include "elf_loader.hpp"

#include <elf.h>
#include <cstring>
#include <limits>
#include <vector>
#include <utility>
#include <new>

namespace switchruntime {
namespace {
constexpr std::uint64_t kGuestPageSize = 4096;
constexpr std::uint64_t kPageMask = kGuestPageSize - 1;

bool checked_add(std::uint64_t a, std::uint64_t b, std::uint64_t& out) {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
    out = a + b;
    return true;
}

GuestPermission final_permissions(std::uint32_t flags) {
    GuestPermission permissions = GuestPermission::None;
    if ((flags & PF_R) != 0) permissions = permissions | GuestPermission::Read;
    if ((flags & PF_W) != 0) permissions = permissions | GuestPermission::Write;
    if ((flags & PF_X) != 0) permissions = permissions | GuestPermission::Execute;
    return permissions;
}

bool virtual_to_file_offset(const ElfImageInfo& image, std::uint64_t address,
                            std::uint64_t length, std::uint64_t& offset) {
    for (const auto& segment : image.load_segments) {
        if (address < segment.virtual_address) continue;
        const std::uint64_t delta = address - segment.virtual_address;
        if (delta <= segment.file_size && length <= segment.file_size - delta) {
            return checked_add(segment.file_offset, delta, offset);
        }
    }
    return false;
}

bool relocation_target_is_writable(const ElfImageInfo& image, std::uint64_t address,
                                    std::size_t width) {
    for (const auto& segment : image.load_segments) {
        if ((segment.flags & PF_W) == 0 || address < segment.virtual_address) continue;
        const auto offset = address - segment.virtual_address;
        if (offset <= segment.memory_size && width <= segment.memory_size - offset) return true;
    }
    return false;
}

bool apply_relative_relocations(const std::uint8_t* bytes, std::size_t image_size,
                                const ElfImageInfo& image, GuestMemory& memory) {
    if (!image.has_dynamic_segment) return true;
    if (image.dynamic_file_size == 0 ||
        image.dynamic_file_size % sizeof(Elf64_Dyn) != 0) return false;

    std::uint64_t dynamic_offset = 0;
    if (!virtual_to_file_offset(image, image.dynamic_virtual_address,
                                image.dynamic_file_size, dynamic_offset) ||
        dynamic_offset > image_size ||
        image.dynamic_file_size > image_size - dynamic_offset) return false;

    std::uint64_t rela_address = 0;
    std::uint64_t rela_size = 0;
    std::uint64_t rela_entry_size = sizeof(Elf64_Rela);
    bool terminated = false;

    const auto count = image.dynamic_file_size / sizeof(Elf64_Dyn);
    for (std::uint64_t i = 0; i < count; ++i) {
        Elf64_Dyn item{};
        const auto offset = dynamic_offset + i * sizeof(Elf64_Dyn);
        std::memcpy(&item, bytes + static_cast<std::size_t>(offset), sizeof(item));
        if (item.d_tag == DT_NULL) { terminated = true; break; }
        switch (item.d_tag) {
            case DT_RELA: rela_address = item.d_un.d_ptr; break;
            case DT_RELASZ: rela_size = item.d_un.d_val; break;
            case DT_RELAENT: rela_entry_size = item.d_un.d_val; break;
            case DT_REL:
            case DT_RELSZ:
            case DT_RELENT:
            case DT_JMPREL:
            case DT_PLTRELSZ:
                // REL and PLT relocations need symbol/ABI resolution and are
                // intentionally rejected rather than silently misapplied.
                return false;
            default: break;
        }
    }
    if (!terminated) return false;
    if (rela_size == 0) return true;
    if (rela_entry_size != sizeof(Elf64_Rela) || rela_size % sizeof(Elf64_Rela) != 0)
        return false;

    std::uint64_t rela_offset = 0;
    if (!virtual_to_file_offset(image, rela_address, rela_size, rela_offset) ||
        rela_offset > image_size || rela_size > image_size - rela_offset) return false;

    const std::uint64_t relocation_count = rela_size / sizeof(Elf64_Rela);
    for (std::uint64_t i = 0; i < relocation_count; ++i) {
        Elf64_Rela relocation{};
        const auto offset = rela_offset + i * sizeof(Elf64_Rela);
        std::memcpy(&relocation, bytes + static_cast<std::size_t>(offset), sizeof(relocation));
        const auto type = ELF64_R_TYPE(relocation.r_info);
        if (type == R_AARCH64_NONE) continue;
        if (type != R_AARCH64_RELATIVE || ELF64_R_SYM(relocation.r_info) != 0)
            return false;

        if ((relocation.r_offset & (alignof(std::uint64_t) - 1)) != 0 ||
            !relocation_target_is_writable(image, relocation.r_offset, sizeof(std::uint64_t)))
            return false;
        std::uint64_t target = 0;
        if (!checked_add(relocation.r_offset, image.load_bias, target)) return false;
        std::uint64_t value = 0;
        if (relocation.r_addend >= 0) {
            if (!checked_add(image.load_bias, static_cast<std::uint64_t>(relocation.r_addend), value))
                return false;
        } else {
            const auto magnitude = static_cast<std::uint64_t>(-(relocation.r_addend + 1)) + 1;
            if (magnitude > image.load_bias) return false;
            value = image.load_bias - magnitude;
        }
        if (!memory.write(target, &value, sizeof(value))) return false;
    }
    return true;
}
} // namespace

GuestLoadResult load_elf_segments(
    const std::uint8_t* image_bytes,
    std::size_t image_size,
    const ElfImageInfo& image,
    GuestMemory& memory) {
    GuestLoadResult result;
    const auto fail = [&result, &memory](const char* message) {
        for (auto it = result.mapped_region_bases.rbegin();
             it != result.mapped_region_bases.rend(); ++it) {
            memory.unmap(*it);
        }
        result.mapped_region_bases.clear();
        result.entry_point = 0;
        result.tls_template.clear();
        result.tls_memory_size = 0;
        result.tls_alignment = 1;
        result.error = message;
        return result;
    };

    if (image_bytes == nullptr || image_size == 0) return fail("ELF image bytes are empty");
    if (!image.valid()) return fail("ELF image has not passed validation");

    // Preflight every segment before allocating anything. The current
    // GuestMemory permission model is region-wide, so page-overlapping
    // PT_LOAD segments cannot yet be represented safely and are rejected.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> page_ranges;
    page_ranges.reserve(image.load_segments.size());
    for (const auto& segment : image.load_segments) {
        if (segment.file_size > segment.memory_size ||
            segment.file_offset > image_size ||
            segment.file_size > static_cast<std::uint64_t>(image_size) - segment.file_offset ||
            segment.memory_size == 0 ||
            segment.memory_size > std::numeric_limits<std::size_t>::max())
            return fail("Invalid PT_LOAD file or memory range");
        std::uint64_t start = 0, end = 0;
        if (!checked_add(segment.virtual_address, image.load_bias, start) ||
            !checked_add(start, segment.memory_size, end) ||
            end > std::numeric_limits<std::uint64_t>::max() - kPageMask)
            return fail("Guest segment address overflows");
        const auto page_start = start & ~kPageMask;
        const auto page_end = (end + kPageMask) & ~kPageMask;
        for (const auto& existing : page_ranges) {
            if (page_start < existing.second && existing.first < page_end)
                return fail("PT_LOAD page ranges overlap; safe per-page permissions are not available yet");
        }
        page_ranges.emplace_back(page_start, page_end);
    }

    // Phase 1: map and initialize all prevalidated PT_LOAD ranges as RW/NX.
    for (const auto& segment : image.load_segments) {
        if (segment.file_size > segment.memory_size ||
            segment.file_offset > image_size ||
            segment.file_size > static_cast<std::uint64_t>(image_size) - segment.file_offset)
            return fail("Segment file range is outside the supplied image");
        if (segment.memory_size == 0 ||
            segment.memory_size > std::numeric_limits<std::size_t>::max())
            return fail("Segment memory size is unsupported on this host");

        std::uint64_t guest_address = 0;
        std::uint64_t segment_end = 0;
        if (!checked_add(segment.virtual_address, image.load_bias, guest_address) ||
            !checked_add(guest_address, segment.memory_size, segment_end))
            return fail("Guest segment address overflows");

        const std::uint64_t region_base = guest_address & ~kPageMask;
        if (segment_end > std::numeric_limits<std::uint64_t>::max() - kPageMask)
            return fail("Guest segment page range overflows");
        const std::uint64_t region_end = (segment_end + kPageMask) & ~kPageMask;
        const std::uint64_t region_size = region_end - region_base;
        if (region_size == 0 || region_size > std::numeric_limits<std::size_t>::max())
            return fail("Guest segment mapping size is unsupported");

        if (!memory.map(region_base, static_cast<std::size_t>(region_size),
                        GuestPermission::Read | GuestPermission::Write))
            return fail("Unable to map guest segment; overlapping pages or memory budget limit");

        result.mapped_region_bases.push_back(region_base);
        if (segment.file_size != 0 &&
            !memory.write(guest_address,
                          image_bytes + static_cast<std::size_t>(segment.file_offset),
                          static_cast<std::size_t>(segment.file_size)))
            return fail("Unable to copy file-backed segment");
    }

    // Build a reusable TLS initialization template. Each guest thread will
    // need its own aligned block later; this does not modify Android TPIDR_EL0.
    if (image.has_tls_segment) {
        if (image.tls_file_size > image.tls_memory_size ||
            image.tls_file_offset > image_size ||
            image.tls_file_size > static_cast<std::uint64_t>(image_size) - image.tls_file_offset ||
            image.tls_memory_size > std::numeric_limits<std::size_t>::max())
            return fail("TLS template range or size is invalid");
        try {
            result.tls_template.assign(static_cast<std::size_t>(image.tls_memory_size), 0);
        } catch (const std::bad_alloc&) {
            return fail("Unable to allocate TLS initialization template");
        }
        if (image.tls_file_size != 0) {
            std::memcpy(result.tls_template.data(),
                        image_bytes + static_cast<std::size_t>(image.tls_file_offset),
                        static_cast<std::size_t>(image.tls_file_size));
        }
        result.tls_memory_size = image.tls_memory_size;
        result.tls_alignment = image.tls_alignment > 1 ? image.tls_alignment : 1;
    }

    // Phase 2: apply the supported relocation subset while mappings are RW.
    if (!apply_relative_relocations(image_bytes, image_size, image, memory))
        return fail("Unsupported or malformed dynamic relocation table");

    // Phase 3: apply final permissions only after all writes are complete.
    for (std::size_t i = 0; i < image.load_segments.size(); ++i) {
        const auto& segment = image.load_segments[i];
        const auto region_base = (segment.virtual_address + image.load_bias) & ~kPageMask;
        if (!memory.protect(region_base, final_permissions(segment.flags)))
            return fail("Unable to apply final guest segment permissions");
    }

    if (!checked_add(image.entry, image.load_bias, result.entry_point))
        return fail("Guest entry point overflows");
    result.loaded = true;
    return result;
}

} // namespace switchruntime
