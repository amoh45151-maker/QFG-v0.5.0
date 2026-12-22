#pragma once
#include <optional>
namespace qfg {
class Win32GpuTelemetryPoller {
public:
    Win32GpuTelemetryPoller();
    ~Win32GpuTelemetryPoller();
    std::optional<double> poll_gpu_utilization_pct();
private:
    struct Impl;
    Impl* impl_ = nullptr;
};
} // namespace qfg
