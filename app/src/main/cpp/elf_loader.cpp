#include "elf_loader.hpp"

#include <elf.h>
#include <limits>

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
        result.error = message;
        return result;
    };

    if (image_bytes == nullptr || image_size == 0) return fail("ELF image bytes are empty");
    if (!image.valid()) return fail("ELF image has not passed validation");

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

        // Map non-executable RW memory during initialization, then set final
        // permissions. This prevents writable+executable mappings.
        if (!memory.map(region_base, static_cast<std::size_t>(region_size),
                        GuestPermission::Read | GuestPermission::Write))
            return fail("Unable to map guest segment; overlapping pages or memory budget limit");

        result.mapped_region_bases.push_back(region_base);
        const std::uint64_t offset = guest_address - region_base;
        if (segment.file_size != 0 &&
            !memory.write(guest_address,
                          image_bytes + static_cast<std::size_t>(segment.file_offset),
                          static_cast<std::size_t>(segment.file_size)))
            return fail("Unable to copy file-backed segment");

        if (!memory.protect(region_base, final_permissions(segment.flags)))
            return fail("Unable to apply final guest segment permissions");

        (void)offset;
    }

    if (!checked_add(image.entry, image.load_bias, result.entry_point))
        return fail("Guest entry point overflows");
    result.loaded = true;
    return result;
}

} // namespace switchruntime
