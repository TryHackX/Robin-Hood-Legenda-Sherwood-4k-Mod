cmake_minimum_required(VERSION 3.20)
project(SherwoodEngineFix VERSION 1.4.3 LANGUAGES C CXX)

# Enforce 32-bit (x86) architecture
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "SherwoodEngineFix must be compiled as a 32-bit (x86 / Win32) target!")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The C/C++ runtime linked in (/MT), MinHook included: winmm.dll needs no Visual C++ redistributable on the
# player's PC (2026-11-16: with /MD it imported MSVCP140.dll and VCRUNTIME140.dll - without the 32-bit
# redistributable Windows refuses the DLL and the game does not start at all).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Co-op (lockstep, docs\COOP_PLAN.md D2 and section 3.8): its code goes into the DLL only with this option - without
# it src\coop\coop.h is a set of inline stubs and no co-op code is built. Since 1.4.0 (2026-12-06, the user's decision)
# the public release is built WITH it: co-op still runs only with [Coop] Enabled=1 (the F10 page KOOPERACJA or the INI);
# with Enabled=0 no co-op hook is installed at all (coop.cpp Install). The laboratory builds in tools\out\coop\build (ON)
# and tools\out\coop\build_off (OFF, configured with -DSHERWOODFIX_COOP=OFF). The transport coop_net (WP-02) is in since
# WP-21b: ws2_32.dll and bcrypt.dll are delay-loaded (Winsock starts only when a session starts; nothing of it in OFF).
option(SHERWOODFIX_COOP "Build the co-op (lockstep) code into winmm.dll" ON)

include(FetchContent)

# Fetch MinHook for x86 API & memory function hooking
FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.4
)
FetchContent_MakeAvailable(minhook)

add_library(winmm SHARED
    dllmain.cpp
    proxy_winmm.cpp
    proxy_winmm.def
    config.cpp
    lang.cpp
    logger.cpp
    pattern.cpp
    window_manager.cpp
    render_ddraw.cpp
    timing.cpp
    widescreen_patch.cpp
    cpu_optimizer.cpp
    memory_opt.cpp
    audio_fix.cpp
    diag.cpp
    input_fix.cpp
    motion_smooth.cpp
    watchdog.cpp
    test_harness.cpp
    coop_probe.cpp
    ui_scale.cpp
    settings_menu.cpp
    mod_keys.cpp
    key_dialog.cpp
    save_thumbs.cpp
    view_zoom.cpp
    world_guard.cpp
    ddm/ddm.cpp
    ddm/ddm_blit.cpp
    ddm/ddm_hd.cpp
    ddm/ddm_hd_font.cpp
    ddm/ddm_hd_patch.cpp
    ddm/ddm_hd_sprites.cpp
    ddm/ddm_hd_menu.cpp
    ddm/ddm_present.cpp
    winmm.rc
)

target_include_directories(winmm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${minhook_SOURCE_DIR}/include
)

target_link_libraries(winmm PRIVATE
    minhook
    user32
    gdi32
    ole32
    d3d11
    dxgi
    d3dcompiler
    dxguid
)

target_compile_definitions(winmm PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    SHERWOODFIX_VERSION="${PROJECT_VERSION}"
)

if(SHERWOODFIX_COOP)
    target_sources(winmm PRIVATE
        coop/coop.cpp
        coop/coop_tick.cpp
        coop/coop_cmd.cpp
        coop/coop_test.cpp
        coop/coop_det.cpp
        coop/coop_hash.cpp
        coop/coop_trap.cpp
        coop/coop_view.cpp
        coop/coop_lock.cpp
        coop/coop_cam.cpp
        coop/coop_barrier.cpp
        coop/coop_contest.cpp
        coop/coop_sync.cpp
        coop/coop_saveroot.cpp
        coop/coop_lockstep.cpp
        coop/coop_session.cpp
        coop/coop_lan.cpp
        coop/coop_marks.cpp
        coop/coop_ui.cpp
        coop/coop_modal.cpp
        coop/coop_flow.cpp
        coop/coop_ff.cpp
        coop/coop_fpu.cpp
        coop/coop_valid.cpp
        coop/coop_net.cpp
    )
    target_compile_definitions(winmm PRIVATE SHERWOODFIX_COOP=1)
    # WP-21b: the transport's system DLLs load only when the network starts (never at the game's start, never in DllMain)
    target_link_libraries(winmm PRIVATE ws2_32 bcrypt delayimp)
    target_link_options(winmm PRIVATE /DELAYLOAD:ws2_32.dll /DELAYLOAD:bcrypt.dll)
else()
    target_compile_definitions(winmm PRIVATE SHERWOODFIX_COOP=0)
endif()

set_target_properties(winmm PROPERTIES
    OUTPUT_NAME "winmm"
    PREFIX ""
)

# A linker map next to the DLL (build folder): addresses from stack samples
# (tools\stack_sample.ps1, "WINMM.dll(game dir)+0x...") resolve to function names.
target_link_options(winmm PRIVATE /MAP)
