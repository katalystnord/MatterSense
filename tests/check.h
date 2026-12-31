#pragma once

// A minimal check harness for the engine's tests: no Qt, no framework, so
// the ms_analysis tests build with exactly what ms_analysis builds with.
//
//   MS_CASE(name_of_the_case) { MS_REQUIRE(p); MS_CHECK(x == 3); MS_NEAR(a, b, tol); }
//   int main() { return ms::test::run(); }

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace ms::test {

struct Case {
    const char *name;
    std::function<void()> body;
};

inline std::vector<Case> &cases()
{
    static std::vector<Case> all;
    return all;
}

inline int &failures()
{
    static int n = 0;
    return n;
}

struct Register {
    Register(const char *name, std::function<void()> body)
    {
        cases().push_back({name, std::move(body)});
    }
};

inline void fail(const char *file, int line, const std::string &what)
{
    std::printf("  FAIL %s:%d: %s\n", file, line, what.c_str());
    ++failures();
}

inline int run()
{
    int failedCases = 0;
    for (const Case &c : cases()) {
        const int before = failures();
        c.body();
        const bool ok = failures() == before;
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", c.name);
        if (!ok)
            ++failedCases;
    }
    std::printf("%zu cases, %d failed\n", cases().size(), failedCases);
    return failedCases == 0 ? 0 : 1;
}

} // namespace ms::test

#define MS_CASE(name)                                                         \
    static void name();                                                       \
    static ms::test::Register name##_reg(#name, name);                        \
    static void name()

#define MS_CHECK(cond)                                                        \
    do {                                                                      \
        if (!(cond))                                                          \
            ms::test::fail(__FILE__, __LINE__, #cond);                        \
    } while (0)

// Like MS_CHECK, but ends the case on failure: for a precondition the rest
// of the case depends on (an Outcome about to be dereferenced).
#define MS_REQUIRE(cond)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            ms::test::fail(__FILE__, __LINE__, #cond);                        \
            return;                                                           \
        }                                                                     \
    } while (0)

// |actual - expected| <= tol, with both values printed on failure.
#define MS_NEAR(actual, expected, tol)                                        \
    do {                                                                      \
        const double ms_a_ = (actual), ms_e_ = (expected), ms_t_ = (tol);     \
        if (!(std::fabs(ms_a_ - ms_e_) <= ms_t_)) {                           \
            char ms_buf_[256];                                                \
            std::snprintf(ms_buf_, sizeof ms_buf_,                            \
                          "%s = %.10g, expected %.10g within %.3g",           \
                          #actual, ms_a_, ms_e_, ms_t_);                      \
            ms::test::fail(__FILE__, __LINE__, ms_buf_);                      \
        }                                                                     \
    } while (0)
