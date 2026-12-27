#include <filesystem>
#include <iostream>
#include <string>

namespace vtt::tests
{
int runCleanV1Tests(const std::filesystem::path& outputDir);
int runCleanWrapperTests(const std::filesystem::path& outputDir);
int runMeasurementBench(const std::filesystem::path& outputDir);
}

int main(int argc, char** argv)
{
    std::filesystem::path outputDir = "measurements";
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::string(argv[i]) == "--output-dir")
            outputDir = argv[i + 1];
    }

    int failures = 0;
    failures += vtt::tests::runCleanV1Tests(outputDir);
    failures += vtt::tests::runCleanWrapperTests(outputDir);
    failures += vtt::tests::runMeasurementBench(outputDir);

    std::cout << "\nTotal DSP & Bench Failures: " << failures << "\n";
    return (failures == 0) ? 0 : 1;
}
