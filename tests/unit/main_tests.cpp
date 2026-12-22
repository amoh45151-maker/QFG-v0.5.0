#include "test_framework.hpp"
#include <iostream>
namespace qfg::test { void run_unit_tests(); void run_visual_quality_tests(); void run_performance_and_stress_tests(); }
int main() {
    qfg::test::run_unit_tests();
    qfg::test::run_visual_quality_tests();
    qfg::test::run_performance_and_stress_tests();
    const auto& s = qfg::test::stats();
    std::cout << "\n========================================\n"
              << "QFG Test Summary: " << s.passed << " PASSED, " << s.failed << " FAILED\n"
              << "========================================\n";
    return (s.failed == 0) ? 0 : 1;
}
