#include "demand_reader.hpp"

#include <cerrno>
#include <limits>
#include <sys/types.h>
#include <unistd.h>

namespace switchruntime {

bool DemandReader::read_exact(int fd, std::uint64_t offset,
                              void* output, std::size_t size) noexcept {
    if (fd < 0 || (output == nullptr && size != 0) ||
        size > kMaxSingleRead ||
        offset > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max()) ||
        size > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max()) - offset)
        return false;

    auto* destination = static_cast<unsigned char*>(output);
    std::size_t completed = 0;
    while (completed < size) {
        const auto position = static_cast<off_t>(offset + completed);
        const ssize_t count = ::pread(fd, destination + completed,
                                      size - completed, position);
        if (count < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (count == 0) return false; // short file / EOF
        completed += static_cast<std::size_t>(count);
    }
    return true;
}

} // namespace switchruntime
