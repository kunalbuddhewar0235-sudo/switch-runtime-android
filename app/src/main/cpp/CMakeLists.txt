cmake_minimum_required(VERSION 3.22.1)
project(switchruntime LANGUAGES CXX)

add_library(switchruntime SHARED
    native_bridge.cpp
    memory_ledger.cpp
    guest_memory.cpp
    guest_tls.cpp
    guest_tls_mapping.cpp
    guest_thread.cpp
    guest_stack.cpp
    native_abi.cpp
    cpu_engine.cpp
    vulkan_backend.cpp
    elf_image.cpp
    elf_loader.cpp
    switch_module.cpp
)
target_compile_features(switchruntime PRIVATE cxx_std_20)
target_compile_options(switchruntime PRIVATE -Wall -Wextra -Werror -fvisibility=hidden)
target_include_directories(switchruntime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_library(log-lib log)
find_library(vulkan-lib vulkan)
target_link_libraries(switchruntime PRIVATE ${log-lib} ${vulkan-lib})
