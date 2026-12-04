/*
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <loia/string.h>

namespace muse::appinfo {
// The engine's build metadata (generated engrave_version.h, read by one
// translation unit): the version as written into scores and the short Git
// revision of the build, empty when unknown.
const char *version_string();
loia::String revision();
} // namespace muse::appinfo