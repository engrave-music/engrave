// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <engrave/export_warning.h>
#include <engrave/testing/write470.h>

namespace engrave::testing {
inline thread_local Write470Progress progress;
} // namespace engrave::testing

namespace engrave::write470 {
inline thread_local loia::Optional<ExportWarning> warning_identity_test_fault;
} // namespace engrave::write470
