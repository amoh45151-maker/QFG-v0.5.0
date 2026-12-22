# QFG — Frame Generation | Uniform Pacing, Adaptive Governor & Latency Transparency

## Uniform Temporal Pacing (2X / 3X / 4X)
For native interval $T$ and active multiplier $M \in \{2, 3, 4\}$:
- Intermediate frame $k \in \{1 \dots M-1\}$ is presented at offset $(k-1) \cdot T/M$.
- Native frame is presented at offset $(M-1) \cdot T/M$.
- Triple-buffered Flip-Model SwapChain (`BufferCount = 3`) with `DXGI_PRESENT_ALLOW_TEARING` automatic fallback prevents DWM contention at 120–240 Hz.

## Adaptive Ratio Governor (`AdaptiveRatioGovernor`)
- Ignores isolated 1-frame spikes (hysteresis).
- Downshifts `4X -> 3X -> 2X -> Off` after 8 consecutive overloaded/missed-deadline frames to protect responsiveness.
- Recovers upward only after 60 consecutive stable frames with >= 35% processing headroom.
- Warns when target output exceeds monitor refresh rate (e.g., 240 FPS on a 180 Hz panel).

## Separate Latency Reporting
`Capture Latency`, `Processing Latency` (non-blocking double-buffered `D3D11_QUERY_TIMESTAMP`), and `Presentation Timing` are measured independently. `End-to-End Input Latency` is honestly reported as `N/A` / `null`.
