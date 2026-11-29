cmake_minimum_required(VERSION 3.22.1)
project(switchruntime LANGUAGES CXX)

add_library(switchruntime SHARED
    native_bridge.cpp
    memory_ledger.cpp
    guest_memory.cpp
    arm64_cpu.cpp
)
target_compile_features(switchruntime PRIVATE cxx_std_20)
target_compile_options(switchruntime PRIVATE -Wall -Wextra -Werror -fvisibility=hidden)
target_include_directories(switchruntime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_library(log-lib log)
target_link_libraries(switchruntime PRIVATE ${log-lib})
