#pragma once
#include "gpu/common/gpu_hal.hpp"
#include <string>
#include <vector>

namespace qfg {
struct DiagnosticCheck { std::string category, name; bool passed = false; std::string details; };
class DiagnosticsEngine {
public:
    static std::vector<DiagnosticCheck> run_preflight(const SystemHardwareInfo& hw, bool safe_mode);
    static std::string export_diagnostic_bundle(const SystemHardwareInfo& hw, const std::vector<DiagnosticCheck>& checks);
};
} // namespace qfg
