# QFG — Frame Generation | Actual Verification & Audit Results

- **Date:** 2026-12-22
- **Environment:** Linux 4.19.0-gvisor x86_64 | `g++ (Debian 12.2.0-14+deb12u1) 12.2.0`
- **Build Classification:** Internal Windows Validation Candidate (`Unit Tested` on Linux; `Windows Tested` & `GPU Validated` PENDING)

## 1. Strict Release Build & Execution
- **Flags:** `-std=c++20 -O2 -Wall -Wextra -Werror` (`31` translation units compiled with `max_workers=2`)
- **Compiler Result:** **PASS** (`0 errors, 0 warnings`)
- **Automated Suite (`qfg_tests_rel`):** **`62 PASSED, 0 FAILED`**
- **Headless CLI (`qfg_cli_rel`):** **PASS** (Exit Code `0`)

## 2. Memory Safety & Undefined Behavior Verification (ASan + UBSan + LSan)
- **Flags:** `-std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror` (`31` translation units)
- **Runtime Options:** `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`, `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`
- **Full 62-Test Suite (`qfg_tests_san` — incl. 4-thread concurrency stress test with `108,033` concurrent reads):** **PASS** (`Exit Code 0`, `STDERR=''`, **0 memory errors, 0 undefined behavior, 0 memory leaks**)
- **Headless CLI (`qfg_cli_san`):** **PASS** (`Exit Code 0`, `STDERR=''`, **0 leaks**)

## 3. Measured Test Highlights
| Category | Count | Measured Results |
| :--- | :--- | :--- |
| Unit, Config v4, Geometry, Minimal Overlay, Pacing, Telemetry 0.1% Low, Section 13 Benchmark, Adaptive Governor, PDH Poller | **46 / 46 PASS** | Uniform 2X/3X/4X pacing, Governor hysteresis (`4X->3X->2X` + recovery), Benchmark warm-up exclusion + comparison deltas + honest `null` JSON |
| Visual: 2X Pans & Occlusion (CPU Ref) | **PASS** | H +8px: **`100.00 dB`**, V +6px: **`77.17 dB (1.0000 SSIM)`**, Diagonal +6x6px: **`47.17 dB (0.9996 SSIM)`**, Moving Object + Occlusion: **`37.31 dB (0.9906 SSIM)`**, Static HUD: **`31.91 dB (0.9949 SSIM)`** |
| Visual: 3X Odd `+9 px` Ground Truth (Fixed without lowering thresholds) | **PASS** | `t = 1/3`: **`38.20 dB (0.9995 SSIM)`**; `t = 2/3`: **`37.27 dB (0.9995 SSIM)`** |
| Visual: 4X Ground Truth & Moving Object Boundaries | **PASS** | Uniform: **`100 / 100 / 100 dB`**; Moving object: `t = 0.25` **`38.92 dB (0.9969 SSIM)`**, `t = 0.75` **`39.76 dB (0.9942 SSIM)`** |
| Visual: Fast `+10 px` Pan Scene-Cut Immunity | **PASS** | `scene_cut_detected = false`, `mean_conf = 0.97` |
| Performance, Odd Resolutions & 4-Thread Concurrency Stress | **4 / 4 PASS** | `Competitive = 45.44 ms` vs `Quality = 109.52 ms`; odd `73x51`/`97x63`/`135x77` 4X; 40-frame mid-stream resize; 4-thread stress (`108,033+` reads under ASan+UBSan+LSan) |

## 4. Static Audits (All Passing)
- **HLSL Disk vs. Embedded Parity & Register Bindings (8 shaders):** **PASS** (100% verbatim match, `[numthreads(8, 8, 1)]`)
- **CBuffer 16-Byte Alignment `static_assert`s (7 CBs):** **PASS**
- **CMakeLists.txt Source & Win32 Library Audit (28 `.cpp`, 13 Win32 libs, `PUBLIC /utf-8`, `qfg.rc`):** **PASS**
- **Windows SDK Macro Collisions (`small`/`near`/`far`):** **0** (**PASS**)
- **Strict MSVC Header Hygiene Audit:** Found 4 missing `#include <algorithm>` (`capture_engine.cpp`, `wgc_capture.cpp`, `logger.cpp`, `game_library.cpp`), **fixed all 4**, re-audited (**0 findings**), and re-passed both Release & ASan+UBSan+LSan suites (**62/62 PASS**).
- **UTF-8 Cleanliness & GitHub Actions YAML Structure:** **PASS**

## 5. NOT YET VERIFIED (Requires Windows 11 + Physical AMD Radeon RX 7700 XT)
- Native MSVC Windows x64 compilation via GitHub Actions (`windows-latest`)
- Live WGC / DXGI Desktop Duplication capture, `OverlayPresenter` (`WDA_EXCLUDEFROMCAPTURE` + `ALLOW_TEARING` fallback), and `ID3D10Multithread` stability on Adrenalin drivers
- Real 2X / 3X / 4X GPU frame generation, visual quality, processing latency, PDH GPU utilization, and minimal `Ctrl+Alt+O` overlay on **AMD Radeon RX 7700 XT**
