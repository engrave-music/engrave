// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave.score.dom;

namespace engrave::score {

loia::Vec<RhythmViolation> verify_structure(const MasterScore &master) { return verify_rhythm(master); }

} // namespace engrave::score
