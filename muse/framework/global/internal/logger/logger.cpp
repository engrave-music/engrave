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
#include "global/logger.h"

#include <cstdarg>
#include <cstdio>

#include <loia/atomic.h>
#include <loia/fmt.h>
#include <loia/sync.h>
#include <loia/utility.h>

#include "global/asserts.h"

namespace muse::logger {
namespace {
loia::Atomic<Level> threshold{Level::Normal};
loia::Mutex<void> sink_mutex;

template <class T>
Stream &format_into(Stream &stream, loia::String &buf, T value) {
    loia::StrBuf tmp(loia::move(buf));
    loia::format_to(tmp, "{}", value);
    buf = tmp.take();
    return stream;
}
} // namespace

bool enabled(Level value) { return value != Level::Off && value <= threshold.load(loia::MemoryOrder::Relaxed); }

Logger *Logger::instance() {
    static Logger logger;
    return &logger;
}

void Logger::setLevel(Level value) { threshold.store(value, loia::MemoryOrder::Relaxed); }

LogInput::LogInput(loia::StrView type) : type_(type) {}

LogInput::~LogInput() {
    const auto lock = sink_mutex.lock();
    std::fprintf(stderr, "%.*s: %s\n", int(type_.size()), type_.data(), stream_.str().c_str());
}

Stream &LogInput::stream(const char *format, ...) {
    char buffer[2048]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return stream_ << buffer;
}

Stream &Stream::operator<<(bool value) {
    buf_.push_back(value ? '1' : '0');
    return *this;
}

Stream &Stream::operator<<(char value) {
    buf_.push_back(value);
    return *this;
}

Stream &Stream::operator<<(short value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(unsigned short value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(char16_t value) { return format_into(*this, buf_, static_cast<unsigned int>(value)); }

Stream &Stream::operator<<(char32_t value) { return format_into(*this, buf_, static_cast<unsigned int>(value)); }

Stream &Stream::operator<<(int value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(unsigned int value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(long value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(unsigned long value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(long long value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(unsigned long long value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(float value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(double value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(const void *value) { return format_into(*this, buf_, value); }

Stream &Stream::operator<<(const char *value) {
    if (value) buf_.append(loia::StrView(value));
    return *this;
}

Stream &Stream::operator<<(loia::StrView value) {
    buf_.append(value);
    return *this;
}
} // namespace muse::logger

namespace muse::diagnostics {
bool assertion_diagnostics_enabled() { return muse::logger::enabled(muse::logger::Level::Normal); }

void assertion_failure(loia::StrView msg, const char *file, int line) {
    if (!assertion_diagnostics_enabled()) {
        return;
    }
    std::fprintf(stderr, "ASSERT FAILED: %.*s    %s:%d\n", int(msg.size()), msg.data(), file, line);
}
} // namespace muse::diagnostics
