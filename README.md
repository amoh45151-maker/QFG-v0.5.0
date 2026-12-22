# QFG — Frame Generation (Internal Windows Validation Candidate)

> **Current Maturity:** `Unit Tested` (Linux C++20: **62/62 PASS**, `-Werror`, **ASan + UBSan + LSan 100% clean**, 0 static audit issues).
> **Windows 11 / AMD Radeon RX 7700 XT Hardware Validation:** **PENDING** — NOT a public release.

## Key Engineering Highlights
- **Decoupled 2-Stage Multi-Scale GPU Pipeline (D3D11 HLSL CS 5.0):** 4-level luma pyramid, motion-invariant 16-bin histogram + MAD zero-readback scene-cut (`scene_diff.hlsl`), every-level parabolic sub-pixel optical flow (`optical_flow.hlsl`), 3x3 vector median + flow-divergence occlusion (`flow_smooth.hlsl`), and 2-tap midpoint-to-alpha advected synthesis with full-res static HUD protection & RGB ghost guard (`frame_interpolate.hlsl` + CAS).
- **Windows 11 Stability Hardening:** `ID3D10Multithread` protection for free-threaded WGC, WGC frame-pool drain, triple-buffered Flip-Model `OverlayPresenter` with `DXGI_PRESENT_ALLOW_TEARING` fallback and `WDA_EXCLUDEFROMCAPTURE`, and `AdaptiveRatioGovernor`.
- **Minimal In-Game Overlay:** Hidden by default, toggled via **`Ctrl + Alt + O`**, displays ONLY `Native FPS`, `Generated FPS`, `Latency`, and `Mode`.
- **Section 13 Professional Runtime Benchmark:** Real runtime telemetry (Warm-up, 30s/60s/180s/Custom, 7 modes, 1% & 0.1% Lows, Missed Deadlines, Dropped Frames, PDH GPU %, Run Comparison, CSV & JSON export).

See `docs/RX7700XT_VALIDATION_GUIDE.md` for GitHub Actions build and RX 7700 XT real-game testing steps.
