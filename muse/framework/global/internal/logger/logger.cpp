/*
MIT License

Copyright (c) 2020 Igor Korsukov

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#include "logger.h"

#include <cstdarg>
#include <cstdio>

#include <loia/atomic.h>
#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/sync.h>

#include "global/asserts.h"
#include "logstream.h"

namespace kors::logger {
namespace {
loia::Atomic<Level> threshold{Level::Normal};
loia::Mutex<void> sink_mutex;
} // namespace

bool enabled(Level value) { return value != Level::Off && value <= threshold.load(loia::MemoryOrder::Relaxed); }

Logger *Logger::instance() {
    static Logger logger;
    return &logger;
}

void Logger::setLevel(Level value) { threshold.store(value, loia::MemoryOrder::Relaxed); }

void Logger::write(const LogMsg &msg) {
    const auto lock = sink_mutex.lock();
    std::fprintf(stderr, "%.*s: %s\n", int(msg.type.size()), msg.type.data(), msg.message.c_str());
}

LogInput::LogInput(loia::StrView type, loia::StrView tag, Color) : type_(type), tag_(tag) {}

LogInput::~LogInput() { Logger::instance()->write({type_, tag_, stream_.str()}); }

Stream &LogInput::stream(const char *format, ...) {
    char buffer[2048]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return stream_ << buffer;
}

struct Stream::Impl {
    loia::StrBuf buf;
};

Stream::Stream() : impl_(loia::make_box<Impl>()) {}

Stream::~Stream() = default;

loia::String Stream::str() const { return loia::String(impl_->buf.view()); }

Stream &Stream::operator<<(bool value) {
    impl_->buf.push_back(value ? '1' : '0');
    return *this;
}

Stream &Stream::operator<<(char value) {
    impl_->buf.push_back(value);
    return *this;
}

Stream &Stream::operator<<(short value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned short value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(char16_t value) {
    loia::format_to(impl_->buf, "{}", static_cast<unsigned int>(value));
    return *this;
}

Stream &Stream::operator<<(char32_t value) {
    loia::format_to(impl_->buf, "{}", static_cast<unsigned int>(value));
    return *this;
}

Stream &Stream::operator<<(int value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned int value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(long value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned long value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(long long value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned long long value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(float value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(double value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(const void *value) {
    loia::format_to(impl_->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(const char *value) {
    if (value) impl_->buf.append(loia::StrView(value));
    return *this;
}

Stream &Stream::operator<<(loia::StrView value) {
    impl_->buf.append(value);
    return *this;
}
} // namespace kors::logger

namespace muse::diagnostics {
bool assertion_diagnostics_enabled() { return kors::logger::enabled(kors::logger::Level::Normal); }

void assertion_failure(loia::StrView msg, const char *file, int line) {
    if (!assertion_diagnostics_enabled()) {
        return;
    }
    std::fprintf(stderr, "ASSERT FAILED: %.*s    %s:%d\n", int(msg.size()), msg.data(), file, line);
}
} // namespace muse::diagnostics
