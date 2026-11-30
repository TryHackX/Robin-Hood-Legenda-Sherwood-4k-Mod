cmake_minimum_required(VERSION 3.20)
project(coop_net_test LANGUAGES CXX)

# net_test: the co-op transport (src\coop\coop_net.*) on loopback, without the game - criterion A0.4
# (docs\COOP_PLAN.md 6.2, 7; notes docs\coop\WP-02.md). x86, static runtime, like the DLL.
#
#   cmake -S tools\cooptest\net -B tools\out\coop\ut_net -A Win32
#   cmake --build tools\out\coop\ut_net --config Release
#   tools\out\coop\ut_net\Release\net_test.exe            (results in tools\out\coop\ut_net\)
#
# Everything listens on 127.0.0.1 only (no Windows Firewall prompt).

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "net_test must be built as a 32-bit (x86 / Win32) target: add -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)

add_executable(net_test
    net_test.cpp
    ${SRC_DIR}/coop/coop_net.cpp
)

target_include_directories(net_test PRIVATE ${SRC_DIR}/coop ${SRC_DIR})

target_compile_definitions(net_test PRIVATE
    SHERWOODFIX_COOP=1
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

target_compile_options(net_test PRIVATE /W4 /utf-8 /permissive-)

# ws2_32.dll and bcrypt.dll delay-loaded, as they will be in winmm.dll (docs\COOP_PLAN.md 3.6): the test
# checks that neither is loaded before the first Host() / Join().
target_link_libraries(net_test PRIVATE ws2_32 bcrypt advapi32 delayimp)
target_link_options(net_test PRIVATE /DELAYLOAD:ws2_32.dll /DELAYLOAD:bcrypt.dll)

# coop_attack (WP-21c, criterion A2.5): the hostile client against a laboratory host instance - malformed and hostile
# frames, messages out of order, HELLOs that differ; --exetest: Game.exe's identity (LARGE_ADDRESS_AWARE only vs a code
# byte). The rules come from src\coop\coop_valid.h (the pure part, Coop::ValidProto). Loopback only.
add_executable(coop_attack
    coop_attack.cpp
    ${SRC_DIR}/coop/coop_net.cpp
)
target_include_directories(coop_attack PRIVATE ${SRC_DIR}/coop ${SRC_DIR})
target_compile_definitions(coop_attack PRIVATE SHERWOODFIX_COOP=1 WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(coop_attack PRIVATE /W4 /utf-8 /permissive-)
target_link_libraries(coop_attack PRIVATE ws2_32 bcrypt advapi32 delayimp)
target_link_options(coop_attack PRIVATE /DELAYLOAD:ws2_32.dll /DELAYLOAD:bcrypt.dll)
