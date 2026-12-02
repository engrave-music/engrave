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
#pragma once
#include <loia/box.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>

namespace kors::logger {
struct Stream {
    Stream();
    ~Stream();
    Stream(const Stream &) = delete;
    Stream &operator=(const Stream &) = delete;
    Stream &operator<<(bool);
    Stream &operator<<(char);
    Stream &operator<<(short);
    Stream &operator<<(unsigned short);
    Stream &operator<<(char16_t);
    Stream &operator<<(char32_t);
    Stream &operator<<(int);
    Stream &operator<<(unsigned int);
    Stream &operator<<(long);
    Stream &operator<<(unsigned long);
    Stream &operator<<(long long);
    Stream &operator<<(unsigned long long);
    Stream &operator<<(float);
    Stream &operator<<(double);
    Stream &operator<<(const void *);
    Stream &operator<<(const char *);
    Stream &operator<<(loia::StrView);

    // Exact match for byte strings (std::string, loia::String): a StrView conversion would be
    // ambiguous with the implicit std::string constructors of io::PathT and AsciiStringView.
    template <class S>
        requires requires(const S &s) {
            { s.data() } -> loia::SameAs<const char *>;
            { s.size() } -> loia::Integral;
        }
    Stream &operator<<(const S &text) {
        return *this << loia::StrView(text.data(), static_cast<loia::usize>(text.size()));
    }

    loia::String str() const;

private:
    struct Impl;
    loia::Box<Impl> impl_;
};
} // namespace kors::logger
