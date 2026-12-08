#include <iostream>

#include <gtest/gtest.h>

#include "test_environment.h"

GTEST_API_ int main(int argc, char **argv) {
    if (auto err = music::test::setup_test_environment(&argc, argv); !err) {
        std::cerr << "[test_environment] Initialization failed: " << err.error().c_str() << '\n';
        return 1;
    }

    testing::InitGoogleTest(&argc, argv);
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    int code = RUN_ALL_TESTS();

    music::test::teardown_test_environment();

    return code;
}
