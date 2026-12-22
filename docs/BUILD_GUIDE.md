# QFG — Frame Generation | Build & Packaging Guide

## Prerequisites (Windows 10/11 64-bit)
1. **Visual Studio 2022 or 2026** (or Build Tools) with **Desktop development with C++** and **Windows 10/11 SDK**.
2. **CMake 3.22+** and **Git** in `PATH` (for fetching Dear ImGui v1.91.5 via CMake `FetchContent`).
3. **Inno Setup 6** (optional, required to build `QFG-Setup.exe`).

## Local Windows Build
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build_windows.ps1
```
Outputs:
- `releases/QFG.exe`
- `releases/shaders/*.hlsl`
- `releases/QFG-Setup.exe` (when Inno Setup 6 is installed)

## Automated Cloud Build (GitHub Actions)
Push the `QFG` folder to a GitHub repository and open the **Actions** tab. The workflow `.github/workflows/build-windows.yml` uses `windows-latest` + `ilammy/msvc-dev-cmd@v1` + `Ninja` + `CMake` (avoiding Visual Studio generator version mismatches), builds `QFG.exe`, executes `qfg_tests.exe`, builds `QFG-Setup.exe`, and uploads all binaries as downloadable workflow artifacts.
