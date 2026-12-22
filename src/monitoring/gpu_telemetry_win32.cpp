#include "monitoring/gpu_telemetry_win32.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <pdh.h>
  #include <pdhmsg.h>
#endif

namespace qfg {
struct Win32GpuTelemetryPoller::Impl {
#ifdef _WIN32
    PDH_HQUERY query = nullptr; PDH_HCOUNTER counter = nullptr; bool initialized = false;
#endif
};
Win32GpuTelemetryPoller::Win32GpuTelemetryPoller() : impl_(new Impl()) {
#ifdef _WIN32
    if (PdhOpenQueryW(nullptr, 0, &impl_->query) == ERROR_SUCCESS && impl_->query) {
        if (PdhAddEnglishCounterW(impl_->query, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &impl_->counter) == ERROR_SUCCESS) {
            PdhCollectQueryData(impl_->query); impl_->initialized = true;
        } else { PdhCloseQuery(impl_->query); impl_->query = nullptr; }
    }
#endif
}
Win32GpuTelemetryPoller::~Win32GpuTelemetryPoller() {
#ifdef _WIN32
    if (impl_ && impl_->query) { PdhCloseQuery(impl_->query); impl_->query = nullptr; }
#endif
    delete impl_; impl_ = nullptr;
}
std::optional<double> Win32GpuTelemetryPoller::poll_gpu_utilization_pct() {
#ifdef _WIN32
    if (!impl_ || !impl_->initialized || !impl_->query || !impl_->counter) return std::nullopt;
    if (PdhCollectQueryData(impl_->query) != ERROR_SUCCESS) return std::nullopt;
    DWORD buf_size = 0, item_count = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(impl_->counter, PDH_FMT_DOUBLE, &buf_size, &item_count, nullptr);
    if (st != static_cast<PDH_STATUS>(PDH_MORE_DATA) || buf_size == 0 || item_count == 0) return std::nullopt;
    std::vector<uint8_t> raw(buf_size);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(raw.data());
    if (PdhGetFormattedCounterArrayW(impl_->counter, PDH_FMT_DOUBLE, &buf_size, &item_count, items) != ERROR_SUCCESS) return std::nullopt;
    double sum = 0.0; bool ok = false;
    for (DWORD i = 0; i < item_count; ++i) {
        if (items[i].FmtValue.CStatus == ERROR_SUCCESS || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) {
            sum += std::max(0.0, items[i].FmtValue.doubleValue); ok = true;
        }
    }
    return ok ? std::optional<double>(std::clamp(sum, 0.0, 100.0)) : std::nullopt;
#else
    return std::nullopt;
#endif
}
} // namespace qfg
