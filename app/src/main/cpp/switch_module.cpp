#include "switch_module.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace switchruntime {
namespace {
constexpr std::size_t kNsoHeaderSize = 0x100;
constexpr std::size_t kNroHeaderOffset = 0x10;
constexpr std::size_t kNroHeaderSize = 0x70;

std::uint32_t read_u32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

bool range_valid(std::uint64_t offset, std::uint64_t length,
                 std::uint64_t limit) noexcept {
    return offset <= limit && length <= limit - offset;
}

bool ranges_overlap(std::uint64_t a, std::uint64_t as,
                    std::uint64_t b, std::uint64_t bs) noexcept {
    if (as == 0 || bs == 0) return false;
    return a < b + bs && b < a + as;
}

SwitchModuleInfo fail(SwitchModuleInfo result, const char* reason) noexcept {
    result.valid = false;
    result.error = reason;
    return result;
}
} // namespace

SwitchModuleInfo inspect_switch_module(const std::uint8_t* bytes,
                                       std::size_t size) noexcept {
    SwitchModuleInfo result;
    if (bytes == nullptr || size < 4) return fail(result, "Module header is truncated");

    const bool is_nso = std::memcmp(bytes, "NSO0", 4) == 0;
    const bool is_nro = size >= kNroHeaderOffset + 4 &&
        std::memcmp(bytes + kNroHeaderOffset, "NRO0", 4) == 0;
    if (!is_nso && !is_nro) return fail(result, "Unsupported Switch module magic");

    const std::size_t header_offset = is_nso ? 0 : kNroHeaderOffset;
    const std::size_t header_size = is_nso ? kNsoHeaderSize : kNroHeaderSize;
    if (size < header_offset + header_size)
        return fail(result, "Switch module fixed header is truncated");

    const auto* h = bytes + header_offset;
    result.format = is_nso ? SwitchModuleFormat::Nso : SwitchModuleFormat::Nro;
    result.version = is_nso ? read_u32(h + 4) : 0;
    result.flags = is_nso ? read_u32(h + 0x0C) : read_u32(h + 8);

    if (is_nso) {
        result.declared_file_size = size;
        for (std::size_t i = 0; i < 3; ++i) {
            const std::size_t base = 0x10 + i * 0x10;
            const auto decompressed_size = read_u32(h + base + 8);
            const bool compressed = (result.flags & (1U << i)) != 0;
            const auto stored_size = read_u32(h + 0x60 + i * 4);
            result.segments[i] = {
                read_u32(h + base),
                compressed ? stored_size : decompressed_size,
                read_u32(h + base + 4),
                decompressed_size
            };
            if (compressed && stored_size == 0)
                return fail(result, "Compressed NSO segment has zero stored size");
        }
        std::memcpy(result.build_id.data(), h + 0x40, result.build_id.size());
        result.bss_size = read_u32(h + 0x3C);
        // NSO flags bit 0..2 indicate compressed text/ro/data segments.
        if ((result.flags & ~0x7U) != 0)
            return fail(result, "NSO contains unsupported header flags");
    } else {
        result.declared_file_size = read_u32(h + 4);
        for (std::size_t i = 0; i < 3; ++i) {
            const std::size_t base = 0x10 + i * 8;
            result.segments[i] = {
                read_u32(h + base),
                read_u32(h + base + 4),
                read_u32(h + base),
                read_u32(h + base + 4)
            };
        }
        result.bss_size = read_u32(h + 0x38);
        std::memcpy(result.build_id.data(), h + 0x40, result.build_id.size());
        if (result.declared_file_size < header_offset + header_size ||
            result.declared_file_size > size)
            return fail(result, "NRO declared file size is outside supplied bytes");
        if (result.flags != 0)
            return fail(result, "NRO contains unsupported header flags");
    }

    const std::uint64_t file_limit = is_nro ? result.declared_file_size : size;
    for (std::size_t i = 0; i < result.segments.size(); ++i) {
        const auto& segment = result.segments[i];
        if (segment.file_size == 0 || segment.memory_size == 0 ||
            segment.memory_size < segment.file_size)
            return fail(result, "Switch module segment has invalid size");
        if (!range_valid(segment.file_offset, segment.file_size, file_limit))
            return fail(result, "Switch module segment exceeds file bounds");
        if (segment.memory_offset > std::numeric_limits<std::uint64_t>::max() -
                                    segment.memory_size)
            return fail(result, "Switch module memory range overflows");
        if (is_nso && segment.file_offset < kNsoHeaderSize)
            return fail(result, "NSO segment overlaps fixed header");
        if (is_nro && segment.file_offset < header_offset + header_size)
            return fail(result, "NRO segment overlaps fixed header");
        for (std::size_t j = 0; j < i; ++j) {
            const auto& prior = result.segments[j];
            if (ranges_overlap(segment.file_offset, segment.file_size,
                               prior.file_offset, prior.file_size))
                return fail(result, "Switch module file segments overlap");
            if (ranges_overlap(segment.memory_offset, segment.memory_size,
                               prior.memory_offset, prior.memory_size))
                return fail(result, "Switch module memory segments overlap");
        }
    }

    result.valid = true;
    return result;
}

} // namespace switchruntime
