#include "IntegrationTest.h"

#include <cstring>
#include <exception>

// ECSEngineIntegrationTests <TestName>   runs one test (what ctest does)
// ECSEngineIntegrationTests --list       prints every test name
int main(int argc, char *argv[])
{
    if (argc == 2 && std::strcmp(argv[1], "--list") == 0)
    {
        for (const auto &testCase : IntegrationTest::Registry())
            std::cout << testCase.name << '\n';
        return 0;
    }

    if (argc != 2)
    {
        std::cerr << "Usage: ECSEngineIntegrationTests <test-name> | --list\n";
        return 2;
    }

    for (const auto &testCase : IntegrationTest::Registry())
    {
        if (std::strcmp(argv[1], testCase.name) != 0)
            continue;

        try
        {
            testCase.run();
        }
        catch (const std::exception &e)
        {
            std::cerr << "FAILED: threw " << e.what() << '\n';
            ++IntegrationTest::Failures();
        }

        if (IntegrationTest::Failures() == 0)
        {
            std::cout << "PASSED: Integration." << testCase.name << '\n';
            return 0;
        }
        return 1;
    }

    std::cerr << "Unknown integration test: " << argv[1] << '\n';
    return 2;
}
