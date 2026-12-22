# QFG — Frame Generation | Technical Feasibility & Honest Limitations Report

## 1. External Frame Generation vs. Native Engine Integration
| Capability | External Frame Generation (QFG v0.1.0) | Native Game Integration (DLSS FG / FSR 3) |
| :--- | :--- | :--- |
| Motion Vectors | Estimated externally via optical flow on captured RGB/luma frames | Exact per-pixel motion vectors from game engine geometry |
| Depth Buffer | Unavailable externally | Available from renderer G-Buffer |
| UI / HUD Separation | Heuristic static-edge preservation | Rendered after frame generation natively |
| Game Compatibility | Broad (any Borderless Windowed / Windowed game) | Requires per-game developer integration |
| Anti-Cheat Safety | Safe (uses standard OS capture APIs only) | Built into game binary |

## 2. Known Physical & Engineering Risks
1. **Added Base Latency:** External interpolation requires holding two consecutive native frames ($I_{n-1}, I_n$) before synthesizing intermediate frame $I_{n-1+\alpha}$, introducing an inherent base buffering floor of ~1 native frame interval plus capture + GPU compute + presentation time.
2. **Disocclusion & Fast Non-Rigid Motion:** Rapid camera turns, transparent particles, and thin foliage over high-frequency textures can exceed optical flow search radius; QFG mitigates this via confidence-based rejection and histogram scene-cut fallback rather than emitting smeared ghosts.
3. **Exclusive Fullscreen Limitation:** DXGI Desktop Duplication cannot overlay games running in legacy Exclusive Fullscreen; games must run in **Borderless Windowed** or **Windowed** mode.
4. **3X and 4X Ratios:** Synthesizing 2 or 3 consecutive frames between real frames magnifies motion error and pacing sensitivity; therefore **2X** is the primary validated target while 3X/4X remain explicitly labeled Experimental.
5. **Hardware Validation Requirement:** Vendor-specific optimizations (NVIDIA NVOFA, AMD Async Compute tuning, Intel Arc profiling) and real-world 1080p/1440p GPU frame times require execution on physical Windows 10/11 hardware.
