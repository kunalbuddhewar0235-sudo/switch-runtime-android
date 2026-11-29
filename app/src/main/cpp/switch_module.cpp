#include "switch_module.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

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

std::uint64_t read_u64(const std::uint8_t* p) noexcept {
    return static_cast<std::uint64_t>(read_u32(p)) |
           (static_cast<std::uint64_t>(read_u32(p + 4)) << 32);
}

bool range_valid(std::uint64_t offset, std::uint64_t length,
                 std::uint64_t limit) noexcept {
    return offset <= limit && length <= limit - offset;
}

bool ranges_overlap(std::uint64_t a, std::uint64_t as,
                    std::uint64_t b, std::uint64_t bs) noexcept {
    if (as == 0 || bs == 0) return false;
    return a <= b ? (b - a) < as : (a - b) < bs;
}


bool decompress_lz4_block(const std::uint8_t* src, std::size_t src_size,
                          std::uint8_t* dst, std::size_t dst_size) noexcept {
    if ((src == nullptr && src_size != 0) || (dst == nullptr && dst_size != 0))
        return false;
    std::size_t si = 0;
    std::size_t di = 0;
    while (si < src_size) {
        const std::uint8_t token = src[si++];
        std::size_t literal_length = token >> 4;
        if (literal_length == 15) {
            std::uint8_t extension = 255;
            while (extension == 255) {
                if (si >= src_size) return false;
                extension = src[si++];
                if (di > dst_size || extension > dst_size - di ||
                    literal_length > dst_size - di - extension)
                    return false;
                literal_length += extension;
            }
        }
        if (literal_length > src_size - si || literal_length > dst_size - di)
            return false;
        if (literal_length != 0)
            std::memcpy(dst + di, src + si, literal_length);
        si += literal_length;
        di += literal_length;
        if (si == src_size) return di == dst_size;
        if (src_size - si < 2) return false;
        const std::size_t offset = static_cast<std::size_t>(src[si]) |
                                   (static_cast<std::size_t>(src[si + 1]) << 8);
        si += 2;
        if (offset == 0 || offset > di) return false;
        std::size_t match_length = token & 0x0F;
        if (match_length == 15) {
            std::uint8_t extension = 255;
            while (extension == 255) {
                if (si >= src_size) return false;
                extension = src[si++];
                if (di > dst_size || extension > dst_size - di ||
                    match_length > dst_size - di - extension)
                    return false;
                match_length += extension;
            }
        }
        if (di > dst_size || dst_size - di < 4 ||
            match_length > dst_size - di - 4) return false;
        match_length += 4;
        for (std::size_t i = 0; i < match_length; ++i)
            dst[di + i] = dst[di + i - offset];
        di += match_length;
    }
    return di == dst_size;
}

SwitchModuleInfo fail(SwitchModuleInfo result, const char* reason) {
    result.valid = false;
    result.error = reason;
    return result;
}
} // namespace

