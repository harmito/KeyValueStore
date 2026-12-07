#pragma once
// A tiny test harness: TEST(name) { CHECK(condition); ... }, then run_all() in main.

#include <cstdio>
#include <exception>
#include <functional>
#include <vector>

inline int failures = 0;

// Records a failure with the file, line and condition text, then keeps going.
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& all_tests() {
    static std::vector<TestCase> tests;
    return tests;
}

// Declares a test function and registers it before main runs.
#define TEST(name)                                                                     \
    static void name();                                                                \
    static const bool name##_registered = (all_tests().push_back({#name, name}), true); \
    static void name()

// Runs every test; an exception counts as a failure. Returns the exit code.
inline int run_all() {
    int failed_tests = 0;
    for (auto& t : all_tests()) {
        int before = failures;
        try {
            t.fn();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "    FAIL exception: %s\n", e.what());
            ++failures;
        }
        bool ok = failures == before;
        if (!ok) ++failed_tests;
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", t.name);
    }
    std::printf("\n%zu tests, %d failed\n", all_tests().size(), failed_tests);
    return failed_tests == 0 ? 0 : 1;
}
