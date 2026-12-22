# QFG — Frame Generation | Engineering Task Tracker

## Completed & Verified (`Unit Tested` + ASan/UBSan/LSan + Static Audits)
- [x] Fix 3X odd-pixel (`+9 px`) visual test properly via bilinear coarse upsampling + every-level bilateral LK refinement (`38.20 / 37.27 dB`, `0.9995 SSIM`).
- [x] Achieve **62 / 62 PASS** under `-O2 -Wall -Wextra -Werror` (0 errors, 0 warnings).
- [x] Achieve **62 / 62 PASS** + CLI PASS under **ASan + UBSan + LSan** (`0 memory errors, 0 UB, 0 leaks`).
- [x] Implement `ID3D10Multithread`, WGC frame drain, `OverlayPresenter` `ALLOW_TEARING` fallback, `AdaptiveRatioGovernor`, Windows PDH GPU utilization, and verbatim-synced HLSL shaders + CBuffer `static_assert`s.
- [x] Complete HLSL parity, CBuffer alignment, CMake completeness, Windows macro hygiene, UTF-8, and GitHub Actions YAML audits; fixed 4 missing explicit `#include <algorithm>` headers and re-tested both Release and ASan+UBSan+LSan suites.
- [x] Package clean `QFG-Windows-Validation-Candidate.zip` for GitHub Actions MSVC build & RX 7700 XT validation.

## Pending External Verification (Requires GitHub Actions + Physical Windows 11 / RX 7700 XT)
- [ ] Run `.github/workflows/build-windows.yml` on `windows-latest` and verify clean MSVC build + `qfg_tests.exe` (62/62) + `QFG.exe` artifact.
- [ ] Execute real-game 2X validation first on **AMD Radeon RX 7700 XT** (30->60 & 60->120 FPS), inspect visual quality, pacing, processing latency, PDH GPU %, and minimal `Ctrl+Alt+O` overlay.
- [ ] Execute 3X (30->90, 60->180) and 4X (30->120, 60->240) validation matrix and export `qfg_benchmarks.json`, `qfg_benchmarks.csv`, and `qfg_diagnostics.txt`.
- [ ] Iterate on HLSL/pacing tuning from real RX 7700 XT measurements before unlocking `QFG-Setup.exe` and any public release.
