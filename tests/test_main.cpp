#include <cstdio>

#include "test_framework.hpp"

int main() {
    int passed = 0;
    int total = 0;
    for (const auto& tc : kinetic::test::registry()) {
        ++total;
        const int before = kinetic::test::failures();
        std::printf("[RUN ] %s\n", tc.name);
        tc.fn();
        if (kinetic::test::failures() == before) {
            ++passed;
            std::printf("[PASS] %s\n", tc.name);
        } else {
            std::printf("[FAIL] %s\n", tc.name);
        }
    }
    std::printf("\nSummary: %d/%d tests passed (%d assertion failures)\n",
                passed, total, kinetic::test::failures());
    return (kinetic::test::failures() == 0) ? 0 : 1;
}
