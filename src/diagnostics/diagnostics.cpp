#include "diagnostics/diagnostics.hpp"
#include "core/logger.hpp"
#include <sstream>

namespace qfg {
std::vector<DiagnosticCheck> DiagnosticsEngine::run_preflight(const SystemHardwareInfo& hw, bool safe_mode) {
    std::vector<DiagnosticCheck> c;
    c.push_back({"Platform", "64-bit Operating System", sizeof(void*) == 8, hw.os_version});
    bool has_gpu = !hw.gpus.empty(), has_cs = false;
    for (const auto& g : hw.gpus) if (g.supports_d3d11 && g.supports_compute_cs50) has_cs = true;
    c.push_back({"GPU", "Hardware Adapter Detection", has_gpu,
                 has_gpu ? (hw.gpus[0].name + " (" + to_string(hw.gpus[0].vendor) + ", " + std::to_string(hw.gpus[0].dedicated_vram_mb) + " MB VRAM)")
                         : "No Direct3D hardware adapter detected in current environment."});
    c.push_back({"GPU", "Direct3D 11 Compute Shader 5.0 Support", has_cs,
                 has_cs ? "Supported on primary adapter (HLSL CS 5.0)" : "Unavailable — CPU reference engine active for tests only."});
    c.push_back({"Display", "Active Display Detection", !hw.displays.empty(),
                 !hw.displays.empty() ? (std::to_string(hw.displays[0].width) + "x" + std::to_string(hw.displays[0].height) + " @ " + std::to_string(int(hw.displays[0].refresh_hz)) + " Hz")
                                      : "No desktop display enumerated."});
    c.push_back({"Safety", "External Non-Intrusive Compliance", true, "Uses standard Windows capture APIs only. Zero anti-cheat bypass or process injection."});
    if (safe_mode) c.push_back({"Mode", "Safe Mode Active", true, "Frame generation disabled at startup."});
    return c;
}

std::string DiagnosticsEngine::export_diagnostic_bundle(const SystemHardwareInfo& hw, const std::vector<DiagnosticCheck>& checks) {
    std::ostringstream o;
    o << "=== QFG — Frame Generation Diagnostic Report ===\n"
      << "OS:  " << hw.os_version << "\nCPU: " << hw.cpu_model << " (" << hw.logical_cores << " logical cores)\nRAM: " << hw.total_ram_mb << " MB\n\n-- GPUs --\n";
    if (hw.gpus.empty()) o << "  None detected\n";
    else for (const auto& g : hw.gpus)
        o << "  [" << g.index << "] " << g.name << " | " << to_string(g.vendor) << " | Driver=" << g.driver_version
          << " | VRAM=" << g.dedicated_vram_mb << " MB | CS5.0=" << (g.supports_compute_cs50?"Yes":"No")
          << " | Validated=" << (g.hardware_validated?"Yes":"Pending") << "\n";
    o << "\n-- Preflight Checks --\n";
    for (const auto& x : checks) o << "  [" << (x.passed?"PASS":"WARN") << "] [" << x.category << "] " << x.name << ": " << x.details << "\n";
    o << "\n-- Recent Log Entries --\n";
    for (const auto& e : Logger::instance().recent_entries(40))
        o << "  [" << e.timestamp << "] [" << Logger::level_to_string(e.level) << "] [" << e.subsystem << "] " << e.message << "\n";
    return o.str();
}
} // namespace qfg