SwitchModuleInfo inspect_switch_module(const std::uint8_t* bytes,
                                       std::size_t size) {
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
    result.version = read_u32(h + 4);
    result.flags = read_u32(h + 0x0C);
    if (result.version != 0)
        return fail(result, "Unsupported Switch module header version");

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
        // Module name is a file-relative, NUL-terminated byte range.
        const auto name_offset = read_u32(h + 0x1C);
        const auto name_size = read_u32(h + 0x2C);
        if ((name_offset == 0) != (name_size == 0) ||
            (name_size != 0 &&
             (!range_valid(name_offset, name_size, size) ||
              bytes[name_offset + name_size - 1] != 0)))
            return fail(result, "NSO module name range is inconsistent or unterminated");
        // Embedded payload, dynstr and dynsym extents are relative to rodata.
        const auto embedded_offset = read_u32(h + 0x88);
        const auto embedded_size = read_u32(h + 0x8C);
        const auto ro_size = result.segments[1].memory_size;
        if ((embedded_size == 0 && embedded_offset != 0) ||
            (embedded_size != 0 &&
             !range_valid(embedded_offset, embedded_size, ro_size)))
            return fail(result, "NSO embedded payload exceeds rodata bounds");
        // NSO flags bit 0..2 indicate compressed text/ro/data segments.
        // Hash-required and ZBIC images are rejected until those paths exist.
        if ((result.flags & 0xB8U) != 0)
            return fail(result, "NSO hash verification or ZBIC compression flags are unsupported");
    } else {
        result.declared_file_size = read_u32(h + 8);
        for (std::size_t i = 0; i < 3; ++i) {
            const std::size_t base = 0x10 + i * 8;
            result.segments[i] = {
                read_u32(h + base),
                read_u32(h + base + 4),
                read_u32(h + base),
                read_u32(h + base + 4)
            };
        }
        result.bss_size = read_u32(h + 0x28);
        std::memcpy(result.build_id.data(), h + 0x30, result.build_id.size());
        if (result.declared_file_size < header_offset + header_size ||
            result.declared_file_size > size)
            return fail(result, "NRO declared file size is outside supplied bytes");
        // Bit 0 is the supported aligned-header marker. Bit 1 denotes
        // newer compressed NRO content and is intentionally rejected.
        if ((result.flags & ~0x1U) != 0)
            return fail(result, "NRO contains unsupported compression or header flags");
        result.dynstr_offset = read_u32(h + 0x60);
        result.dynstr_size = read_u32(h + 0x64);
        result.dynsym_offset = read_u32(h + 0x68);
        result.dynsym_size = read_u32(h + 0x6C);
        result.has_dynamic_metadata = result.dynstr_size != 0 || result.dynsym_size != 0;
        const auto ro_size = result.segments[1].memory_size;
        if ((result.dynstr_size != 0 &&
             !range_valid(result.dynstr_offset, result.dynstr_size, ro_size)) ||
            (result.dynsym_size != 0 &&
             !range_valid(result.dynsym_offset, result.dynsym_size, ro_size)))
            return fail(result, "NRO dynamic metadata exceeds rodata bounds");
    }

    if (is_nso) {
        result.dynstr_offset = read_u32(h + 0x90);
        result.dynstr_size = read_u32(h + 0x94);
        result.dynsym_offset = read_u32(h + 0x98);
        result.dynsym_size = read_u32(h + 0x9C);
        result.has_dynamic_metadata = result.dynstr_size != 0 || result.dynsym_size != 0;
        const auto ro_size = result.segments[1].memory_size;
        if ((result.dynstr_size != 0 &&
             !range_valid(result.dynstr_offset, result.dynstr_size, ro_size)) ||
            (result.dynsym_size != 0 &&
             !range_valid(result.dynsym_offset, result.dynsym_size, ro_size)))
            return fail(result, "NSO dynamic metadata exceeds rodata bounds");
    }

    const std::uint64_t file_limit = is_nro ? result.declared_file_size : size;
    for (std::size_t i = 0; i < result.segments.size(); ++i) {
        const auto& segment = result.segments[i];
        const bool compressed_nso = is_nso && (result.flags & (1U << i)) != 0;
        if (segment.file_size == 0 || segment.memory_size == 0 ||
            (!compressed_nso && segment.memory_size < segment.file_size))
            return fail(result, "Switch module segment has invalid size");
        if (!range_valid(segment.file_offset, segment.file_size, file_limit))
            return fail(result, "Switch module segment exceeds file bounds");
        if (segment.memory_offset > std::numeric_limits<std::uint64_t>::max() -
                                    segment.memory_size)
            return fail(result, "Switch module memory range overflows");
        if (is_nso && segment.file_offset < kNsoHeaderSize)
            return fail(result, "NSO segment overlaps fixed header");
        if (is_nro && segment.file_offset < header_offset + header_size) {
            // NRO's 0x80-byte start/header structure is embedded at the
            // beginning of its text segment; it is not a separate prefix.
            const bool embedded_text_header = i == 0 &&
                segment.file_offset == 0 && segment.memory_offset == 0 &&
                segment.file_size >= header_offset + header_size;
            if (!embedded_text_header)
                return fail(result, "NRO non-text segment overlaps fixed header");
        }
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
    if (result.bss_size != 0) {
        const auto& data = result.segments[2];
        if (data.memory_offset > std::numeric_limits<std::uint64_t>::max() -
                                     data.memory_size ||
            data.memory_offset + data.memory_size >
                std::numeric_limits<std::uint64_t>::max() - result.bss_size)
            return fail(result, "Module BSS range overflows");
        const auto bss_start = data.memory_offset + data.memory_size;
        for (std::size_t i = 0; i < 2; ++i) {
            if (ranges_overlap(bss_start, result.bss_size,
                               result.segments[i].memory_offset,
                               result.segments[i].memory_size))
                return fail(result, "Module BSS overlaps another segment");
        }
    }

    result.valid = true;
    return result;
}


