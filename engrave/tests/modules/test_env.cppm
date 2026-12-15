// SPDX-License-Identifier: GPL-3.0-only
export module engrave.test_env;

import loia;

export namespace engrave::runtime::test {

struct TestEnvironmentConfig {
    loia::String assets_dir;
    loia::String engraving_data_dir;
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
loia::String find_assets_dir(loia::StrView hint = {});
loia::String find_engraving_data_dir(loia::StrView hint = {});

} // namespace engrave::runtime::test
