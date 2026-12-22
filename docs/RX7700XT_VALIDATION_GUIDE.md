# QFG — AMD Radeon RX 7700 XT Real-Game Validation Guide

> **Classification:** Internal Windows Validation Candidate (`NOT Production Ready`).
> Start with **2X Frame Generation** first. Do not treat 3X or 4X as validated until 2X passes cleanly.

## Pre-Test Checklist (Windows 11 + RX 7700 XT)
1. Ensure **Windows HDR is OFF** (QFG currently outputs SDR RGBA8).
2. Keep **AMD Adrenalin Fluid Motion Frames (AFMF)** and **Radeon Anti-Lag / Enhanced Sync** OFF for the test game so QFG's own generation and pacing are measured cleanly without driver double-generation.
3. Unzip the GitHub Actions artifact **`QFG-Windows-Validation-Candidate-x64`** to a local folder (keep `shaders\` next to `QFG.exe`).
4. Optional quick sanity check: open PowerShell in that folder and run `.\qfg_tests.exe` — confirm **`62 PASSED, 0 FAILED`** natively on Windows 11.

## Step 1 — Launch & UI / Overlay Sanity Check
1. Launch **`QFG.exe`** (click *More info -> Run anyway* if SmartScreen prompts for an unsigned dev binary).
2. Verify:
   - Window title reads cleanly **`QFG — Frame Generation`** (no `?` or corrupted characters).
   - **Hardware** tab shows **AMD Radeon RX 7700 XT** and your Adrenalin driver version.
   - Minimal In-Game Overlay is **hidden at launch**.
   - **Add Game** is absent; **Target Window** lists running windows and does **not** list `QFG.exe`.

## Step 2 — Real 2X Frame Generation Test (Primary Mandatory Gate)
1. Launch a real game in **Borderless Windowed** mode (1080p or 1440p) and cap its in-game FPS to **60 FPS** (and repeat at **30 FPS**).
2. In QFG **Home**, click **Refresh Windows**, select the game window in **Target Window**, verify Ratio = **2X** and Latency = **Balanced**, and click **Start Capture** (or switch into the game and press **`Ctrl + Alt + S`**).
3. Press **`Ctrl + Alt + O`** inside the game:
   - Confirm the minimal overlay appears with **only 4 lines** (`Native FPS`, `Generated FPS`, `Latency`, `Mode`).
   - Confirm mouse/keyboard input and focus are completely unaffected, and pressing `Ctrl + Alt + O` hides it again.
4. Observe in-game motion (slow pan, fast pan, moving objects, static HUD/crosshair, scene cuts):
   - Confirm `Generated FPS` is **~60 FPS** (for 60 native -> ~120 displayed) or **~30 FPS** (for 30 native -> ~60 displayed).
   - Check **Processing Latency (ms)** and **GPU Usage (%)** in the **Performance** tab.

## Step 3 — Section 13 Live Runtime Benchmarks (Quick 30s, Warm-up 5s)
1. Open the **Benchmark** tab while capturing the game.
2. Run **Native Performance (OFF)** for 30s (baseline), then **Frame Generation 2X** for 30s.
3. Only if 2X is smooth and stable, proceed to test **3X** (30->90 and 60->180) and **4X** (30->120 and 60->240).
4. Click **Export JSON** and **Export CSV**, and on the **Diagnostics** tab click **Export Diagnostic Bundle** (files saved in `%APPDATA%\QFG\`).
5. Share `qfg_benchmarks.json`, `qfg_diagnostics.txt`, and your honest visual impressions (ghosting, HUD crispness, smoothness, feel of latency) for the next GPU tuning cycle.
