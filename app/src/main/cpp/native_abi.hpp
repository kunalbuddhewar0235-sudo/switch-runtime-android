#pragma once
#include <string>

namespace switchruntime {
// Reports host properties relevant to deciding whether guest AArch64 code
// can use the native execution path. This does not execute guest code.
std::string query_native_abi();
}
