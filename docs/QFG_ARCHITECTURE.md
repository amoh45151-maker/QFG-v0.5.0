# QFG — Frame Generation | Software Architecture Specification

## 1. Architectural Overview
QFG follows a modular, layered C++20 architecture with strict separation between platform-independent frame synthesis algorithms (`qfg_core`), vendor-neutral GPU compute dispatch (`D3D11ComputeBackend` + HLSL CS 5.0), Windows OS capture/presentation (`CaptureEngine`, `PresentationEngine`), and desktop UI (`QfgUserInterface`).

## 2. Subsystem Map
1. **Application Core (`src/app/qfg_app.*`)**: Owns lifecycle, worker threading, profile activation, and safe shutdown.
2. **Core Infrastructure (`src/core/`)**: Shared POD types, thread-safe ring-buffered `Logger`, and atomic `ConfigManager`.
3. **Hardware Detection & GPU HAL (`src/gpu/`)**:
   - `IGpuComputeBackend` and `IGpuVendorAdapter` isolate NVIDIA, AMD, and Intel capability metadata from the core pipeline.
   - `D3D11ComputeBackend` compiles and dispatches 4 HLSL CS 5.0 stages (`luma_extract`, `optical_flow`, `frame_interpolate`, `image_enhance`) with GPU hardware timestamp queries (`D3D11_QUERY_TIMESTAMP`) and device-loss recovery.
4. **Capture Engine (`src/capture/`)**: DXGI Desktop Duplication (`IDXGIOutputDuplication`) with HWND monitor lookup, client-rect cropping, and `DXGI_ERROR_ACCESS_LOST` automatic reinitialization.
5. **Optical Flow & Motion Analysis (`src/optical_flow/`)**: Coarse-to-fine pyramidal bilateral midpoint matching (`t` and `1-t`) with 0.5px coarse precision, sub-pixel Lucas-Kanade refinement, 3x3 median filtering, histogram scene-cut detection, and border propagation.
6. **Frame Interpolation (`src/interpolation/`)**: Occlusion-aware, boundary-aware bidirectional warping with confidence-based artifact rejection and static HUD protection.
7. **Image Enhancement (`src/upscaling/`)**: Contrast Adaptive Sharpening (CAS), bilateral edge-preserving denoise, and bicubic spatial upscaling.
8. **Latency Engine (`src/latency/`)**: Queue depth management (`1..3`), frame-pacing schedule calculation, and `Dynamic Overload Guard` auto-bypass.
9. **Presentation Engine (`src/presentation/`)**: DXGI Flip-Model (`DXGI_SWAP_EFFECT_FLIP_DISCARD`) with `DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT` and `DXGI_PRESENT_ALLOW_TEARING`.
10. **Game Library, Profiles, Telemetry, Benchmark & Diagnostics (`src/games/`, `src/profiles/`, `src/monitoring/`, `src/benchmark/`, `src/diagnostics/`)**.

## 3. Technology Stack & Tradeoff Decisions
| Subsystem | Selected Technology | Alternatives Evaluated | Justification & Licensing |
| :--- | :--- | :--- | :--- |
| Language & Build | C++20 + CMake 3.22+ | Rust, C#/.NET | Direct zero-overhead access to Win32/DXGI/D3D11 COM interfaces; portable test execution. |
| GPU Compute | Direct3D 11 HLSL CS 5.0 | Direct3D 12, Vulkan, CUDA | Universal out-of-the-box support across NVIDIA, AMD, and Intel on Windows 10/11 with zero external SDK installation (`d3dcompiler` ships with Windows). D3D12/Vulkan remain future HAL backends. |
| Capture | DXGI Desktop Duplication (WGC planned fallback) | BitBlt GDI, Process Hooking | GPU-resident zero-copy capture; 100% compliant with anti-cheat systems (no DLL injection). |
| Desktop UI | Dear ImGui (Win32 + D3D11) | Qt 6, WinUI 3 | MIT-licensed, lightweight single-binary deployment (`QFG.exe` needs no 100MB Qt DLL tree), GPU-accelerated frame-time graphing. |
| Installer | Inno Setup 6 (`QFG-Setup.exe`) | WiX Toolset, NSIS | Clean native Windows installer/uninstaller, LZMA2 compression, user-level or admin install, preserves `%APPDATA%\QFG` configs. |
