# QFG — Frame Generation | Automated & Hardware Test Plan

## 1. Automated Verification Suite (`qfg_tests`)
- **Unit & Integration (30 tests):** Configuration atomic save/load/clamping/backup, GPU vendor classification, honest validation flag verification, graceful non-Windows capture error handling, LatencyEngine scheduling & overload guard across all modes, CAS sharpening & 2X bicubic upscaling verification, Telemetry Native/Generated/Displayed separation and 1% low calculation, Game Profile persistence across restarts, and Benchmark source-category tagging + CSV export.
- **Visual Quality (6 tests, PSNR & SSIM):**
  1. Fast horizontal camera pan (+8 px) vs naive linear blend baseline.
  2. Vertical camera motion (+6 px).
  3. Moving foreground object with occlusion/disocclusion boundary.
  4. Hard scene cut clean rejection (no double-exposed ghosting).
  5. Crisp static HUD/UI preservation over moving background.
  6. 3X multi-frame timestamp ordering.
- **Performance & Stress (2 tests):** Competitive vs. Quality processing-time comparison, and 40-frame stream with mid-stream resolution resize.

## 2. Pending Physical Windows Hardware Validation Plan
To be executed after building `QFG.exe` on Windows 10/11 x64:
1. Live DXGI capture of Borderless Windowed DirectX 11/12 games at 1080p and 1440p.
2. GPU timestamp profiling on physical AMD Radeon, NVIDIA GeForce, and Intel Arc/iGPU hardware.
3. Device-loss recovery test (`Win+Ctrl+Shift+B` GPU driver reset during active capture).
4. Clean installation and uninstallation validation of `QFG-Setup.exe`.
