#include "../app/src/main/cpp/elf_loader.hpp"

#include <elf.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

int main() {
    std::vector<std::uint8_t> bytes(4096, 0);
    switchruntime::ElfImageInfo image;
    image.type = ET_DYN;
    image.entry = 0x40;
    image.load_bias = 0x40000000ULL;
    image.has_dynamic_segment = true;
    image.dynamic_virtual_address = 0x100;
    image.dynamic_file_size = 4 * sizeof(Elf64_Dyn);
    image.load_segments.push_back({0, 4096, 0, 4096, 4096, PF_R | PF_W});

    Elf64_Dyn dynamic[4]{};
    dynamic[0].d_tag = DT_RELA;
    dynamic[0].d_un.d_ptr = 0x200;
    dynamic[1].d_tag = DT_RELASZ;
    dynamic[1].d_un.d_val = sizeof(Elf64_Rela);
    dynamic[2].d_tag = DT_RELAENT;
    dynamic[2].d_un.d_val = sizeof(Elf64_Rela);
    dynamic[3].d_tag = DT_NULL;
    std::memcpy(bytes.data() + 0x100, dynamic, sizeof(dynamic));

    Elf64_Rela relocation{};
    relocation.r_offset = 0x300;
    relocation.r_info = ELF64_R_INFO(0, R_AARCH64_RELATIVE);
    relocation.r_addend = 0x350;
    std::memcpy(bytes.data() + 0x200, &relocation, sizeof(relocation));

    switchruntime::MemoryLedger ledger(8192, 4096);
    switchruntime::GuestMemory memory(ledger);
    const auto result = switchruntime::load_elf_segments(bytes.data(), bytes.size(), image, memory);
    assert(result.loaded);

    std::uint64_t relocated = 0;
    assert(memory.read(0x40000300ULL, &relocated, sizeof(relocated)));
    assert(relocated == 0x40000350ULL);
    assert(memory.write(0x40000300ULL, &relocated, sizeof(relocated)));

    // A relative relocation must never write into a non-writable PT_LOAD.
    image.load_segments[0].flags = PF_R | PF_X;
    image.load_bias = 0x50000000ULL;
    switchruntime::MemoryLedger rx_ledger(8192, 4096);
    switchruntime::GuestMemory rx_memory(rx_ledger);
    const auto rejected = switchruntime::load_elf_segments(
        bytes.data(), bytes.size(), image, rx_memory);
    assert(!rejected.loaded);
    assert(rx_memory.region_count() == 0);
    assert(rx_ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
