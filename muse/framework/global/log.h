/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <assert.h> // IWYU pragma: export
#include <stdlib.h> // IWYU pragma: export

#include "global/asserts.h" // IWYU pragma: export
#include "logger.h"         // IWYU pragma: export

#ifndef CLASSFUNC
#define CLASSFUNC ""
#endif

#ifndef LOG_TAG
#define LOG_TAG CLASSFUNC
#endif

#define LOGE_T(tag) \
    if (muse::logger::enabled(muse::logger::Level::Normal)) muse::logger::LogInput("ERROR").stream
#define LOGW_T(tag) \
    if (muse::logger::enabled(muse::logger::Level::Normal)) muse::logger::LogInput("WARN").stream
#define LOGI_T(tag) \
    if (muse::logger::enabled(muse::logger::Level::Normal)) muse::logger::LogInput("INFO").stream
#define LOGD_T(tag) \
    if (muse::logger::enabled(muse::logger::Level::Debug)) muse::logger::LogInput("DEBUG").stream

#define LOGE LOGE_T(LOG_TAG)
#define LOGW LOGW_T(LOG_TAG)
#define LOGI LOGI_T(LOG_TAG)
#define LOGD LOGD_T(LOG_TAG)
#define LOGN \
    if constexpr (false) muse::logger::LogInput("DEBUG").stream

#define UNREACHABLE                                                   \
    do {                                                              \
        LOGE() << "\"UNREACHABLE    " << __FILE__ << ":" << __LINE__; \
        ASSERT_X("UNREACHABLE was reached");                          \
    } while (false)

#define MUSE_NOT_IMPLEMENTED LOGD() << "Not implemented!!"
#define MUSE_NOT_SUPPORTED LOGW() << "Not supported!!"
