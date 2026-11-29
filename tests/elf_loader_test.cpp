#include "../app/src/main/cpp/elf_loader.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

int main() {
    // Minimal validated image fixture: one RX segment at guest VA 0.
    std::vector<std::uint8_t> bytes(128, 0xA5);
    switchruntime::ElfImageInfo image;
    image.type = 3; // ET_DYN
    image.entry = 0x40;
    image.load_bias = 0x40000000ULL;
    image.load_segments.push_back({0, 4096, 0, bytes.size(), 4096, 5}); // PF_R | PF_X
    image.has_tls_segment = true;
    image.tls_file_offset = 16;
    image.tls_file_size = 4;
    image.tls_memory_size = 16;
    image.tls_alignment = 16;

    switchruntime::MemoryLedger ledger(8192, 4096);
    switchruntime::GuestMemory memory(ledger);
    const auto loaded = switchruntime::load_elf_segments(bytes.data(), bytes.size(), image, memory);
    assert(loaded.loaded);
    assert(loaded.entry_point == 0x40000040ULL);
    assert(loaded.tls_memory_size == 16);
    assert(loaded.tls_alignment == 16);
    assert(loaded.tls_virtual_address == 0);
    assert(loaded.tls_template.size() == 16);
    assert(loaded.tls_template[0] == 0xA5);
    assert(loaded.tls_template[3] == 0xA5);
    assert(loaded.tls_template[4] == 0);
    assert(memory.region_count() == 1);
    assert(ledger.snapshot().guest_used_bytes == 4096);

    std::uint8_t copied = 0;
    assert(memory.read(0x40000000ULL, &copied, 1));
    assert(copied == 0xA5);
    std::uint8_t bss = 1;
    assert(memory.read(0x40000100ULL, &bss, 1));
    assert(bss == 0);
    assert(!memory.write(0x40000000ULL, &copied, 1)); // final RX permissions

    // A budget failure must roll back all mappings and accounting.
    switchruntime::MemoryLedger small_ledger(2048, 1024);
    switchruntime::GuestMemory small_memory(small_ledger);
    const auto failed = switchruntime::load_elf_segments(
        bytes.data(), bytes.size(), image, small_memory);
    assert(!failed.loaded);
    assert(small_memory.region_count() == 0);
    assert(small_ledger.snapshot().guest_used_bytes == 0);

    // Two PT_LOAD segments share the first page. The shared page receives
    // RX (union), while the second page remains read-only and non-executable.
    auto overlapping = image;
    overlapping.load_bias = 0x50000000ULL;
    overlapping.has_tls_segment = false;
    overlapping.load_segments[0].memory_size = 0x800;
    overlapping.load_segments.push_back({0x800, 4096, 0, 16, 4096, 4}); // PF_R
    switchruntime::MemoryLedger overlap_ledger(16384, 8192);
    switchruntime::GuestMemory overlap_memory(overlap_ledger);
    const auto overlap_result = switchruntime::load_elf_segments(
        bytes.data(), bytes.size(), overlapping, overlap_memory);
    assert(overlap_result.loaded);
    assert(overlap_memory.region_count() == 1);
    assert(overlap_ledger.snapshot().guest_used_bytes == 8192);
    std::uint32_t instruction = 0;
    assert(overlap_memory.fetch_u32(0x50000000ULL, instruction));
    assert(!overlap_memory.fetch_u32(0x50001000ULL, instruction));
    assert(overlap_memory.read(0x50001000ULL, &copied, 1));
    assert(!overlap_memory.write(0x50001000ULL, &copied, 1));

    // Permission union must not create a writable+executable page.
    auto wx = overlapping;
    wx.load_bias = 0x60000000ULL;
    wx.load_segments[1].flags = 6; // PF_R | PF_W; shared page would become RWX
    switchruntime::MemoryLedger wx_ledger(16384, 8192);
    switchruntime::GuestMemory wx_memory(wx_ledger);
    const auto wx_result = switchruntime::load_elf_segments(
        bytes.data(), bytes.size(), wx, wx_memory);
    assert(!wx_result.loaded);
    assert(wx_memory.region_count() == 0);
    assert(wx_ledger.snapshot().guest_used_bytes == 0);

    return 0;
}
