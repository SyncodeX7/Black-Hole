#include "test_framework.hpp"

#include <cstdio>
#include <string>

namespace eh::test {

std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

int g_checks = 0;
int g_failures = 0;

Registrar::Registrar(const char* name, TestFn fn) { registry().push_back({name, fn}); }

void reportFailure(const char* file, int line, const std::string& message) {
    ++g_failures;
    std::fprintf(stderr, "  FAIL %s:%d: %s\n", file, line, message.c_str());
}

}  // namespace eh::test

int main() {
    int cases = 0;
    for (const auto& testCase : eh::test::registry()) {
        std::printf("[ RUN  ] %s\n", testCase.name);
        testCase.fn();
        ++cases;
    }
    std::printf("\n%zu test case(s), %d check(s), %d failure(s)\n", eh::test::registry().size(),
                eh::test::g_checks, eh::test::g_failures);
    if (eh::test::g_failures == 0) {
        std::printf("OK\n");
        return 0;
    }
    std::printf("FAILED\n");
    return 1;
}
