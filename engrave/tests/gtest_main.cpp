#include <loia/io.h>
#include <loia/test.h>
#include <loia/vec.h>

#include "test_environment.h"

int main(int argc, char **argv) {
    if (auto err = music::test::setup_test_environment(&argc, argv); !err) {
        loia::eprintln("[test_environment] Initialization failed: {}", err.error().c_str());
        return 1;
    }

    // The tests share one engraving environment, so they run serially unless a later `-j` overrides this default.
    static char jobs_flag[] = "-j";
    static char jobs_value[] = "1";
    loia::Vec<char *> args;
    args.push_back(argv[0]);
    args.push_back(jobs_flag);
    args.push_back(jobs_value);
    for (int i = 1; i < argc; ++i) {
        args.push_back(argv[i]);
    }

    const int code = loia::test::run_all(static_cast<int>(args.size()), args.data());

    music::test::teardown_test_environment();

    return code;
}
