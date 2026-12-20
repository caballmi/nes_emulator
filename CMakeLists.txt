cmake_minimum_required(VERSION 3.20)
project(cpu6502_check LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(cpu6502 STATIC
    include/CPU6502.hpp
    src/CPU6502.cpp
)
target_include_directories(cpu6502 PUBLIC include)

add_executable(cpu_smoke
    tests/cpu_smoke.cpp
)
target_link_libraries(cpu_smoke PRIVATE cpu6502)

add_executable(nestest_trace
    tests/nestest_trace.cpp
)
target_link_libraries(nestest_trace PRIVATE cpu6502)