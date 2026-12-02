#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${TMPDIR:-/tmp}/sn-native-tests"
mkdir -p "$BUILD_DIR"
cd "$ROOT"

CXX="${CXX:-g++}"
COMMON=(-std=c++20 -Wall -Wextra -Werror -pthread)

run_test() {
  local name="$1"
  shift
  "$CXX" "${COMMON[@]}" "$@" -o "$BUILD_DIR/$name"
  "$BUILD_DIR/$name"
  printf 'PASS %s\n' "$name"
}

run_test cpu-backend-test tests/cpu_backend_test.cpp
run_test controller-input-test tests/controller_input_test.cpp
run_test context-abi-test tests/guest_context_abi_test.cpp
run_test guest-execution-status-test tests/guest_execution_status_test.cpp
run_test guest-trap-test tests/guest_trap_test.cpp
run_test gpu-vm-test tests/gpu_vm_test.cpp app/src/main/cpp/gpu_vm.cpp
run_test memory-ledger-test tests/memory_ledger_test.cpp app/src/main/cpp/memory_ledger.cpp
run_test guest-memory-test tests/guest_memory_test.cpp app/src/main/cpp/guest_memory.cpp app/src/main/cpp/memory_ledger.cpp
run_test elf-image-test tests/elf_image_test.cpp app/src/main/cpp/elf_image.cpp
run_test elf-loader-test tests/elf_loader_test.cpp app/src/main/cpp/elf_loader.cpp app/src/main/cpp/elf_image.cpp app/src/main/cpp/guest_memory.cpp app/src/main/cpp/memory_ledger.cpp
run_test elf-relocation-test tests/elf_relocation_test.cpp app/src/main/cpp/elf_loader.cpp app/src/main/cpp/elf_image.cpp app/src/main/cpp/guest_memory.cpp app/src/main/cpp/memory_ledger.cpp
run_test guest-tls-test tests/guest_tls_test.cpp app/src/main/cpp/guest_tls.cpp app/src/main/cpp/memory_ledger.cpp
run_test guest-thread-test tests/guest_thread_test.cpp app/src/main/cpp/guest_thread.cpp app/src/main/cpp/guest_stack.cpp app/src/main/cpp/guest_tls.cpp app/src/main/cpp/guest_tls_mapping.cpp app/src/main/cpp/guest_memory.cpp app/src/main/cpp/memory_ledger.cpp
run_test switch-module-test tests/switch_module_test.cpp app/src/main/cpp/switch_module.cpp app/src/main/cpp/guest_memory.cpp app/src/main/cpp/memory_ledger.cpp

printf 'All SN native tests passed.\n'
