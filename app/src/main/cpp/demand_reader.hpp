#pragma once

#include <cstddef>
#include <cstdint>

namespace switchruntime {

// Stateless positional reader. It owns no descriptor, buffer, prefetch queue,
// or cache. The caller owns the descriptor and output buffer.
class DemandReader final {
public:
    static constexpr std::size_t kMaxSingleRead = 1024U * 1024U;

    // Reads exactly size bytes at offset. Returns false on invalid arguments,
    // EOF, or I/O error. EINTR is retried. Concurrent calls do not share a
    // mutable file position because pread() is used.
    static bool read_exact(int fd, std::uint64_t offset,
                           void* output, std::size_t size) noexcept;
};

} // namespace switchruntime
