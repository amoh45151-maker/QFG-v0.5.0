#pragma once
#include "gpu/common/gpu_hal.hpp"
#include <memory>

namespace qfg {
class HardwareDetector {
public:
    static SystemHardwareInfo detect();
    static GpuVendor classify_vendor(uint32_t pci_vendor_id) noexcept;
    static std::unique_ptr<IGpuVendorAdapter> create_vendor_adapter(GpuVendor vendor);
    static VendorBackendCapabilities evaluate_adapter_capabilities(const GpuAdapterInfo& info);
};
} // namespace qfg
