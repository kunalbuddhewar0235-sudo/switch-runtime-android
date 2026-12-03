cmake_minimum_required(VERSION 3.22.1)
project(switchruntime LANGUAGES CXX)

# CMake must enable its assembler driver before a .S source can be compiled.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    enable_language(ASM)
endif()

add_library(switchruntime SHARED
    native_bridge.cpp
    memory_ledger.cpp
    guest_memory.cpp
    guest_tls.cpp
    guest_tls_mapping.cpp
    guest_thread.cpp
    guest_worker.cpp
    signal_probe.cpp
    guest_stack.cpp
    native_abi.cpp
    vulkan_backend.cpp
    elf_image.cpp
    elf_loader.cpp
    switch_module.cpp
)

# The first native boundary milestone is an AArch64-only host ABI probe.
# It does not switch stacks, TLS, signals, or enter guest code.
if(ANDROID_ABI STREQUAL "arm64-v8a")
    target_sources(switchruntime PRIVATE aarch64_boundary.S aarch64_signal_boundary.S)
endif()
target_compile_features(switchruntime PRIVATE cxx_std_20)
target_compile_options(switchruntime PRIVATE -Wall -Wextra -Werror -fvisibility=hidden)
target_include_directories(switchruntime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_library(log-lib log)
find_library(vulkan-lib vulkan)
target_link_libraries(switchruntime PRIVATE ${log-lib} ${vulkan-lib})
