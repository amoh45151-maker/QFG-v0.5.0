# Known Issues & Honest Limitations — Internal Windows Validation Candidate

1. **NOT Hardware-Validated Yet (Release Gate Active):** While 62/62 automated tests passed under both `-O2 -Werror` and **ASan + UBSan + LSan** on Linux, **no physical Windows 11 or AMD Radeon RX 7700 XT test has been executed yet**.
2. **MSVC Build Pending GitHub Actions Run:** All static MSVC header, macro, CBuffer, and CMake audits passed with 0 issues; final native MSVC compilation must be verified via `.github/workflows/build-windows.yml` on `windows-latest`.
3. **GPU Temperature & End-to-End Hardware Input Latency (`N/A`):** GPU Utilization is now polled via Windows PDH (`\GPU Engine(*engtype_3D)\Utilization Percentage`), while GPU Temperature (requires ADLX/NVML/IGCL) and End-to-End Input Latency (requires external hardware probe) remain honestly reported as `N/A` / `null`.
4. **SDR Output Only:** HDR capture surfaces (`R16G16B16A16_FLOAT` / `R10G10B10A2_UNORM`) are detected and logged; disable Windows HDR during validation for accurate colors.
5. **Exclusive Fullscreen Unsupported:** Games must run in **Borderless Windowed** or **Windowed** mode for external capture and overlays.
6. **NVIDIA GeForce & Intel Arc Validation Pending:** Scheduled after RX 7700 XT passes `GPU Validated`.
