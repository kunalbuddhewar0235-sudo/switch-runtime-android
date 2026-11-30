#include "../app/src/main/cpp/demand_reader.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>

int main() {
    char path[] = "/tmp/switchruntime-demand-read-XXXXXX";
    const int fd = ::mkstemp(path);
    assert(fd >= 0);
    assert(::unlink(path) == 0);

    const std::string payload = "0123456789-demand-read-fixture";
    assert(::write(fd, payload.data(), payload.size()) ==
           static_cast<ssize_t>(payload.size()));

    std::array<char, 7> slice{};
    assert(switchruntime::DemandReader::read_exact(fd, 10, slice.data(), slice.size()));
    assert(std::string(slice.data(), slice.size()) == "-demand");

    std::array<char, 4> start{};
    assert(switchruntime::DemandReader::read_exact(fd, 0, start.data(), start.size()));
    assert(std::string(start.data(), start.size()) == "0123");

    std::array<char, 8> too_far{};
    assert(!switchruntime::DemandReader::read_exact(
        fd, payload.size() - 2, too_far.data(), too_far.size()));
    assert(!switchruntime::DemandReader::read_exact(fd, 0, nullptr, 1));
    assert(!switchruntime::DemandReader::read_exact(
        fd, 0, slice.data(), switchruntime::DemandReader::kMaxSingleRead + 1));
    assert(!switchruntime::DemandReader::read_exact(-1, 0, slice.data(), slice.size()));

    // Positional reads leave the descriptor's sequential file offset unchanged.
    assert(::lseek(fd, 0, SEEK_CUR) == static_cast<off_t>(payload.size()));
    assert(::close(fd) == 0);
    return 0;
}
