#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "guest_memory.hpp"

namespace switchruntime {

enum class SwitchModuleFormat : std::uint8_t { Nso, Nro };

struct SwitchModuleSegment {
    std::uint64_t file_offset = 0;
    std::uint64_t file_size = 0;
    std::uint64_t memory_offset = 0;
    std::uint64_t memory_size = 0;
};

struct SwitchModuleRelocation {
    std::uint64_t target = 0;
    std::int64_t addend = 0;
    std::uint32_t type = 0;
    bool implicit_addend = false;
};

struct SwitchModuleDynamicInfo {
    bool valid = false;
    bool present = false;
    std::uint64_t mod0_address = 0;
    std::uint64_t dynamic_address = 0;
    std::uint64_t bss_start = 0;
    std::uint64_t bss_end = 0;
    std::uint64_t eh_frame_start = 0;
    std::uint64_t eh_frame_end = 0;
    bool has_lny0 = false;
    bool has_lny1 = false;
    std::uint64_t got_start = 0;
    std::uint64_t got_end = 0;
    std::uint64_t relro_start = 0;
    std::uint64_t relro_end = 0;
    std::uint64_t rela_address = 0;
    std::uint64_t rela_size = 0;
    std::uint64_t relr_address = 0;
    std::uint64_t relr_size = 0;
    std::vector<SwitchModuleRelocation> relocations;
    std::string error;
};

struct SwitchModuleInfo {
    bool valid = false;
    SwitchModuleFormat format = SwitchModuleFormat::Nso;
    std::uint32_t version = 0;
    std::uint32_t flags = 0;
    std::uint64_t declared_file_size = 0;
    std::uint64_t bss_size = 0;
    std::array<SwitchModuleSegment, 3> segments{};
    std::array<std::uint8_t, 32> build_id{};
    std::uint32_t dynstr_offset = 0;
    std::uint32_t dynstr_size = 0;
    std::uint32_t dynsym_offset = 0;
    std::uint32_t dynsym_size = 0;
    bool has_dynamic_metadata = false;
    std::string error;
};

// Validates the fixed NSO0/NRO0 container headers and segment ranges.
// NSO LZ4 block payloads can be decoded into bounded segment buffers.
class SwitchModuleImage final {
public:
    SwitchModuleImage() = default;
    ~SwitchModuleImage();
    SwitchModuleImage(const SwitchModuleImage&) = delete;
    SwitchModuleImage& operator=(const SwitchModuleImage&) = delete;
    SwitchModuleImage(SwitchModuleImage&& other) noexcept;
    SwitchModuleImage& operator=(SwitchModuleImage&& other) noexcept;

    void release_materialized_segments() noexcept;
    std::uint64_t staging_bytes() const noexcept { return staging_bytes_; }

    SwitchModuleInfo info;
    std::array<std::vector<std::uint8_t>, 3> segments;

private:
    friend SwitchModuleImage load_switch_module(const std::uint8_t*, std::size_t,
                                                MemoryLedger&);
    MemoryLedger* ledger_ = nullptr;
    std::uint64_t staging_bytes_ = 0;
};

// Owns the GuestMemory mappings for a materialized module. Destruction rolls
// back every mapped segment and releases its guest-memory ledger reservation.
class SwitchModuleMapping final {
public:
    SwitchModuleMapping() = default;
    ~SwitchModuleMapping();
    SwitchModuleMapping(const SwitchModuleMapping&) = delete;
    SwitchModuleMapping& operator=(const SwitchModuleMapping&) = delete;
    std::uint64_t segment_address(std::size_t index) const noexcept;
    bool active() const noexcept;

private:
    friend bool map_switch_module(const SwitchModuleImage&, GuestMemory&,
                                  SwitchModuleMapping&, std::uint64_t) noexcept;
    void reset() noexcept;
    GuestMemory* memory_ = nullptr;
    std::array<std::uint64_t, 3> addresses_{};
    std::array<bool, 3> mapped_{};
    std::uint64_t load_bias_ = 0;
};

// Maps all three segments transactionally. Guest addresses must be page-aligned;
// temporary RW mappings are populated, then reduced to segment permissions.
bool map_switch_module(const SwitchModuleImage& image, GuestMemory& memory,
                       SwitchModuleMapping& mapping,
                       std::uint64_t load_bias = 0x40000000ULL) noexcept;

// Parses and materializes each segment. Compressed NSO segments use the
// bounded raw-LZ4 block decoder; uncompressed NSO and NRO segments are copied.
SwitchModuleImage load_switch_module(const std::uint8_t* bytes,
                                     std::size_t size,
                                     MemoryLedger& ledger);

SwitchModuleDynamicInfo inspect_switch_module_dynamic(const SwitchModuleImage& image);

SwitchModuleInfo inspect_switch_module(const std::uint8_t* bytes,
                                       std::size_t size);

} // namespace switchruntime
