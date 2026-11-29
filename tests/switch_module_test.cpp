#include "../app/src/main/cpp/switch_module.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "../app/src/main/cpp/guest_memory.hpp"
#include "../app/src/main/cpp/memory_ledger.hpp"
#include <vector>

static void put32(std::vector<std::uint8_t>& b, std::size_t o, std::uint32_t v) {
    b[o] = static_cast<std::uint8_t>(v);
    b[o + 1] = static_cast<std::uint8_t>(v >> 8);
    b[o + 2] = static_cast<std::uint8_t>(v >> 16);
    b[o + 3] = static_cast<std::uint8_t>(v >> 24);
}

static void put64(std::vector<std::uint8_t>& b, std::size_t o, std::uint64_t v) {
    put32(b, o, static_cast<std::uint32_t>(v));
    put32(b, o + 4, static_cast<std::uint32_t>(v >> 32));
}

int main() {
    std::vector<std::uint8_t> nso(0x200, 0);
    std::memcpy(nso.data(), "NSO0", 4);
    put32(nso, 0x10, 0x100);
    put32(nso, 0x14, 0x0000);
    put32(nso, 0x18, 0x20);
    put32(nso, 0x20, 0x120);
    put32(nso, 0x24, 0x1000);
    put32(nso, 0x28, 0x20);
    put32(nso, 0x30, 0x140);
    put32(nso, 0x34, 0x2000);
    put32(nso, 0x38, 0x20);
    put32(nso, 0x3C, 0x1000);
    put32(nso, 0x60, 0x20);
    put32(nso, 0x64, 0x20);
    put32(nso, 0x68, 0x20);
    auto parsed = switchruntime::inspect_switch_module(nso.data(), nso.size());
    assert(parsed.valid);
    assert(parsed.format == switchruntime::SwitchModuleFormat::Nso);
    assert(parsed.segments[2].memory_offset == 0x2000);
    auto future_nso = nso;
    put32(future_nso, 4, 1);
    assert(!switchruntime::inspect_switch_module(future_nso.data(), future_nso.size()).valid);
    auto mod0_nso = nso;
    mod0_nso.resize(0x1180, 0);
    put32(mod0_nso, 0x18, 0x50); // Text contains MOD0 and LNY extension records.
    put32(mod0_nso, 0x20, 0x160);
    put32(mod0_nso, 0x30, 0x180);
    put32(mod0_nso, 0x38, 0x1000);
    put32(mod0_nso, 0x60, 0x50);
    put32(mod0_nso, 0x68, 0x80);
    put32(mod0_nso, 0x104, 0x10);
    std::memcpy(mod0_nso.data() + 0x110, "MOD0", 4);
    put32(mod0_nso, 0x114, 0x1FF0); // .dynamic at guest VA 0x2000
    put32(mod0_nso, 0x118, 0x2FF0); // BSS starts at 0x3000
    put32(mod0_nso, 0x11C, 0x3FF0); // BSS ends at 0x4000
    put32(mod0_nso, 0x12C, 0x30594E4C); // LNY0
    put32(mod0_nso, 0x130, 0x1FF0); // GOT starts at 0x2000
    put32(mod0_nso, 0x134, 0x2020); // GOT ends at 0x2030
    put32(mod0_nso, 0x138, 0x31594E4C); // LNY1
    put32(mod0_nso, 0x13C, 0x1FF0); // RELRO starts at 0x2000
    put32(mod0_nso, 0x140, 0x2FF0); // RELRO ends at 0x3000
    put32(mod0_nso, 0x144, 0x32594E4C); // LNY2
    put32(mod0_nso, 0x148, 1);
    put32(mod0_nso, 0x14C, 0);
    put64(mod0_nso, 0x180, 7);      // DT_RELA
    put64(mod0_nso, 0x188, 0x2040);
    put64(mod0_nso, 0x190, 8);      // DT_RELASZ
    put64(mod0_nso, 0x198, 24);
    put64(mod0_nso, 0x1A0, 9);      // DT_RELAENT
    put64(mod0_nso, 0x1A8, 24);
    put64(mod0_nso, 0x1B0, 0);      // DT_NULL
    put64(mod0_nso, 0x1B8, 0);
    put64(mod0_nso, 0x1C0, 0x2060); // r_offset in writable data
    put64(mod0_nso, 0x1C8, 1027);   // R_AARCH64_RELATIVE, symbol 0
    put64(mod0_nso, 0x1D0, 0x1234); // addend
    switchruntime::MemoryLedger mod_ledger(16 * 4096, 16 * 4096);
    auto mod_image = switchruntime::load_switch_module(
        mod0_nso.data(), mod0_nso.size(), mod_ledger);
    if (!mod_image.info.valid) std::fprintf(stderr, "MOD0 image: %s\\n", mod_image.info.error.c_str());
    assert(mod_image.info.valid);
    auto mod_info = switchruntime::inspect_switch_module_dynamic(mod_image);
    if (!mod_info.valid) std::fprintf(stderr, "MOD0 parser: %s\\n", mod_info.error.c_str());
    assert(mod_info.valid);
    assert(mod_info.mod0_address == 0x10);
    assert(mod_info.dynamic_address == 0x2000);
    assert(mod_info.bss_start == 0x3000 && mod_info.bss_end == 0x4000);
    assert(mod_info.has_lny0 && mod_info.has_lny1);
    assert(mod_info.got_start == 0x2000 && mod_info.got_end == 0x2030);
    assert(mod_info.relro_start == 0x2000 && mod_info.relro_end == 0x3000);
    assert(mod_info.relocations.size() == 1);
    assert(mod_info.relocations[0].target == 0x2060);
    assert(mod_info.relocations[0].type == 1027);
    assert(mod_info.relocations[0].addend == 0x1234);
    assert(!mod_info.relocations[0].implicit_addend);
    {
        switchruntime::GuestMemory relocated_memory(mod_ledger);
        switchruntime::SwitchModuleMapping relocated_mapping;
        constexpr std::uint64_t load_bias = 0x40000000;
        assert(switchruntime::map_switch_module(
            mod_image, relocated_memory, relocated_mapping, load_bias));
        assert(relocated_mapping.segment_address(2) == load_bias + 0x2000);
        assert(!relocated_memory.write(load_bias + 0x2060, "RELRO", 5));
        std::uint64_t relocated_value = 0;
        assert(relocated_memory.read(load_bias + 0x2060,
                                    &relocated_value, sizeof(relocated_value)));
        assert(relocated_value == load_bias + 0x1234);
    }
    assert(mod_ledger.snapshot().guest_used_bytes == 0);
    auto metadata_target_nso = mod0_nso;
    put64(metadata_target_nso, 0x1C0, 0x2000); // Must not overwrite .dynamic.
    auto metadata_target_image = switchruntime::load_switch_module(
        metadata_target_nso.data(), metadata_target_nso.size(), mod_ledger);
    assert(metadata_target_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(metadata_target_image).valid);
    {
        switchruntime::GuestMemory rollback_memory(mod_ledger);
        switchruntime::SwitchModuleMapping rollback_mapping;
        assert(!switchruntime::map_switch_module(
            metadata_target_image, rollback_memory, rollback_mapping, 0x60000000));
        assert(!rollback_mapping.active());
        assert(mod_ledger.snapshot().guest_used_bytes == 0);
    }
    metadata_target_image.release_materialized_segments();

    auto partial_lny = mod0_nso;
    put32(partial_lny, 0x138, 0);
    auto partial_lny_image = switchruntime::load_switch_module(
        partial_lny.data(), partial_lny.size(), mod_ledger);
    assert(partial_lny_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(partial_lny_image).valid);
    partial_lny_image.release_materialized_segments();

    auto bad_relro = mod0_nso;
    put32(bad_relro, 0x140, 0x2FEF);
    auto bad_relro_image = switchruntime::load_switch_module(
        bad_relro.data(), bad_relro.size(), mod_ledger);
    assert(bad_relro_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(bad_relro_image).valid);
    bad_relro_image.release_materialized_segments();

    auto plt_nso = mod0_nso;
    put64(plt_nso, 0x180, 23); // DT_JMPREL: PLT relocation table unsupported.
    put64(plt_nso, 0x188, 0x2040);
    auto plt_image = switchruntime::load_switch_module(
        plt_nso.data(), plt_nso.size(), mod_ledger);
    assert(plt_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(plt_image).valid);
    plt_image.release_materialized_segments();

    auto relr_nso = mod0_nso;
    put64(relr_nso, 0x180, 36); // DT_RELR
    put64(relr_nso, 0x188, 0x2040);
    put64(relr_nso, 0x190, 35); // DT_RELRSZ
    put64(relr_nso, 0x198, 16);
    put64(relr_nso, 0x1A0, 37); // DT_RELRENT
    put64(relr_nso, 0x1A8, 8);
    put64(relr_nso, 0x1B0, 0);  // DT_NULL
    put64(relr_nso, 0x1B8, 0);
    put64(relr_nso, 0x1C0, 0x2060); // Direct RELR address.
    put64(relr_nso, 0x1C8, 1U | (1U << 1) | (1U << 3)); // Bitmap: +0, +16.
    auto relr_image = switchruntime::load_switch_module(
        relr_nso.data(), relr_nso.size(), mod_ledger);
    assert(relr_image.info.valid);
    const auto relr_info = switchruntime::inspect_switch_module_dynamic(relr_image);
    assert(relr_info.valid);
    assert(relr_info.relocations.size() == 3);
    assert(relr_info.relocations[0].target == 0x2060);
    assert(relr_info.relocations[1].target == 0x2068);
    assert(relr_info.relocations[2].target == 0x2078);
    assert(relr_info.relocations[0].implicit_addend);
    put64(relr_nso, 0x1E0, 0x100); // Existing implicit addend at target 0x2060.
    auto relr_image_with_addend = switchruntime::load_switch_module(
        relr_nso.data(), relr_nso.size(), mod_ledger);
    assert(relr_image_with_addend.info.valid);
    {
        switchruntime::GuestMemory relr_memory(mod_ledger);
        switchruntime::SwitchModuleMapping relr_mapping;
        constexpr std::uint64_t load_bias = 0x50000000;
        assert(switchruntime::map_switch_module(
            relr_image_with_addend, relr_memory, relr_mapping, load_bias));
        std::uint64_t value = 0;
        assert(relr_memory.read(load_bias + 0x2060, &value, sizeof(value)));
        assert(value == load_bias + 0x100);
        assert(relr_memory.read(load_bias + 0x2068, &value, sizeof(value)));
        assert(value == load_bias);
        assert(relr_memory.read(load_bias + 0x2078, &value, sizeof(value)));
        assert(value == load_bias);
    }
    assert(mod_ledger.snapshot().guest_used_bytes == 0);
    relr_image_with_addend.release_materialized_segments();
    relr_image.release_materialized_segments();

    auto bad_symbol_nso = mod0_nso;
    put64(bad_symbol_nso, 0x1C8, (std::uint64_t{1} << 32) | 1027U);
    auto bad_symbol_image = switchruntime::load_switch_module(
        bad_symbol_nso.data(), bad_symbol_nso.size(), mod_ledger);
    assert(bad_symbol_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(bad_symbol_image).valid);
    bad_symbol_image.release_materialized_segments();

    auto invalid_mod0 = mod0_nso;
    put32(invalid_mod0, 0x104, 0xFFFFFFF0);
    auto invalid_image = switchruntime::load_switch_module(
        invalid_mod0.data(), invalid_mod0.size(), mod_ledger);
    assert(invalid_image.info.valid);
    assert(!switchruntime::inspect_switch_module_dynamic(invalid_image).valid);
    mod_image.release_materialized_segments();
    invalid_image.release_materialized_segments();
    auto dynamic_nso = nso;
    put32(dynamic_nso, 0x90, 4);
    put32(dynamic_nso, 0x94, 4);
    put32(dynamic_nso, 0x98, 8);
    put32(dynamic_nso, 0x9C, 8);
    auto dynamic_info = switchruntime::inspect_switch_module(dynamic_nso.data(), dynamic_nso.size());
    assert(dynamic_info.valid);
    assert(dynamic_info.has_dynamic_metadata);
    assert(dynamic_info.dynstr_offset == 4 && dynamic_info.dynstr_size == 4);
    assert(dynamic_info.dynsym_offset == 8 && dynamic_info.dynsym_size == 8);
    put32(dynamic_nso, 0x94, 0x100);
    assert(!switchruntime::inspect_switch_module(dynamic_nso.data(), dynamic_nso.size()).valid);

    auto bad_name_nso = nso;
    put32(bad_name_nso, 0x1C, 0x1F0);
    put32(bad_name_nso, 0x2C, 0x20);
    assert(!switchruntime::inspect_switch_module(bad_name_nso.data(), bad_name_nso.size()).valid);
    auto bad_embedded_nso = nso;
    put32(bad_embedded_nso, 0x88, 0x1F0);
    put32(bad_embedded_nso, 0x8C, 0x40);
    assert(!switchruntime::inspect_switch_module(bad_embedded_nso.data(), bad_embedded_nso.size()).valid);
    auto zero_based_embedded_nso = nso;
    put32(zero_based_embedded_nso, 0x88, 0);
    put32(zero_based_embedded_nso, 0x8C, 4);
    assert(switchruntime::inspect_switch_module(
        zero_based_embedded_nso.data(), zero_based_embedded_nso.size()).valid);

    auto hash_flag_nso = nso;
    put32(hash_flag_nso, 0x0C, 1U << 3); // Hash verification is required but not implemented.
    assert(!switchruntime::inspect_switch_module(hash_flag_nso.data(), hash_flag_nso.size()).valid);

    auto bad_nso = nso;
    put32(bad_nso, 0x0C, 1U); // Mark text segment compressed.
    put32(bad_nso, 0x60, 0x1000);
    assert(!switchruntime::inspect_switch_module(bad_nso.data(), bad_nso.size()).valid);

    auto compressed_nso = nso;
    put32(compressed_nso, 0x0C, 1U);
    put32(compressed_nso, 0x60, 0x10);
    auto compressed_info = switchruntime::inspect_switch_module(
        compressed_nso.data(), compressed_nso.size());
    assert(compressed_info.valid);
    assert(compressed_info.segments[0].file_size == 0x10);
    assert(compressed_info.segments[0].memory_size == 0x20);

    auto lz4_nso = nso;
    put32(lz4_nso, 0x0C, 1U);
    put32(lz4_nso, 0x10, 0x100);
    put32(lz4_nso, 0x18, 8);
    put32(lz4_nso, 0x60, 9);
    lz4_nso[0x100] = 0x80; // Eight literal bytes, no match sequence.
    lz4_nso[0x101] = 'T';
    lz4_nso[0x102] = 'E';
    lz4_nso[0x103] = 'S';
    lz4_nso[0x104] = 'T';
    lz4_nso[0x105] = 0;
    lz4_nso[0x106] = 0;
    lz4_nso[0x107] = 0;
    lz4_nso[0x108] = 0;
    switchruntime::MemoryLedger ledger(16 * 4096, 16 * 4096);
    auto loaded_nso = switchruntime::load_switch_module(lz4_nso.data(), lz4_nso.size(), ledger);
    assert(loaded_nso.info.valid);
    assert(loaded_nso.segments[0].size() == 8);
    assert(std::memcmp(loaded_nso.segments[0].data(), "TEST", 4) == 0);

    {
        switchruntime::GuestMemory guest_memory(ledger);
        switchruntime::SwitchModuleMapping mapping;
        constexpr std::uint64_t module_base = 0x40000000ULL;
        assert(switchruntime::map_switch_module(loaded_nso, guest_memory, mapping));
        assert(mapping.active());
        assert(mapping.segment_address(0) == module_base);
        assert(ledger.snapshot().guest_used_bytes == 4 * 4096);
        assert(loaded_nso.staging_bytes() == 72);
        assert(ledger.snapshot().total_used_bytes == 4 * 4096 + 72);
        std::array<std::uint8_t, 8> text_bytes{};
        assert(guest_memory.read(module_base, text_bytes.data(), text_bytes.size()));
        assert(std::memcmp(text_bytes.data(), "TEST", 4) == 0);
        assert(!guest_memory.write(module_base, "FAIL", 4)); // RX text is not writable.
        assert(guest_memory.write(module_base + 0x2000, "DATA", 4));
        std::array<std::uint8_t, 4> bss_bytes{1, 1, 1, 1};
        assert(guest_memory.read(module_base + 0x2020, bss_bytes.data(), bss_bytes.size()));
        assert((bss_bytes == std::array<std::uint8_t, 4>{0, 0, 0, 0}));
        assert(guest_memory.write(module_base + 0x2020, "BSS!", 4));
        assert(!switchruntime::map_switch_module(loaded_nso, guest_memory, mapping));
        loaded_nso.release_materialized_segments();
        assert(loaded_nso.staging_bytes() == 0);
        assert(ledger.snapshot().total_used_bytes == 4 * 4096);
    }
    assert(ledger.snapshot().guest_used_bytes == 0);
    assert(ledger.snapshot().total_used_bytes == 0);

    auto malformed_lz4 = lz4_nso;
    malformed_lz4[0x100] = 0x00;
    malformed_lz4[0x101] = 0x00;
    malformed_lz4[0x102] = 0x00; // Invalid zero/backward offset.
    auto rejected_lz4 = switchruntime::load_switch_module(
        malformed_lz4.data(), malformed_lz4.size(), ledger);
    assert(!rejected_lz4.info.valid);
    assert(rejected_lz4.segments[0].empty());

    std::vector<std::uint8_t> nro(0x200, 0);
    std::memcpy(nro.data() + 0x10, "NRO0", 4);
    put32(nro, 0x14, 0);
    put32(nro, 0x18, static_cast<std::uint32_t>(nro.size()));
    put32(nro, 0x20, 0x000); // NRO text starts at file/image offset zero.
    put32(nro, 0x24, 0x100); // Includes the embedded 0x80-byte NRO header.
    put32(nro, 0x28, 0x100);
    put32(nro, 0x2C, 0x20);
    put32(nro, 0x30, 0x120);
    put32(nro, 0x34, 0x20);
    put32(nro, 0x38, 0x800);
    put32(nro, 0x70, 4); // dynstr offset relative to rodata.
    put32(nro, 0x74, 4);
    put32(nro, 0x78, 8); // dynsym offset relative to rodata.
    put32(nro, 0x7C, 8);
    auto nro_parsed = switchruntime::inspect_switch_module(nro.data(), nro.size());
    assert(nro_parsed.valid);
    assert(nro_parsed.format == switchruntime::SwitchModuleFormat::Nro);
    assert(nro_parsed.segments[0].file_offset == 0);
    assert(nro_parsed.segments[0].memory_size == 0x100);
    assert(nro_parsed.segments[1].file_offset == 0x100);
    assert(nro_parsed.version == 0);
    assert(nro_parsed.bss_size == 0x800);
    assert(nro_parsed.has_dynamic_metadata);
    assert(nro_parsed.dynstr_offset == 4 && nro_parsed.dynstr_size == 4);
    assert(nro_parsed.dynsym_offset == 8 && nro_parsed.dynsym_size == 8);
    auto aligned_nro = nro;
    put32(aligned_nro, 0x1C, 1U); // Supported aligned-header flag.
    assert(switchruntime::inspect_switch_module(aligned_nro.data(), aligned_nro.size()).valid);
    auto compressed_nro = nro;
    put32(compressed_nro, 0x1C, 2U); // Compressed NRO is not implemented.
    assert(!switchruntime::inspect_switch_module(compressed_nro.data(), compressed_nro.size()).valid);
    auto bad_nro_metadata = nro;
    put32(bad_nro_metadata, 0x74, 0x100);
    assert(!switchruntime::inspect_switch_module(bad_nro_metadata.data(), bad_nro_metadata.size()).valid);

    // NRO start stub's +4 word is the image-relative MOD0 offset.
    put32(nro, 4, 0x80);
    std::memcpy(nro.data() + 0x80, "MOD0", 4);
    put32(nro, 0x84, 0x80);  // .dynamic at image VA 0x100.
    put32(nro, 0x88, 0xC0);  // BSS starts at 0x140.
    put32(nro, 0x8C, 0x8C0); // BSS ends at 0x940.
    switchruntime::MemoryLedger nro_ledger(16 * 4096, 16 * 4096);
    auto loaded_nro = switchruntime::load_switch_module(nro.data(), nro.size(), nro_ledger);
    assert(loaded_nro.info.valid);
    auto nro_mod = switchruntime::inspect_switch_module_dynamic(loaded_nro);
    assert(nro_mod.valid);
    assert(nro_mod.mod0_address == 0x80);
    assert(nro_mod.dynamic_address == 0x100);
    loaded_nro.release_materialized_segments();

    auto truncated = nro;
    put32(truncated, 0x18, 0x1000);
    assert(!switchruntime::inspect_switch_module(truncated.data(), truncated.size()).valid);
    assert(!switchruntime::inspect_switch_module(nullptr, 0).valid);

    {
        switchruntime::MemoryLedger constrained_ledger(64, 64);
        auto rejected_budget = switchruntime::load_switch_module(
            lz4_nso.data(), lz4_nso.size(), constrained_ledger);
        assert(!rejected_budget.info.valid);
        assert(rejected_budget.staging_bytes() == 0);
        assert(constrained_ledger.snapshot().total_used_bytes == 0);
    }
    return 0;
}
