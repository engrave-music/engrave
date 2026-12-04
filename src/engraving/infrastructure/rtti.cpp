#include "rtti.h"

#include <loia/string.h>

#include "global/asserts.h"

namespace mu::engraving {
void report_bad_cast(const char *from, const char *to, const char *file, int line) {
    muse::diagnostics::assertion_failure(loia::String("[BAD CAST] from: ") + from + ", to: " + to, file, line);
}
} // namespace mu::engraving
