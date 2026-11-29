#include "native_abi.hpp"

#include <sstream>
#include <unistd.h>

namespace switchruntime {
std::string query_native_abi() {
    std::ostringstream out;
#if defined(__aarch64__)
    out << "Host ISA: AArch64";
#else
    out << "Host ISA: non-AArch64";
#endif
#if defined(__ANDROID__)
    out << "\nPlatform: Android";
#else
    out << "\nPlatform: non-Android";
#endif
    const long page_size = sysconf(_SC_PAGESIZE);
    out << "\nPointer width: " << (sizeof(void*) * 8) << "-bit"
        << "\nHost page size: " << (page_size > 0 ? page_size : 0) << " bytes"
        << "\nNative guest execution: requires compatible AArch64 code, ABI, mappings, and syscall boundaries";
    return out.str();
}
} // namespace switchruntime
