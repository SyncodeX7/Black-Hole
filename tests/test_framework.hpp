#pragma once

/// Minimal dependency-free test framework. Keeping the test binary free of
/// external frameworks makes CI and local runs trivial.

#include <cmath>
#include <string>
#include <vector>

namespace eh::test {

using TestFn = void (*)();

struct Case {
    const char* name;
    TestFn fn;
};

std::vector<Case>& registry();

struct Registrar {
    Registrar(const char* name, TestFn fn);
};

extern int g_checks;
extern int g_failures;

void reportFailure(const char* file, int line, const std::string& message);

inline bool nearlyEqual(double a, double b, double tolerance) {
    return std::abs(a - b) <= tolerance;
}

}  // namespace eh::test

#define EH_TEST(name)                                                     \
    static void eh_test_##name();                                         \
    static ::eh::test::Registrar eh_registrar_##name(#name, eh_test_##name); \
    static void eh_test_##name()

#define EH_CHECK(condition)                                                     \
    do {                                                                        \
        ++::eh::test::g_checks;                                                 \
        if (!(condition)) {                                                     \
            ::eh::test::reportFailure(__FILE__, __LINE__, "CHECK(" #condition ")"); \
        }                                                                       \
    } while (0)

#define EH_CHECK_NEAR(actual, expected, tolerance)                                        \
    do {                                                                                  \
        ++::eh::test::g_checks;                                                           \
        const double eh_a = static_cast<double>(actual);                                  \
        const double eh_b = static_cast<double>(expected);                                \
        if (!::eh::test::nearlyEqual(eh_a, eh_b, static_cast<double>(tolerance))) {       \
            ::eh::test::reportFailure(__FILE__, __LINE__,                                 \
                                      std::string("CHECK_NEAR(" #actual ", " #expected   \
                                                  ") actual=") +                          \
                                          std::to_string(eh_a) + " expected=" +           \
                                          std::to_string(eh_b) + " tolerance=" +          \
                                          std::to_string(static_cast<double>(tolerance)));\
        }                                                                                 \
    } while (0)
