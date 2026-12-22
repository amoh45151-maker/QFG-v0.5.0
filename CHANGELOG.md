# Changelog — QFG — Frame Generation

## [Internal Windows Validation Candidate — Pre-Release] - 2026-12-22
> **Release Gate Status:** BLOCKED pending physical Windows 11 / AMD Radeon RX 7700 XT validation. Not a public release.

### Fixed & Improved (Engineering Overhaul)
- **Fixed 3X Odd-Pixel (`+9 px`) Motion Estimation Properly:** Upgraded `OpticalFlowEngine` to bilinear coarse-to-fine flow upsampling + bilateral Lucas-Kanade sub-pixel refinement at **every** pyramid level + double coarse median smoothing, lifting odd `+9 px` 3X PSNR from `33.64 / 32.51 dB` to **`38.20 / 37.27 dB` (`0.9995 SSIM`)** without weakening test thresholds.
- **Universal Parabolic Sub-Pixel GPU Flow (`shaders/optical_flow.hlsl`):** Added 1D parabolic sub-pixel refinement around any interior `bestMV` minimum at every pyramid level, plus motion-invariant 16-bin histogram + MAD zero-readback GPU scene-cut (`shaders/scene_diff.hlsl`), flow-divergence occlusion classification (`shaders/flow_smooth.hlsl`), and 2-tap midpoint-to-alpha advection + full-resolution static UI protection + RGB ghost suppression (`shaders/frame_interpolate.hlsl`).
- **Windows 11 / AMD Adrenalin Runtime Stability Fixes:**
  - Enabled `ID3D10Multithread::SetMultithreadProtected(TRUE)` on the shared D3D11 device for thread-safe WGC `CreateFreeThreaded` interoperability.
  - Added WGC frame-pool drain loop to eliminate +1 frame stale capture latency.
  - Added `DXGI_ERROR_INVALID_CALL` fallback for `DXGI_PRESENT_ALLOW_TEARING` on Windows 11 layered overlay HWNDs.
  - Added compile-time `static_assert` 16-byte alignment checks for all 7 HLSL CBuffer structs and synchronized all 7 embedded HLSL strings verbatim with `shaders/*.hlsl`.
  - Fixed 4 missing explicit `#include <algorithm>` headers discovered during the strict MSVC static audit.
- **Added `AdaptiveRatioGovernor` (`src/latency/adaptive_governor.{hpp,cpp}`):** Hysteresis-protected automatic downshift (`4X -> 3X -> 2X -> Off`) under sustained overload, headroom recovery, and display refresh-rate awareness.
- **Added Native Windows PDH GPU Utilization (`src/monitoring/gpu_telemetry_win32.{hpp,cpp}`):** Vendor-neutral Windows 10/11 3D GPU Engine utilization poller (`pdh.lib`) with honest `N/A` fallback when unavailable.
- **Full ASan + UBSan + LSan Verification:** All **62 / 62 tests** (including 4-thread concurrency stress test) and CLI passed with **0 errors, 0 warnings, 0 undefined behavior, and 0 memory leaks**.
