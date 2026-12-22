# QFG — Frame Generation | Build Instructions

## Option 1: Automated Build via GitHub Actions (Recommended — Zero Local Setup)
1. Extract `QFG-v0.1.0-workspace.zip` and push the contents of the `QFG/` folder to a GitHub repository.
2. Open the **Actions** tab and run **Build QFG Windows x64 Release** (or it starts automatically on push to `main`).
3. Wait ~2–3 minutes for `windows-latest` to compile `QFG.exe`, run all 38 tests (`qfg_tests.exe`), and package `QFG-Setup.exe`.
4. Download the **`QFG-Windows-x64-v0.1.0`** artifact containing `QFG.exe` and `QFG-Setup.exe`.

## Option 2: Local Windows 10/11 Build
1. Install **Visual Studio 2022/2026 Build Tools** (Desktop C++ workload + Windows SDK), **CMake 3.22+**, **Git**, and optionally **Inno Setup 6**.
2. Open PowerShell inside the `QFG/` folder and run:
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build_windows.ps1
```
3. Verify `releases/QFG.exe` and `releases/QFG-Setup.exe`.

## Option 3: Portable Core + Automated Test Verification on Linux
```bash
g++ -std=c++20 -O2 -Wall -Wextra -I src \
    src/core/*.cpp src/optical_flow/*.cpp src/interpolation/*.cpp \
    src/upscaling/*.cpp src/latency/*.cpp src/frame_generation/*.cpp \
    src/gpu/nvidia/*.cpp src/gpu/amd/*.cpp src/gpu/intel/*.cpp \
    src/gpu/common/*.cpp src/capture/*.cpp src/presentation/*.cpp \
    src/monitoring/*.cpp src/benchmark/*.cpp src/profiles/*.cpp \
    src/games/*.cpp src/diagnostics/*.cpp src/app/qfg_app.cpp \
    tests/unit/*.cpp tests/visual/*.cpp tests/performance/*.cpp \
    -pthread -o qfg_tests && ./qfg_tests
```
