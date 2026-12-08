#pragma once

#include <string>

#include <loia/expected.h>
#include <loia/string.h>

namespace music::test {

struct TestEnvironmentConfig {
    std::string assets_dir;
    std::string engraving_data_dir;
};

// Discover and initialize the test environment from command-line arguments,
// environment variables, compile-time definitions, or filesystem probes.
//
// Recognizes and removes test runner arguments from argc/argv so GoogleTest
// does not fail on unrecognized flags:
//   --assets=<dir>
//   --engraving-data=<dir>
//   --data-root=<dir>
// Also unquotes any --gtest_filter="..." arguments.
loia::Expected<void, loia::String> setup_test_environment(int *argc, char **argv);

// Explicit configuration entry point.
loia::Expected<void, loia::String> setup_test_environment(const TestEnvironmentConfig &config);

// Release test scores before destroying their engine context.
void teardown_test_environment();

// Path discovery helpers:
std::string find_assets_dir(const std::string &hint = "");
std::string find_engraving_data_dir(const std::string &hint = "");

} // namespace music::test
