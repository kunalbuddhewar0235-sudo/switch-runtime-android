#include "elf_loader.hpp"

#include <elf.h>
#include <algorithm>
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
        result.tls_virtual_address = 0;
        result.error = message;
        return result;
    };

    if (image_bytes == nullptr || image_size == 0) return fail("ELF image bytes are empty");
    if (!image.valid()) return fail("ELF image has not passed validation");

    struct PagePlan { std::uint64_t address; GuestPermission permissions; };
    std::vector<PagePlan> pages;
    try {
        for (const auto& segment : image.load_segments) {
            if (segment.file_size > segment.memory_size ||
                segment.file_offset > image_size ||
                segment.file_size > static_cast<std::uint64_t>(image_size) - segment.file_offset ||
                segment.memory_size == 0 ||
                segment.memory_size > std::numeric_limits<std::size_t>::max())
                return fail("Invalid PT_LOAD file or memory range");
            std::uint64_t start_address = 0, end_address = 0;
            if (!checked_add(segment.virtual_address, image.load_bias, start_address) ||
                !checked_add(start_address, segment.memory_size, end_address) ||
                end_address > std::numeric_limits<std::uint64_t>::max() - kGuestPageSize)
                return fail("Guest segment address overflows");
            const auto first_page = start_address & ~kPageMask;
            const auto page_end = (end_address + kPageMask) & ~kPageMask;
            for (auto page = first_page; page < page_end; page += kGuestPageSize)
                pages.push_back({page, final_permissions(segment.flags)});
        }
        std::sort(pages.begin(), pages.end(),
                  [](const PagePlan& a, const PagePlan& b) { return a.address < b.address; });
        std::size_t output = 0;
        for (const auto& page : pages) {
            if (output != 0 && pages[output - 1].address == page.address) {
                pages[output - 1].permissions =
                    pages[output - 1].permissions | page.permissions;
            } else {
                pages[output++] = page;
            }
        }
        pages.resize(output);
        for (const auto& page : pages) {
            if (has_permission(page.permissions, GuestPermission::Write) &&
                has_permission(page.permissions, GuestPermission::Execute))
                return fail("Shared PT_LOAD page would violate write-xor-execute policy");
        }
        result.mapped_region_bases.reserve(pages.size());
    } catch (const std::bad_alloc&) {
        return fail("Unable to allocate ELF page mapping plan");
    }

    // Map contiguous page runs once; shared PT_LOAD pages are mapped only once.
    for (std::size_t i = 0; i < pages.size();) {
        const std::size_t first = i;
        while (i + 1 < pages.size() &&
               pages[i + 1].address - pages[i].address == kGuestPageSize) ++i;
        const auto region_base = pages[first].address;
        const auto page_count = i - first + 1;
        if (page_count > std::numeric_limits<std::size_t>::max() / kGuestPageSize)
            return fail("Guest mapping run is too large");
        const auto region_size = page_count * static_cast<std::size_t>(kGuestPageSize);
        if (!memory.map(region_base, region_size,
                        GuestPermission::Read | GuestPermission::Write))
            return fail("Unable to map guest pages; memory budget limit or address conflict");
        result.mapped_region_bases.push_back(region_base);
        ++i;
    }

    // Copy file-backed bytes after all mappings exist. Zero-filled backing
    // provides BSS and also preserves bytes from neighboring PT_LOAD ranges.
    for (const auto& segment : image.load_segments) {
        const auto guest_address = segment.virtual_address + image.load_bias;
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
        result.tls_virtual_address = image.tls_virtual_address;
    }

    // Phase 2: apply the supported relocation subset while mappings are RW.
    if (!apply_relative_relocations(image_bytes, image_size, image, memory))
        return fail("Unsupported or malformed dynamic relocation table");

    // Phase 3: each shared page receives the union of all covering PT_LOAD flags.
    for (const auto& page : pages) {
        if (page.permissions == GuestPermission::None ||
            !memory.protect_page(page.address, page.permissions))
            return fail("Unable to apply final guest page permissions");
    }

    if (!checked_add(image.entry, image.load_bias, result.entry_point))
        return fail("Guest entry point overflows");
    result.loaded = true;
    return result;
}

} // namespace switchruntime
