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

#include <atomic>
#include <cstdarg>
#include <cstdio>

#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/sync.h>

#include "logstream.h"

namespace kors::logger {
namespace {
std::atomic<Level> threshold{Level::Normal};
loia::Mutex<void> sinkMutex;
} // namespace

bool enabled(Level value) { return value != Level::Off && value <= threshold.load(std::memory_order_relaxed); }

Logger *Logger::instance() {
    static Logger logger;
    return &logger;
}

Logger::~Logger() { clearDests(); }

void Logger::setLevel(Level value) { threshold.store(value, std::memory_order_relaxed); }

Level Logger::level() const { return threshold.load(std::memory_order_relaxed); }

bool Logger::isLevel(Level value) const { return enabled(value); }

void Logger::addDest(LogDest *dest) {
    const auto lock = sinkMutex.lock();
    m_dests.push_back(dest);
}

void Logger::removeDest(LogDest *dest) {
    const auto lock = sinkMutex.lock();
    for (size_t i = 0; i < m_dests.size();) {
        if (m_dests[i] == dest) {
            m_dests.erase(m_dests.begin() + i);
        } else {
            ++i;
        }
    }
}

void Logger::clearDests() {
    const auto lock = sinkMutex.lock();
    for (auto *dest : m_dests) delete dest;
    m_dests.clear();
}

void Logger::write(const LogMsg &msg) {
    const auto lock = sinkMutex.lock();
    if (m_dests.empty()) {
        std::fprintf(stderr, "%.*s: %s\n", int(msg.type.size()), msg.type.data(), msg.message.c_str());
    } else
        for (auto *dest : m_dests) dest->write(msg);
}

std::string LogLayout::output(const LogMsg &msg) const {
    std::string result = m_format;
    auto replace = [&](loia::StrView key, loia::StrView value) {
        size_t pos = 0;
        while ((pos = result.find(key.data(), pos, key.size())) != std::string::npos) {
            result.replace(pos, key.size(), value.data(), value.size());
            pos += value.size();
        }
    };
    replace("${type}", msg.type);
    replace("${tag}", msg.tag);
    replace("${message}", msg.message);
    return result;
}

LogInput::LogInput(loia::StrView type, loia::StrView tag, Color) : m_type(type), m_tag(tag) {}

LogInput::~LogInput() { Logger::instance()->write({m_type, m_tag, m_stream.str()}); }

Stream &LogInput::stream(const char *format, ...) {
    char buffer[2048]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return m_stream << buffer;
}

struct Stream::Impl {
    loia::StrBuf buf;
};

Stream::Stream() : m_impl(loia::make_box<Impl>()) {}

Stream::~Stream() = default;

std::string Stream::str() const {
    const loia::StrView v = m_impl->buf.view();
    return std::string(v.data(), v.size());
}

Stream &Stream::operator<<(bool value) {
    m_impl->buf.push_back(value ? '1' : '0');
    return *this;
}

Stream &Stream::operator<<(char value) {
    m_impl->buf.push_back(value);
    return *this;
}

Stream &Stream::operator<<(short value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned short value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(char16_t value) {
    loia::format_to(m_impl->buf, "{}", static_cast<unsigned int>(value));
    return *this;
}

Stream &Stream::operator<<(char32_t value) {
    loia::format_to(m_impl->buf, "{}", static_cast<unsigned int>(value));
    return *this;
}

Stream &Stream::operator<<(int value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned int value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(long value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned long value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(long long value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(unsigned long long value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(float value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(double value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(const void *value) {
    loia::format_to(m_impl->buf, "{}", value);
    return *this;
}

Stream &Stream::operator<<(const char *value) {
    if (value) m_impl->buf.append(loia::StrView(value));
    return *this;
}

Stream &Stream::operator<<(const std::string &value) {
    m_impl->buf.append(value.data(), value.size());
    return *this;
}

Stream &Stream::operator<<(loia::StrView value) {
    m_impl->buf.append(value);
    return *this;
}
} // namespace kors::logger

// SPDX-License-Identifier: GPL-3.0-only
#include <cstdio>

#include "asserts.h"

namespace muse::diagnostics {
bool assertion_diagnostics_enabled() { return kors::logger::enabled(kors::logger::Level::Normal); }

void assertion_failure(loia::StrView msg, const char *file, int line) {
    if (!assertion_diagnostics_enabled()) {
        return;
    }
    std::fprintf(stderr, "ASSERT FAILED: %.*s    %s:%d\n", int(msg.size()), msg.data(), file, line);
}
} // namespace muse::diagnostics