SwitchModuleImage::~SwitchModuleImage() { release_materialized_segments(); }

SwitchModuleImage::SwitchModuleImage(SwitchModuleImage&& other) noexcept
    : info(std::move(other.info)), segments(std::move(other.segments)),
      ledger_(other.ledger_), staging_bytes_(other.staging_bytes_) {
    other.ledger_ = nullptr;
    other.staging_bytes_ = 0;
}

SwitchModuleImage& SwitchModuleImage::operator=(SwitchModuleImage&& other) noexcept {
    if (this == &other) return *this;
    release_materialized_segments();
    info = std::move(other.info);
    segments = std::move(other.segments);
    ledger_ = other.ledger_;
    staging_bytes_ = other.staging_bytes_;
    other.ledger_ = nullptr;
    other.staging_bytes_ = 0;
    return *this;
}

void SwitchModuleImage::release_materialized_segments() noexcept {
    for (auto& segment : segments) std::vector<std::uint8_t>().swap(segment);
    if (ledger_ != nullptr && staging_bytes_ != 0)
        ledger_->release_runtime(staging_bytes_);
    ledger_ = nullptr;
    staging_bytes_ = 0;
}

SwitchModuleImage load_switch_module(const std::uint8_t* bytes,
                                     std::size_t size,
                                     MemoryLedger& ledger) {
    SwitchModuleImage image;
    image.info = inspect_switch_module(bytes, size);
    if (!image.info.valid) return image;
    std::uint64_t required_bytes = 0;
    for (const auto& segment : image.info.segments) {
        if (segment.memory_size > std::numeric_limits<std::uint64_t>::max() - required_bytes) {
            image.info = fail(std::move(image.info), "Module staging size overflows");
            return image;
        }
        required_bytes += segment.memory_size;
    }
    if (!ledger.reserve_runtime(required_bytes)) {
        image.info = fail(std::move(image.info), "Application memory budget exceeded");
        return image;
    }
    image.ledger_ = &ledger;
    image.staging_bytes_ = required_bytes;
    try {
        for (std::size_t i = 0; i < image.info.segments.size(); ++i) {
            const auto& segment = image.info.segments[i];
            if (segment.memory_size > std::numeric_limits<std::size_t>::max()) {
                image.info = fail(std::move(image.info), "Segment exceeds host address space");
                return image;
            }
            image.segments[i].resize(static_cast<std::size_t>(segment.memory_size), 0);
            const auto* source = bytes + static_cast<std::size_t>(segment.file_offset);
            const bool compressed = image.info.format == SwitchModuleFormat::Nso &&
                                    (image.info.flags & (1U << i)) != 0;
            const bool ok = compressed
                ? decompress_lz4_block(source, static_cast<std::size_t>(segment.file_size),
                                       image.segments[i].data(), image.segments[i].size())
                : (std::memcpy(image.segments[i].data(), source,
                               static_cast<std::size_t>(segment.file_size)), true);
            if (!ok) {
                image.info = fail(std::move(image.info), "NSO LZ4 segment is malformed");
                image.release_materialized_segments();
                return image;
            }
        }
    } catch (const std::bad_alloc&) {
        image.info = fail(std::move(image.info), "Insufficient memory for module segments");
        image.release_materialized_segments();
    }
    return image;
}


