cmake_minimum_required(VERSION 3.22.1)
project(switchruntime LANGUAGES CXX)

# CMake must enable its assembler driver before a .S source can be compiled.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    enable_language(ASM)
endif()

add_library(switchruntime SHARED
    native_bridge.cpp
    demand_reader.cpp
    memory_ledger.cpp
    guest_memory.cpp
    guest_tls.cpp
    guest_tls_mapping.cpp
    guest_thread.cpp
    guest_worker.cpp
    guest_entry_probe.cpp
    guest_signal.cpp
    guest_svc.cpp
    guest_runtime.cpp
    signal_probe.cpp
    guest_stack.cpp
    native_abi.cpp
    vulkan_backend.cpp
    elf_image.cpp
    elf_loader.cpp
    switch_module.cpp
)

# AArch64-only backend: host ABI, cooperative guest entry/resume, signal exit,
# GPR/SIMD/FP capture, and SVC dispatch diagnostics. General module execution
# stays disabled until Switch kernel services and executable translation exist.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    target_sources(switchruntime PRIVATE
        aarch64_boundary.S
        aarch64_signal_boundary.S
        aarch64_guest_entry.S
        aarch64_guest_context.S
        aarch64_guest_signal.S
    )
endif()
target_compile_features(switchruntime PRIVATE cxx_std_20)
target_compile_options(switchruntime PRIVATE -Wall -Wextra -Werror -fvisibility=hidden)
target_include_directories(switchruntime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_library(log-lib log)
find_library(vulkan-lib vulkan)
target_link_libraries(switchruntime PRIVATE ${log-lib} ${vulkan-lib})
