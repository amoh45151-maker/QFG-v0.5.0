#pragma once
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace qfg::test {
struct TestStats { int passed = 0; int failed = 0; std::vector<std::string> failures; };
inline TestStats& stats() { static TestStats s; return s; }
inline void expect_true(bool cond, const std::string& name, const std::string& detail = "") {
    if (cond) { ++stats().passed; std::cout << "  [PASS] " << name << (detail.empty() ? "" : (" (" + detail + ")")) << "\n"; }
    else { ++stats().failed; stats().failures.push_back(name); std::cout << "  [FAIL] " << name << (detail.empty() ? "" : (" -> " + detail)) << "\n"; }
}
} // namespace qfg::test