SwitchModuleDynamicInfo inspect_switch_module_dynamic(
    const SwitchModuleImage& image) {
    SwitchModuleDynamicInfo out;
    if (!image.info.valid || image.segments[0].size() < 8) {
        out.error = "Module text is unavailable or truncated";
        return out;
    }
    const auto& text = image.info.segments[0];
    const std::uint32_t mod0_delta = read_u32(image.segments[0].data() + 4);
    if (mod0_delta == 0) {
        out.valid = true; // No MOD0 pointer: a module without dynamic metadata.
        return out;
    }
    if (mod0_delta > image.segments[0].size() ||
        image.segments[0].size() - mod0_delta < 0x1C) {
        out.error = "MOD0 pointer is outside text segment";
        return out;
    }
    const auto* mod0 = image.segments[0].data() + mod0_delta;
    if (std::memcmp(mod0, "MOD0", 4) != 0) {
        out.error = "MOD0 magic not found at text-relative pointer";
        return out;
    }
    out.present = true;
    const auto signed_word = [](const std::uint8_t* p) noexcept {
        return static_cast<std::int32_t>(read_u32(p));
    };
    const std::uint64_t base = text.memory_offset + mod0_delta;
    const auto resolve = [base](std::int32_t delta, std::uint64_t& value) noexcept {
        if (delta >= 0) {
            const auto add = static_cast<std::uint64_t>(delta);
            if (base > std::numeric_limits<std::uint64_t>::max() - add) return false;
            value = base + add;
        } else {
            const auto sub = static_cast<std::uint64_t>(-(static_cast<std::int64_t>(delta)));
            if (base < sub) return false;
            value = base - sub;
        }
        return true;
    };
    out.mod0_address = base;
    if (!resolve(signed_word(mod0 + 4), out.dynamic_address) ||
        !resolve(signed_word(mod0 + 8), out.bss_start) ||
        !resolve(signed_word(mod0 + 0xC), out.bss_end) ||
        !resolve(signed_word(mod0 + 0x10), out.eh_frame_start) ||
        !resolve(signed_word(mod0 + 0x14), out.eh_frame_end)) {
        out.error = "MOD0 relative offset overflows image address";
        return out;
    }
    if (image.segments[0].size() - mod0_delta >= 0x34) {
        const bool lny0 = read_u32(mod0 + 0x1C) == 0x30594E4CU;
        const bool lny1 = read_u32(mod0 + 0x28) == 0x31594E4CU;
        out.has_lny0 = lny0;
        out.has_lny1 = lny1;
        if (lny0 != lny1) {
            out.error = "MOD0 has an incomplete LNY0/LNY1 extension pair";
            return out;
        }
        if (lny0) {
            if (!resolve(signed_word(mod0 + 0x20), out.got_start) ||
                !resolve(signed_word(mod0 + 0x24), out.got_end) ||
                !resolve(signed_word(mod0 + 0x2C), out.relro_start) ||
                !resolve(signed_word(mod0 + 0x30), out.relro_end)) {
                out.error = "LNY extension contains overflowing offsets";
                return out;
            }
            const auto& data = image.info.segments[2];
            const std::uint64_t data_end = data.memory_offset + data.memory_size;
            if (out.got_end < out.got_start || out.relro_end < out.relro_start ||
                out.got_start < data.memory_offset || out.got_end > data_end ||
                out.relro_start < data.memory_offset || out.relro_end > data_end ||
                (out.relro_start & 0xFFFU) != 0 ||
                (out.relro_end & 0xFFFU) != 0) {
                out.error = "LNY GOT or RELRO range is outside data or not page-aligned";
                return out;
            }
        }
    }
    const auto& data_segment = image.info.segments[2];
    const std::uint64_t data_end = data_segment.memory_offset + data_segment.memory_size;
    const std::uint64_t bss_limit = data_end + image.info.bss_size;
    if (out.bss_end < out.bss_start || out.eh_frame_end < out.eh_frame_start ||
        (image.info.bss_size == 0 && out.bss_start != out.bss_end) ||
        (image.info.bss_size != 0 && out.bss_start < data_end) ||
        out.bss_end > bss_limit) {
        out.error = "MOD0 BSS or exception range is inconsistent";
        return out;
    }

    const auto locate = [&image](std::uint64_t address, std::size_t length,
                                 const std::uint8_t*& ptr,
                                 std::size_t& available) noexcept {
        for (std::size_t i = 0; i < image.info.segments.size(); ++i) {
            const auto& seg = image.info.segments[i];
            if (address >= seg.memory_offset &&
                address - seg.memory_offset <= seg.memory_size &&
                length <= seg.memory_size - (address - seg.memory_offset)) {
                const auto offset = static_cast<std::size_t>(address - seg.memory_offset);
                ptr = image.segments[i].data() + offset;
                available = static_cast<std::size_t>(seg.memory_size - offset);
                return true;
            }
        }
        return false;
    };
    const std::uint8_t* dynamic = nullptr;
    std::size_t available = 0;
    if (!locate(out.dynamic_address, 16, dynamic, available)) {
        out.error = "MOD0 dynamic table is outside loaded file-backed segments";
        return out;
    }
    bool terminated = false;
    std::size_t dynamic_table_size = 0;
    bool have_rela = false, have_relasz = false, have_relaent = false;
    bool have_relr = false, have_relrsz = false, have_relrent = false;
    bool unsupported_relocation_format = false;
    std::uint64_t rela_entry_size = 0, relr_entry_size = 0;
    const std::size_t entries = std::min<std::size_t>(available / 16, 65536);
    for (std::size_t i = 0; i < entries; ++i) {
        const auto* entry = dynamic + i * 16;
        std::int64_t tag = 0;
        std::uint64_t value = 0;
        std::memcpy(&tag, entry, sizeof(tag));
        std::memcpy(&value, entry + 8, sizeof(value));
        if (tag == 0) {
            terminated = true;
            dynamic_table_size = (i + 1) * 16;
            break;
        }
        switch (tag) {
            case 7:
                if (have_rela) { out.error = "Duplicate DT_RELA entry"; return out; }
                have_rela = true; out.rela_address = value; break;
            case 8:
                if (have_relasz) { out.error = "Duplicate DT_RELASZ entry"; return out; }
                have_relasz = true; out.rela_size = value; break;
            case 9:
                if (have_relaent) { out.error = "Duplicate DT_RELAENT entry"; return out; }
                have_relaent = true; rela_entry_size = value; break;
            case 35:
                if (have_relrsz) { out.error = "Duplicate DT_RELRSZ entry"; return out; }
                have_relrsz = true; out.relr_size = value; break;
            case 36:
                if (have_relr) { out.error = "Duplicate DT_RELR entry"; return out; }
                have_relr = true; out.relr_address = value; break;
            case 37:
                if (have_relrent) { out.error = "Duplicate DT_RELRENT entry"; return out; }
                have_relrent = true; relr_entry_size = value; break;
            case 2: case 17: case 18: case 19: case 20: case 23:
                unsupported_relocation_format |= value != 0;
                break;
            case 22:
                unsupported_relocation_format = true;
                break;
            case 30:
                unsupported_relocation_format |= (value & 4U) != 0;
                break;
            default: break;
        }
    }
    if (!terminated) {
        out.error = "MOD0 dynamic table has no bounded DT_NULL terminator";
        return out;
    }
    if (unsupported_relocation_format) {
        out.error = "Module requests unsupported REL, PLT, or text relocations";
        return out;
    }
    if (have_rela != have_relasz ||
        (have_rela && (out.rela_address == 0 || out.rela_size == 0 ||
                       !have_relaent || rela_entry_size != 24 ||
                       out.rela_size % rela_entry_size != 0)) ||
        (have_relr && (out.relr_address == 0 || out.relr_size == 0 ||
                       !have_relrent || relr_entry_size != 8 ||
                       out.relr_size % relr_entry_size != 0))) {
        out.error = "Dynamic relocation table metadata or entry sizes are inconsistent";
        return out;
    }
    if (out.rela_size > std::numeric_limits<std::size_t>::max() ||
        out.relr_size > std::numeric_limits<std::size_t>::max()) {
        out.error = "Dynamic relocation table exceeds host address space";
        return out;
    }
    constexpr std::uint32_t kAarch64None = 0;
    constexpr std::uint32_t kAarch64Relative = 1027;
    constexpr std::size_t kMaxRelocations = 1U << 20;
    const auto writable_target = [&data_segment, &out](std::uint64_t target) noexcept {
        if ((target & 7U) != 0 || target > std::numeric_limits<std::uint64_t>::max() - 8)
            return false;
        const auto end = target + 8;
        const bool in_data = target >= data_segment.memory_offset &&
            end <= data_segment.memory_offset + data_segment.memory_size;
        const bool in_bss = target >= out.bss_start && end <= out.bss_end &&
            out.bss_end > out.bss_start;
        return in_data || in_bss;
    };
    const std::uint64_t rela_count = out.rela_size / 24;
    const std::uint64_t relr_words = out.relr_size / 8;
    if (rela_count > kMaxRelocations || relr_words > kMaxRelocations ||
        rela_count + relr_words > kMaxRelocations) {
        out.error = "Switch relocation count exceeds safety limit";
        return out;
    }
    try {
        out.relocations.reserve(static_cast<std::size_t>(rela_count + relr_words));
    } catch (const std::bad_alloc&) {
        out.error = "Insufficient memory for relocation metadata";
        return out;
    }
    const auto append_relocation = [&out](const SwitchModuleRelocation& relocation) {
        if (out.relocations.size() >= kMaxRelocations) return false;
        try {
            out.relocations.push_back(relocation);
            return true;
        } catch (const std::bad_alloc&) {
            return false;
        }
    };
    const std::uint8_t* rela_table = nullptr;
    std::size_t rela_available = 0;
    if (out.rela_size != 0 &&
        !locate(out.rela_address, static_cast<std::size_t>(out.rela_size),
                rela_table, rela_available)) {
        out.error = "DT_RELA table exceeds loaded segments";
        return out;
    }
    for (std::size_t i = 0; i < static_cast<std::size_t>(rela_count); ++i) {
        const auto* entry = rela_table + i * 24;
        const std::uint64_t target = read_u64(entry);
        const std::uint64_t info = read_u64(entry + 8);
        const std::uint32_t type = static_cast<std::uint32_t>(info);
        const std::uint32_t symbol = static_cast<std::uint32_t>(info >> 32);
        if (type == kAarch64None) continue;
        if (type != kAarch64Relative || symbol != 0 || !writable_target(target)) {
            out.error = "Unsupported or unsafe AArch64 RELA relocation";
            return out;
        }
        std::int64_t addend = 0;
        std::memcpy(&addend, entry + 16, sizeof(addend));
        if (!append_relocation({target, addend, type, false})) {
            out.error = "Decoded Switch relocation count or memory exceeds safety limit";
            return out;
        }
    }

    const std::uint8_t* relr_table = nullptr;
    std::size_t relr_available = 0;
    if (out.relr_size != 0 &&
        !locate(out.relr_address, static_cast<std::size_t>(out.relr_size),
                relr_table, relr_available)) {
        out.error = "DT_RELR table exceeds loaded segments";
        return out;
    }
    std::uint64_t where = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(relr_words); ++i) {
        const std::uint64_t word = read_u64(relr_table + i * 8);
        if ((word & 1U) == 0) {
            if (!writable_target(word) || word > std::numeric_limits<std::uint64_t>::max() - 8) {
                out.error = "Unsafe direct DT_RELR relocation address";
                return out;
            }
            if (!append_relocation({word, 0, kAarch64Relative, true})) {
                out.error = "Decoded Switch relocation count or memory exceeds safety limit";
                return out;
            }
            where = word + 8;
        } else {
            if (where == 0) {
                out.error = "DT_RELR bitmap appears before a base address";
                return out;
            }
            for (unsigned bit = 1; bit < 64; ++bit) {
                if ((word & (std::uint64_t{1} << bit)) == 0) continue;
                const std::uint64_t delta = static_cast<std::uint64_t>(bit - 1) * 8;
                if (where > std::numeric_limits<std::uint64_t>::max() - delta) {
                    out.error = "DT_RELR bitmap address overflows";
                    return out;
                }
                const auto target = where + delta;
                if (!writable_target(target)) {
                    out.error = "DT_RELR bitmap targets non-writable module memory";
                    return out;
                }
                if (!append_relocation({target, 0, kAarch64Relative, true})) {
                    out.error = "Decoded Switch relocation count or memory exceeds safety limit";
                    return out;
                }
            }
            constexpr std::uint64_t kRelrBitmapSpan = 63U * 8U;
            if (where > std::numeric_limits<std::uint64_t>::max() - kRelrBitmapSpan) {
                out.error = "DT_RELR bitmap cursor overflows";
                return out;
            }
            where += kRelrBitmapSpan;
        }
    }
    const auto overlaps_metadata = [&out, &dynamic_table_size](std::uint64_t target) noexcept {
        return ranges_overlap(target, 8, out.mod0_address, 0x1C) ||
            ranges_overlap(target, 8, out.dynamic_address, dynamic_table_size) ||
            (out.rela_size != 0 &&
             ranges_overlap(target, 8, out.rela_address, out.rela_size)) ||
            (out.relr_size != 0 &&
             ranges_overlap(target, 8, out.relr_address, out.relr_size));
    };
    for (const auto& relocation : out.relocations) {
        if (overlaps_metadata(relocation.target)) {
            out.error = "Switch relocation overlaps module metadata";
            out.relocations.clear();
            return out;
        }
    }
    std::sort(out.relocations.begin(), out.relocations.end(),
              [](const auto& a, const auto& b) { return a.target < b.target; });
    for (std::size_t i = 1; i < out.relocations.size(); ++i) {
        if (out.relocations[i - 1].target == out.relocations[i].target) {
            out.error = "Duplicate Switch relocation target";
            out.relocations.clear();
            return out;
        }
    }
    out.valid = true;
    return out;
}


