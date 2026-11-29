cmake_minimum_required(VERSION 3.20)
project(x87table VERSION 1.0 LANGUAGES CXX)

# x87table: the table of x87 transcendental results for the co-op gate G1a (docs\COOP_PLAN.md, 6.4).
# One console program, x86, static runtime, no dependencies besides kernel32.
#
#   cmake -S tools\cooptest\x87 -B tools\out\coop\ut_x87 -A Win32
#   cmake --build tools\out\coop\ut_x87 --config Release
#   -> tools\out\coop\ut_x87\Release\x87table.exe

# The program runs the same instructions as Game.exe (x87, inline assembler) - 32-bit only.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "x87table must be built as a 32-bit (x86 / Win32) target: add -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# /MT: the partner's PC needs no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(x87table x87table.cpp)

target_compile_definitions(x87table PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    X87TABLE_VERSION="${PROJECT_VERSION}"
)

# /arch:SSE2 + /fp:precise: the arguments are generated with plain IEEE double arithmetic (SSE2), which gives
# the same bits on every processor; the x87 unit is used only by the measured instructions.
target_compile_options(x87table PRIVATE /W4 /utf-8 /arch:SSE2 /fp:precise)
