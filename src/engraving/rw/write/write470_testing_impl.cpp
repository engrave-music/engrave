module engrave.testing;

import engrave.engraving.rw;
import muse.global;

namespace engrave::testing {
Write470Progress write470_progress() noexcept {
    auto result = progress;
    if (auto *budget = muse::io::active_write_budget) result.working_bytes = budget->charged;
    return result;
}
} // namespace engrave::testing
