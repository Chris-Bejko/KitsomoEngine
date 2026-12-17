#pragma once

// Minimal integration-test harness. Each test is a function registered with
// INTEGRATION_TEST(Name); ctest runs every test in its own process
// (ECSEngineIntegrationTests <Name>), so a test can start and shut down the
// engine singleton without affecting the others.

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace IntegrationTest
{
    struct Case
    {
        const char *name;
        void (*run)();
    };

    inline std::vector<Case> &Registry()
    {
        static std::vector<Case> cases;
        return cases;
    }

    inline int &Failures()
    {
        static int failures = 0;
        return failures;
    }

    struct Registrar
    {
        Registrar(const char *name, void (*run)()) { Registry().push_back({name, run}); }
    };

    inline bool Check(bool condition, const char *expression, const char *file, int line)
    {
        if (!condition)
        {
            ++Failures();
            std::cerr << "FAILED: " << expression << "  (" << file << ":" << line << ")\n";
        }
        return condition;
    }

    inline bool NearlyEqual(float actual, float expected, float tolerance = 0.001f)
    {
        return std::fabs(actual - expected) <= tolerance;
    }
}

// Records a failure and carries on. Evaluates to the condition, so a test can
// stop when continuing would crash:  if (!CHECK(ptr != nullptr)) return;
#define CHECK(...) IntegrationTest::Check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)

#define INTEGRATION_TEST(NAME)                                                      \
    static void NAME();                                                             \
    static const IntegrationTest::Registrar NAME##_registrar(#NAME, &NAME);         \
    static void NAME()
