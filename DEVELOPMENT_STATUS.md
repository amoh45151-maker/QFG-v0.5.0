# QFG — Frame Generation | Development Status

Last Updated: 2026-12-22 | Classification: **Internal Windows Validation Candidate (NOT Public / Production Release)**

Status Taxonomy: `Planned` -> `In Development` -> `Implemented` -> `Unit Tested` -> `Windows Tested` -> `GPU Validated` -> `Production Ready`

| Subsystem | Current Status | Evidence / Hardware Tested | Blocking Gate Before Promotion |
| :--- | :--- | :--- | :--- |
| Core Infrastructure (`Config v4`, `Logger`, `Geometry`, `Hotkeys`) | **Unit Tested** | Linux x86_64 (`-Werror` + ASan + UBSan + LSan: 0 leaks/errors) | Clean MSVC build & Windows 11 launch (`Windows Tested`) |
| Optical Flow & 2-Tap Advected Frame Synthesis (CPU Reference, 2X / 3X / 4X) | **Unit Tested** | Linux x86_64 (12/12 visual PSNR/SSIM tests pass, incl. odd +9px 3X at `38.20 / 37.27 dB`) | Reference only; production uses GPU compute |
| Decoupled 2-Stage Multi-Scale GPU Pipeline (`D3D11ComputeBackend`, 7 HLSL CS 5.0 shaders, `ID3D10Multithread`, `static_assert` CBs) | **Implemented** | Static HLSL parity & CBuffer audit PASS; **NOT yet run on physical GPU** | Physical **AMD Radeon RX 7700 XT** validation on Windows 11 |
| Uniform 2X/3X/4X Pacing, `FramePacer`, & `AdaptiveRatioGovernor` | **Unit Tested** | Linux x86_64 (exact 2X/3X/4X slot math, hysteresis `4X->3X->2X`, headroom recovery) | Live frame-time & pacing check on Windows 11 180 Hz display |
| Capture (`WGC` frame-pool drain + `DXGI Desktop Duplication` + Self-Capture Block) | **Implemented** | Pending Windows 11 test | Borderless Windowed game capture start/stop/switch test |
| Triple-Buffered Flip-Model `OverlayPresenter` (`ALLOW_TEARING` fallback + `WDA_EXCLUDEFROMCAPTURE`) | **Implemented** | Pending Windows 11 test | Live game presentation & zero feedback loop verification |
| Minimal In-Game Overlay (`PerformanceHudOverlay` — hidden by default, `Ctrl+Alt+O`, 4 fields only) | **Unit Tested** | Linux x86_64 (hidden default, v3->v4 migration, 4-corner layout) | Live in-game visibility, click-through & focus check |
| Telemetry & Windows PDH GPU Utilization (`TelemetryMonitor`, `Win32GpuTelemetryPoller`) | **Unit Tested** | Linux x86_64 (0.1% low, success rate, 4-thread concurrency ASan/UBSan/LSan) | Verify real PDH GPU Engine reading on RX 7700 XT |
| Section 13 Professional Runtime Benchmark (`BenchmarkEngine` — Warmup, 30s/60s/180s/Custom, Comparison, CSV/JSON) | **Unit Tested** | Linux x86_64 (warm-up exclusion, auto-complete, deltas, honest `null` JSON) | Real-game OFF/2X/3X/4X benchmark runs on RX 7700 XT |
| Modern Dark UI (`qfg_ui.*` — Add Game removed, `caption` font fix, Unicode Segoe UI) | **Implemented** | 0 Windows SDK macro collisions, 0 missing MSVC headers | MSVC build & full visual inspection on Windows 11 |
| Physical Hardware Validation: **AMD Radeon RX 7700 XT** | **In Development** | Primary target — **UNVERIFIED** | Execute 6-case FPS matrix in `docs/RX7700XT_VALIDATION_GUIDE.md` |
| Physical Hardware Validation: **NVIDIA GeForce & Intel Arc** | **Planned** | Physical hardware pending | After RX 7700 XT passes `GPU Validated` |
| Public Release (`QFG.exe`, `QFG-Setup.exe`) | **Planned (BLOCKED)** | Strict Release Gate active | Blocked until `Windows Tested` + `GPU Validated` complete |
