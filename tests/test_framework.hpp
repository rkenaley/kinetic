#pragma once

#include <cstdio>
#include <vector>

namespace kinetic::test {

using TestFn = void (*)();

struct TestCase {
    const char* name;
    TestFn fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, TestFn fn) { registry().push_back({name, fn}); }
};

#define KINETIC_TEST(test_name)                                                  \
    static void test_name();                                                     \
    static ::kinetic::test::Registrar reg_##test_name(#test_name, &test_name);   \
    static void test_name()

#define CHECK(expr)                                                              \
    do {                                                                         \
        if (!(expr)) {                                                           \
            std::printf("  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, #expr);      \
            ++::kinetic::test::failures();                                       \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        const auto va_ = (a);                                                    \
        const auto vb_ = (b);                                                    \
        if (!(va_ == vb_)) {                                                     \
            std::printf("  [FAIL] %s:%d: %s == %s (%llu vs %llu)\n",            \
                        __FILE__, __LINE__, #a, #b,                              \
                        static_cast<unsigned long long>(va_),                    \
                        static_cast<unsigned long long>(vb_));                   \
            ++::kinetic::test::failures();                                       \
        }                                                                        \
    } while (0)

}  // namespace kinetic::test
