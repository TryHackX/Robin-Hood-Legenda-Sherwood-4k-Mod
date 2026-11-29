cmake_minimum_required(VERSION 3.20)
project(coop_lockstep_test LANGUAGES CXX)

# lockstep_test: the co-op lockstep core (src\coop\coop_lockstep.*) against an artificial deterministic
# simulation, without the game, plus one run over the transport (src\coop\coop_net.*) on loopback
# (docs\COOP_PLAN.md 6.2; notes docs\coop\WP-20.md). x86, static runtime, like the DLL.
#
#   cmake -S tools\cooptest\lockstep -B tools\out\coop\ut_lockstep -A Win32
#   cmake --build tools\out\coop\ut_lockstep --config Release
#   tools\out\coop\ut_lockstep\Release\lockstep_test.exe       (results in tools\out\coop\ut_lockstep\)
#
# The transport listens on 127.0.0.1 only (no Windows Firewall prompt).

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "lockstep_test must be built as a 32-bit (x86 / Win32) target: add -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)

# The core on its own first: proves it builds without Winsock / Windows headers and lets dumpbin check it
# for static initialisers.
add_library(coop_lockstep STATIC ${SRC_DIR}/coop/coop_lockstep.cpp)
target_include_directories(coop_lockstep PRIVATE ${SRC_DIR}/coop)
target_compile_definitions(coop_lockstep PRIVATE SHERWOODFIX_COOP=1)
target_compile_options(coop_lockstep PRIVATE /W4 /WX /utf-8 /permissive-)

add_executable(lockstep_test
    lockstep_test.cpp
    ${SRC_DIR}/coop/coop_net.cpp
)

target_include_directories(lockstep_test PRIVATE ${SRC_DIR}/coop ${SRC_DIR})

target_compile_definitions(lockstep_test PRIVATE
    SHERWOODFIX_COOP=1
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

target_compile_options(lockstep_test PRIVATE /W4 /utf-8 /permissive-)

target_link_libraries(lockstep_test PRIVATE coop_lockstep ws2_32 bcrypt advapi32 delayimp)
target_link_options(lockstep_test PRIVATE /DELAYLOAD:ws2_32.dll /DELAYLOAD:bcrypt.dll)
