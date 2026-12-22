# QFG — Frame Generation | Decoupled 2-Stage Multi-Scale Architecture

## Pipeline Stages
### Stage 1 — Motion Analysis (`prepare_motion_field_gpu`, runs ONCE per native frame pair)
1. **Rec.709 Luma (`luma_extract.hlsl`)** -> **4-Level Pyramid (`downsample_luma.hlsl`)**: `2560x1440 -> 1280x720 -> 640x360 -> 320x180`.
2. **Motion-Invariant Zero-Readback GPU Scene-Cut (`scene_diff.hlsl`)**: Single `8x8` threadgroup computes both 16-bin normalized luma histogram L1 divergence and raw MAD in `groupshared` memory, writing `[score, isCut]` directly to a `1x1` VRAM texture (zero CPU stall; fast camera pans do not false-trigger).
3. **Coarse-to-Fine Bilateral Midpoint Optical Flow (`optical_flow.hlsl`) + Universal 1D Parabolic Sub-Pixel Refinement**: Searches `sr=4` (L3), `sr=2` (L2), `sr=1` (L1) with parabolic sub-pixel refinement at every pyramid level to preserve fractional/odd displacements across scales.
4. **Edge-Preserving 3x3 Vector Median + Divergence Occlusion Classifier (`flow_smooth.hlsl`)**: Suppresses isolated outliers and tags converging occlusions (`div < -0.75`) and diverging disocclusions (`div > +0.75`).

### Stage 2 — Multi-Frame Synthesis (`synthesize_intermediate_gpu`, runs per $k = 1 \dots M-1$)
1. **2-Tap Midpoint-to-Alpha Flow Advection (`frame_interpolate.hlsl`)**: Advects the single midpoint flow field to target fractional timestamps ($\alpha \in \{0.25, 0.33, 0.50, 0.67, 0.75\}$) so 3X and 4X accurately track moving object boundaries from one flow pass.
2. **Full-Resolution Static UI / Crosshair Protection + RGB Ghost-Suppression Guard**: Locks stationary high-contrast HUD edges at native resolution (zero half-res bilinear smearing) and suppresses double-image ghosts when warped RGB colors diverge.
3. **Contrast-Adaptive Sharpening (`image_enhance.hlsl`)** with anti-ringing edge clamping.
