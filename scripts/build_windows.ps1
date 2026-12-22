# QFG — Frame Generation | Reproducible Windows x64 Build & Packaging Script
param(
    [string]$BuildDir = "build",
    [string]$Config   = "Release",
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"

Write-Host "=== QFG — Frame Generation Windows x64 Build ===" -ForegroundColor Cyan

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw "CMake not found in PATH. Install CMake 3.22+ and Visual Studio 2022/2026 Build Tools (C++ workload)."
}

# Prefer Ninja if available inside an MSVC Developer Command Prompt, otherwise let CMake auto-select installed Visual Studio
$hasNinja = [bool](Get-Command ninja -ErrorAction SilentlyContinue)
$hasCl    = [bool](Get-Command cl -ErrorAction SilentlyContinue)

if ($hasNinja -and $hasCl) {
    Write-Host "Configuring with Ninja + MSVC ($Config)..."
    cmake -S . -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=$Config -DQFG_BUILD_UI=ON -DQFG_BUILD_TESTS=ON
    cmake --build $BuildDir
    $BinDir = $BuildDir
} else {
    Write-Host "Configuring with auto-detected Visual Studio generator (x64, $Config)..."
    cmake -S . -B $BuildDir -A x64 -DQFG_BUILD_UI=ON -DQFG_BUILD_TESTS=ON
    cmake --build $BuildDir --config $Config --parallel
    $BinDir = Join-Path $BuildDir $Config
}

Write-Host "=== Running QFG Automated Test Suite ===" -ForegroundColor Cyan
$TestExe = Join-Path $BinDir "qfg_tests.exe"
if (-not (Test-Path $TestExe)) { throw "qfg_tests.exe not found at $TestExe" }
& $TestExe
if ($LASTEXITCODE -ne 0) { throw "Automated test suite failed with exit code $LASTEXITCODE" }

# Stage release folder
New-Item -ItemType Directory -Force -Path "releases" | Out-Null
$QfgExe = Join-Path $BinDir "QFG.exe"
if (-not (Test-Path $QfgExe)) { throw "QFG.exe not found at $QfgExe" }
Copy-Item -Force $QfgExe "releases/QFG.exe"
Copy-Item -Recurse -Force "shaders" "releases/shaders"
Write-Host "Verified binary staged: releases/QFG.exe" -ForegroundColor Green

if (-not $SkipInstaller) {
    $iscc = Get-Command iscc -ErrorAction SilentlyContinue
    if (-not $iscc -and (Test-Path "C:\Program Files (x86)\Inno Setup 6\ISCC.exe")) {
        $iscc = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
    }
    if ($iscc) {
        Write-Host "=== Building QFG-Setup.exe with Inno Setup ===" -ForegroundColor Cyan
        & $iscc "/DQfgExePath=$QfgExe" "installer/QFG.iss"
        if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed!" }
        Write-Host "Installer built: releases/QFG-Setup.exe" -ForegroundColor Green
    } else {
        Write-Warning "Inno Setup (ISCC.exe) not found. Install Inno Setup 6 to build releases/QFG-Setup.exe."
    }
}
