// SPDX-License-Identifier: GPL-3.0-only

#include <stdio.h>

#include <loia/macros/test.h>

#include "engrave/base/macros/global.h"
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

import loia;
import loia.test;
import muse.global;
import engrave.fs;
import engrave.engraving.dom;

namespace {

#if defined(_WIN32)
int dup_fd(int fd) { return _dup(fd); }

int dup_fd_onto(int from, int to) { return _dup2(from, to); }

int close_fd(int fd) { return _close(fd); }

int fd_of(FILE *stream) { return _fileno(stream); }
#else
int dup_fd(int fd) { return ::dup(fd); }

int dup_fd_onto(int from, int to) { return ::dup2(from, to); }

int close_fd(int fd) { return ::close(fd); }

int fd_of(FILE *stream) { return ::fileno(stream); }
#endif

// Redirects the CRT stderr descriptor (what the logger writes to) into a temporary file until take() or destruction.
class StderrCapture {
public:
    StderrCapture() {
        const auto temp = engrave::fs::temp_directory_path();
        if (!temp) return;
        path_ = engrave::fs::join(*temp, loia::format("engrave-diagnostics-{}.stderr", loia::SteadyClock::now().since_epoch().as_ns()));
        sink_ = fopen(path_.c_str(), "wb");
        if (!sink_) return;
        fflush(stderr);
        saved_ = dup_fd(fd_of(stderr));
        if (saved_ < 0 || dup_fd_onto(fd_of(sink_), fd_of(stderr)) < 0) restore();
    }

    StderrCapture(const StderrCapture &) = delete;
    StderrCapture &operator=(const StderrCapture &) = delete;

    ~StderrCapture() {
        restore();
        if (sink_) fclose(sink_);
        if (!path_.empty()) loia::ignore = engrave::fs::remove(path_);
    }

    [[nodiscard]] loia::String take() {
        restore();
        if (sink_) {
            fclose(sink_);
            sink_ = nullptr;
        }
        auto text = engrave::fs::read_file_string(path_);
        return text ? loia::move(*text) : loia::String{};
    }

private:
    void restore() {
        if (saved_ < 0) return;
        fflush(stderr);
        dup_fd_onto(saved_, fd_of(stderr));
        close_fd(saved_);
        saved_ = -1;
    }

    loia::String path_;
    FILE *sink_ = nullptr;
    int saved_ = -1;
};

} // namespace

TEST("Diagnostics/DisabledMessagesDoNotEvaluateOperands") {
    engrave::base::logger::set_level(engrave::base::logger::Level::Off);
    int calls = 0;
    LOGE() << ++calls;
    LOGD() << ++calls;
    LOGN() << ++calls;
    engrave::base::logger::set_level(engrave::base::logger::Level::Normal);
    CHECK(calls == 0);
}

TEST("Diagnostics/UsesStderrAndPreservesUnicode") {
    StderrCapture capture;
    LOGE("%s", "UTF-8: ") << loia::String("\u97f3\u697d");
    CHECK(capture.take() == "ERROR: UTF-8: \xe9\x9f\xb3\xe6\xa5\xbd\n");
}

TEST("Diagnostics/AssertionsEvaluateOnceAndRetainReleaseRecovery") {
    int calls = 0;
    DO_ASSERT(++calls == 1);
    CHECK(calls == 1);
#ifdef NDEBUG
    StderrCapture capture;
    const char *message = "chain ";
    IF_ASSERT_FAILED_X(++calls == 99, message << calls) { ++calls; }
    const auto captured = capture.take();
    CHECK(calls == 3);
    CHECK(captured.contains("chain 2"));
#endif
}

TEST("Diagnostics/DisabledAssertionMessagesRemainLazy") {
#ifdef NDEBUG
    engrave::base::logger::set_level(engrave::base::logger::Level::Off);
    int conditions = 0;
    int messages = 0;
    int recoveries = 0;
    StderrCapture capture;
    DO_ASSERT_X(++conditions == 99, ++messages);
    IF_ASSERT_FAILED_X(++conditions == 99, ++messages) { ++recoveries; }
    const auto output = capture.take();
    engrave::base::logger::set_level(engrave::base::logger::Level::Normal);
    CHECK(conditions == 2);
    CHECK(messages == 0);
    CHECK(recoveries == 1);
    CHECK(output.empty());
#endif
}

TEST("Diagnostics/LayoutFieldChecksOnlyUninitializedReads") {
    engrave::score::LdField<int> field("test-field", 7);
    StderrCapture capture;
    CHECK(field.value(engrave::score::LdAccess::MAYBE_NOTINITED) == 7);
    field = 42;
    CHECK(field.value() == 42);
    field.reset();
    CHECK(field.value() == 7);
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
    CHECK(capture.take() == "ERROR: BAD ACCESS to: test-field\n");
#else
    CHECK(capture.take().empty());
#endif
}
