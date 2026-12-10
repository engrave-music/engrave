module engrave.engraving.dom:impl_rtti;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;

namespace mu::engraving {
void report_bad_cast(const char *from, const char *to, const char *file, int line) {
    muse::diagnostics::assertion_failure(loia::String("[BAD CAST] from: ") + from + ", to: " + to, file, line);
}
} // namespace mu::engraving