SwitchModuleMapping::~SwitchModuleMapping() { reset(); }

bool SwitchModuleMapping::active() const noexcept {
    return mapped_[0] || mapped_[1] || mapped_[2];
}

std::uint64_t SwitchModuleMapping::segment_address(std::size_t index) const noexcept {
    return index < addresses_.size() && mapped_[index] ? addresses_[index] : 0;
}

void SwitchModuleMapping::reset() noexcept {
    if (memory_ != nullptr) {
        for (std::size_t i = mapped_.size(); i-- > 0;) {
            if (mapped_[i]) memory_->unmap(addresses_[i]);
        }
    }
    mapped_.fill(false);
    addresses_.fill(0);
    memory_ = nullptr;
    load_bias_ = 0;
}

bool map_switch_module(const SwitchModuleImage& image, GuestMemory& memory,
                       SwitchModuleMapping& mapping, std::uint64_t load_bias) noexcept {
    constexpr std::uint64_t page_size = 4096;
    if (!image.info.valid || mapping.active() || mapping.memory_ != nullptr ||
        (load_bias % page_size) != 0)
        return false;

    // Validate every address and size before reserving any guest memory.
    std::array<std::size_t, 3> mapped_sizes{};
    for (std::size_t i = 0; i < image.info.segments.size(); ++i) {
        const auto& segment = image.info.segments[i];
        const std::uint64_t extra_bss = i == 2 ? image.info.bss_size : 0;
        if (image.segments[i].size() != segment.memory_size ||
            segment.memory_offset % page_size != 0 ||
            segment.memory_size == 0 ||
            segment.memory_size > std::numeric_limits<std::uint64_t>::max() - extra_bss)
            return false;
        const auto mapped_length = segment.memory_size + extra_bss;
        if (mapped_length > std::numeric_limits<std::uint64_t>::max() -
                                (page_size - 1))
            return false;
        const auto rounded = (mapped_length + page_size - 1) & ~(page_size - 1);
        if (rounded > std::numeric_limits<std::size_t>::max() ||
            segment.memory_offset > std::numeric_limits<std::uint64_t>::max() - load_bias)
            return false;
        const auto address = load_bias + segment.memory_offset;
        if (address > std::numeric_limits<std::uint64_t>::max() - rounded)
            return false;
        mapped_sizes[i] = static_cast<std::size_t>(rounded);
        for (std::size_t j = 0; j < i; ++j) {
            const auto prior_address = load_bias + image.info.segments[j].memory_offset;
            const auto prior_size = static_cast<std::uint64_t>(mapped_sizes[j]);
            if (address < prior_address + prior_size &&
                prior_address < address + rounded)
                return false;
        }
    }

    mapping.memory_ = &memory;
    mapping.load_bias_ = load_bias;
    for (std::size_t i = 0; i < image.info.segments.size(); ++i) {
        const auto address = load_bias + image.info.segments[i].memory_offset;
        if (!memory.map(address, mapped_sizes[i],
                        GuestPermission::Read | GuestPermission::Write)) {
            mapping.reset();
            return false;
        }
        mapping.addresses_[i] = address;
        mapping.mapped_[i] = true;
        if (!memory.write(address, image.segments[i].data(), image.segments[i].size())) {
            mapping.reset();
            return false;
        }
    }

    // Apply only the validated, symbol-free AArch64 relative relocations
    // while the new mappings are still writable. Any failure rolls back all
    // three module mappings, so no partially relocated image escapes.
    try {
        const auto dynamic = inspect_switch_module_dynamic(image);
        if (!dynamic.valid) {
            mapping.reset();
            return false;
        }
        if (dynamic.present) {
            for (const auto& relocation : dynamic.relocations) {
                if (relocation.target > std::numeric_limits<std::uint64_t>::max() - load_bias) {
                    mapping.reset();
                    return false;
                }
                const auto target = load_bias + relocation.target;
                std::uint64_t relocated_value = 0;
                if (relocation.implicit_addend) {
                    std::uint64_t original = 0;
                    if (!memory.read(target, &original, sizeof(original)) ||
                        original > std::numeric_limits<std::uint64_t>::max() - load_bias) {
                        mapping.reset();
                        return false;
                    }
                    relocated_value = load_bias + original;
                } else if (relocation.addend >= 0) {
                    const auto addend = static_cast<std::uint64_t>(relocation.addend);
                    if (addend > std::numeric_limits<std::uint64_t>::max() - load_bias) {
                        mapping.reset();
                        return false;
                    }
                    relocated_value = load_bias + addend;
                } else {
                    const auto magnitude = static_cast<std::uint64_t>(
                        -(relocation.addend + 1)) + 1;
                    if (magnitude > load_bias) {
                        mapping.reset();
                        return false;
                    }
                    relocated_value = load_bias - magnitude;
                }
                if (!memory.write(target, &relocated_value, sizeof(relocated_value))) {
                    mapping.reset();
                    return false;
                }
            }
        }
    } catch (const std::bad_alloc&) {
        mapping.reset();
        return false;
    }

    const GuestPermission text_permissions =
        image.info.format == SwitchModuleFormat::Nso && (image.info.flags & (1U << 6)) != 0
            ? GuestPermission::Execute
            : GuestPermission::Read | GuestPermission::Execute;
    const GuestPermission permissions[] = {
        text_permissions,
        GuestPermission::Read,
        GuestPermission::Read | GuestPermission::Write
    };
    for (std::size_t i = 0; i < mapping.mapped_.size(); ++i) {
        if (!memory.protect(mapping.addresses_[i], permissions[i])) {
            mapping.reset();
            return false;
        }
    }
    // Relocations are complete: finalize page-aligned RELRO as read-only.
    try {
        const auto dynamic = inspect_switch_module_dynamic(image);
        if (dynamic.has_lny0 && dynamic.has_lny1) {
            for (std::uint64_t page = dynamic.relro_start;
                 page < dynamic.relro_end; page += page_size) {
                if (page > std::numeric_limits<std::uint64_t>::max() - load_bias ||
                    !memory.protect_page(load_bias + page, GuestPermission::Read)) {
                    mapping.reset();
                    return false;
                }
            }
        }
    } catch (const std::bad_alloc&) {
        mapping.reset();
        return false;
    }
    return true;
}

} // namespace switchruntime
