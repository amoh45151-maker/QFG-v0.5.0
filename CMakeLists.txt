cmake_minimum_required(VERSION 3.22)
project(QFG VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(QFG_BUILD_UI "Build Windows Desktop UI with Dear ImGui (Windows only)" ON)
option(QFG_BUILD_TESTS "Build QFG automated test suite" ON)
option(QFG_ENABLE_WGC_OPTION "Enable Windows Graphics Capture (WGC) when C++/WinRT SDK headers are available" ON)

set(QFG_CORE_SOURCES
    src/core/logger.cpp
    src/core/config.cpp
    src/optical_flow/optical_flow_engine.cpp
    src/interpolation/frame_interpolator.cpp
    src/upscaling/image_enhancer.cpp
    src/latency/latency_engine.cpp
    src/latency/frame_pacer.cpp
    src/latency/adaptive_governor.cpp
    src/frame_generation/frame_generation_engine.cpp
    src/gpu/nvidia/nvidia_backend.cpp
    src/gpu/amd/amd_backend.cpp
    src/gpu/intel/intel_backend.cpp
    src/gpu/common/hardware_detector.cpp
    src/gpu/common/d3d11_backend.cpp
    src/capture/wgc_capture.cpp
    src/capture/capture_engine.cpp
    src/presentation/presentation_engine.cpp
    src/presentation/overlay_presenter.cpp
    src/presentation/hud_overlay.cpp
    src/monitoring/gpu_telemetry_win32.cpp
    src/monitoring/telemetry.cpp
    src/benchmark/benchmark_engine.cpp
    src/profiles/profile_manager.cpp
    src/games/game_library.cpp
    src/diagnostics/diagnostics.cpp
    src/app/qfg_app.cpp
)

add_library(qfg_core STATIC ${QFG_CORE_SOURCES})
target_include_directories(qfg_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(WIN32)
    target_compile_definitions(qfg_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    target_link_libraries(qfg_core PUBLIC d3d11 dxgi d3dcompiler psapi comdlg32 shell32 user32 gdi32 gdiplus dwmapi winmm pdh)
    if(MSVC)
        # PUBLIC /utf-8 guarantees consistent UTF-8 source & execution charset across qfg_core, QFG.exe, and qfg_tests
        target_compile_options(qfg_core PUBLIC /utf-8 /EHsc)
        target_compile_options(qfg_core PRIVATE /W4 /bigobj)
    endif()

    if(QFG_ENABLE_WGC_OPTION)
        include(CheckIncludeFileCXX)
        set(CMAKE_REQUIRED_FLAGS "/std:c++20 /EHsc")
        check_include_file_cxx("winrt/Windows.Graphics.Capture.h" QFG_HAS_CPPWINRT_WGC)
        if(QFG_HAS_CPPWINRT_WGC)
            message(STATUS "QFG: C++/WinRT Windows Graphics Capture headers found — enabling WGC backend.")
            target_compile_definitions(qfg_core PUBLIC QFG_ENABLE_WGC=1)
            target_link_libraries(qfg_core PUBLIC windowsapp)
        else()
            message(STATUS "QFG: C++/WinRT WGC headers not found — building with DXGI Desktop Duplication backend.")
        endif()
    endif()
else()
    find_package(Threads REQUIRED)
    target_link_libraries(qfg_core PUBLIC Threads::Threads)
    target_compile_options(qfg_core PRIVATE -Wall -Wextra)
endif()

if(WIN32 AND QFG_BUILD_UI)
    include(FetchContent)
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG        v1.91.5
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(imgui)

    add_library(qfg_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    )
    target_include_directories(qfg_imgui PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
    )
    target_link_libraries(qfg_imgui PUBLIC d3d11 dxgi dwmapi)

    add_executable(QFG WIN32
        src/app/main.cpp
        src/ui/qfg_ui.cpp
        assets/qfg.rc
    )
    target_compile_definitions(QFG PRIVATE QFG_WITH_IMGUI=1)
    target_link_libraries(QFG PRIVATE qfg_core qfg_imgui)
else()
    add_executable(QFG src/app/main.cpp)
    target_link_libraries(QFG PRIVATE qfg_core)
endif()

add_custom_command(TARGET QFG POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/shaders
            $<TARGET_FILE_DIR:QFG>/shaders
)

if(QFG_BUILD_TESTS)
    enable_testing()
    add_executable(qfg_tests
        tests/unit/unit_tests.cpp
        tests/visual/visual_quality_tests.cpp
        tests/performance/perf_and_stress_tests.cpp
        tests/unit/main_tests.cpp
    )
    target_link_libraries(qfg_tests PRIVATE qfg_core)
    add_test(NAME qfg_automated_suite COMMAND qfg_tests)
endif()
