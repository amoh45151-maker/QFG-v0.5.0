# QFG — Frame Generation | Multi-GPU Architecture & Honest Validation Matrix

| GPU Family | Active Compute Path | GPU Utilization Telemetry | Hardware Validation Status |
| :--- | :--- | :--- | :--- |
| **AMD Radeon (Primary Target: RX 7700 XT)** | D3D11 HLSL CS 5.0 (`8x8` threadgroups = 2x RDNA 3 Wave32) + `ID3D10Multithread` | Windows PDH 3D Engine (temperature `N/A`) | **PENDING PHYSICAL TEST** (`hardware_validated = false`) |
| **NVIDIA GeForce** | Vendor-neutral D3D11 HLSL CS 5.0 | Windows PDH 3D Engine (temperature `N/A`) | **PLANNED** (`hardware_validated = false`) |
| **Intel Arc / iGPU** | Vendor-neutral D3D11 HLSL CS 5.0 | Windows PDH 3D Engine (temperature `N/A`) | **PLANNED** (`hardware_validated = false`) |

No GPU family will be promoted to `GPU Validated` until real Windows 11 game benchmarks pass and are logged in `TEST_RESULTS.md`.
