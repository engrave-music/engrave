// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Pure-#define companion macro header for `engrave.base` (ZERO #include directives,
// ZERO C++ declarations). Consumers must `import engrave.base;` (and `import loia.core;`
// or `import loia;` for debug assert failure runtime).

#define CONCAT_IMPL(x, y) x##y
#define CONCAT(x, y) CONCAT_IMPL(x, y)
#define UNIQUE_VAR_NAME(prefix) CONCAT(prefix, __LINE__)

#if defined(NDEBUG)
#define MUSE_DETAIL_DEBUG_ASSERT(cond, expr_str) (static_cast<void>(0))
#else
#define MUSE_DETAIL_DEBUG_ASSERT(cond, expr_str) \
    (static_cast<bool>(cond) ? static_cast<void>(0) : ::loia::macro_rt::assert_fail(expr_str, __FILE__, __LINE__))
#endif
#define MUSE_DEBUG_ASSERT(cond) MUSE_DETAIL_DEBUG_ASSERT(cond, #cond)

// Formatting remains lazy even when a failed condition is checked in release.
#define MUSE_ASSERT_DIAGNOSTIC_IMPL(msg, stream_name)                                               \
    do {                                                                                            \
        if (::engrave::base::diagnostics::assertion_diagnostics_enabled()) {                        \
            ::engrave::base::logger::Stream stream_name;                                            \
            stream_name << msg;                                                                     \
            ::engrave::base::diagnostics::assertion_failure(stream_name.str(), __FILE__, __LINE__); \
        }                                                                                           \
    } while (false)

#define MUSE_ASSERT_DIAGNOSTIC(msg) MUSE_ASSERT_DIAGNOSTIC_IMPL(msg, UNIQUE_VAR_NAME(muse_assert_message_))

#define DO_ASSERT_X_IMPL(cond, msg, var_name)                           \
    {                                                                   \
        const bool var_name = static_cast<bool>(cond);                  \
        if (!(var_name)) {                                              \
            MUSE_ASSERT_DIAGNOSTIC(msg);                                \
            MUSE_DETAIL_DEBUG_ASSERT(var_name, #var_name " && " #cond); \
        }                                                               \
    }
#define DO_ASSERT_X(cond, msg) DO_ASSERT_X_IMPL(cond, msg, UNIQUE_VAR_NAME(do_assert_))

#define DO_ASSERT(cond) DO_ASSERT_X(cond, #cond)
#define ASSERT_X(msg) DO_ASSERT_X(false, msg)

#define IF_ASSERT_FAILED_X_IMPL(cond, msg, var_name)                \
    const bool var_name = static_cast<bool>(cond);                  \
    if (!(var_name)) {                                              \
        MUSE_ASSERT_DIAGNOSTIC(msg);                                \
        MUSE_DETAIL_DEBUG_ASSERT(var_name, #var_name " && " #cond); \
    }                                                               \
    if (!(var_name))

#define IF_ASSERT_FAILED_X(cond, msg) IF_ASSERT_FAILED_X_IMPL(cond, msg, UNIQUE_VAR_NAME(if_assert_failed_))
#define IF_ASSERT_FAILED(cond) IF_ASSERT_FAILED_X(cond, #cond)

#define IF_FAILED_IMPL(cond, var_name)                                              \
    const bool var_name = static_cast<bool>(cond);                                  \
    if (!(var_name)) {                                                              \
        ::engrave::base::diagnostics::assertion_failure(#cond, __FILE__, __LINE__); \
    }                                                                               \
    if (!(var_name))

#define IF_FAILED(cond) IF_FAILED_IMPL(cond, UNIQUE_VAR_NAME(if_failed_))

#ifndef CLASSFUNC
#define CLASSFUNC ""
#endif

#ifndef LOG_TAG
#define LOG_TAG CLASSFUNC
#endif

#define LOGE_T(tag) \
    if (::engrave::base::logger::enabled(::engrave::base::logger::Level::Normal)) ::engrave::base::logger::LogInput("ERROR").stream
#define LOGW_T(tag) \
    if (::engrave::base::logger::enabled(::engrave::base::logger::Level::Normal)) ::engrave::base::logger::LogInput("WARN").stream
#define LOGI_T(tag) \
    if (::engrave::base::logger::enabled(::engrave::base::logger::Level::Normal)) ::engrave::base::logger::LogInput("INFO").stream
#define LOGD_T(tag) \
    if (::engrave::base::logger::enabled(::engrave::base::logger::Level::Debug)) ::engrave::base::logger::LogInput("DEBUG").stream

#define LOGE LOGE_T(LOG_TAG)
#define LOGW LOGW_T(LOG_TAG)
#define LOGI LOGI_T(LOG_TAG)
#define LOGD LOGD_T(LOG_TAG)
#define LOGN \
    if constexpr (false) ::engrave::base::logger::LogInput("DEBUG").stream

#define UNREACHABLE                                                   \
    do {                                                              \
        LOGE() << "\"UNREACHABLE    " << __FILE__ << ":" << __LINE__; \
        ASSERT_X("UNREACHABLE was reached");                          \
    } while (false)

#define MUSE_NOT_IMPLEMENTED LOGD() << "Not implemented!!"
#define MUSE_NOT_SUPPORTED LOGW() << "Not supported!!"

#define DECLARE_FLAGS(Name, Enum) using Name = ::engrave::base::Flags<Enum>;

#define DECLARE_OPERATORS_FOR_FLAGS(Name)                                                                        \
    constexpr inline ::engrave::base::Flags<Name::enum_type> operator|(Name::enum_type f1, Name::enum_type f2) { \
        return ::engrave::base::Flags<Name::enum_type>(f1) | f2;                                                 \
    }
