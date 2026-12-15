module;

#include "engrave_version.h"

module engrave.api.internal;

namespace engrave::runtime {
const char *engine_version() { return ENGRAVE_APP_VERSION; }
} // namespace engrave::runtime
