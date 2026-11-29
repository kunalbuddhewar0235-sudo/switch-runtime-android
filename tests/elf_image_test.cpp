#include "../app/src/main/cpp/elf_image.hpp"

#include <elf.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

static std::vector<std::uint8_t> make_valid_elf() {
    std::vector<std::uint8_t> bytes(sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr), 0);
    Elf64_Ehdr header{};
    std::memcpy(header.e_ident, ELFMAG, SELFMAG);
    header.e_ident[EI_CLASS] = ELFCLASS64;
    header.e_ident[EI_DATA] = ELFDATA2LSB;
    header.e_ident[EI_VERSION] = EV_CURRENT;
    header.e_type = ET_DYN;
    header.e_machine = EM_AARCH64;
    header.e_version = EV_CURRENT;
    header.e_entry = 0x1000;
    header.e_phoff = sizeof(Elf64_Ehdr);
    header.e_ehsize = sizeof(Elf64_Ehdr);
    header.e_phentsize = sizeof(Elf64_Phdr);
    header.e_phnum = 1;
    std::memcpy(bytes.data(), &header, sizeof(header));

    Elf64_Phdr phdr{};
    phdr.p_type = PT_LOAD;
    phdr.p_flags = PF_R | PF_X;
    phdr.p_offset = 0;
    phdr.p_vaddr = 0;
    phdr.p_filesz = bytes.size();
    phdr.p_memsz = 4096;
    phdr.p_align = 4096;
    std::memcpy(bytes.data() + sizeof(header), &phdr, sizeof(phdr));
    return bytes;
}

int main() {
    auto bytes = make_valid_elf();
    const auto valid = switchruntime::inspect_aarch64_elf(bytes.data(), bytes.size());
    assert(valid.valid());
    assert(valid.type == ET_DYN);
    assert(valid.load_bias == 0x40000000ULL);
    assert(valid.load_segments.size() == 1);

    auto wrong_machine = bytes;
    Elf64_Ehdr header{};
    std::memcpy(&header, wrong_machine.data(), sizeof(header));
    header.e_machine = EM_X86_64;
    std::memcpy(wrong_machine.data(), &header, sizeof(header));
    assert(!switchruntime::inspect_aarch64_elf(wrong_machine.data(), wrong_machine.size()).valid());

    auto truncated = bytes;
    truncated.resize(sizeof(Elf64_Ehdr));
    assert(!switchruntime::inspect_aarch64_elf(truncated.data(), truncated.size()).valid());

    auto writable_executable = bytes;
    Elf64_Phdr phdr{};
    std::memcpy(&phdr, writable_executable.data() + sizeof(Elf64_Ehdr), sizeof(phdr));
    phdr.p_flags = PF_R | PF_W | PF_X;
    std::memcpy(writable_executable.data() + sizeof(Elf64_Ehdr), &phdr, sizeof(phdr));
    assert(!switchruntime::inspect_aarch64_elf(writable_executable.data(), writable_executable.size()).valid());

    return 0;
}
