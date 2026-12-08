#pragma once

#include "../../dom/engravingobject.h"

namespace mu::engraving {
struct Chord;
struct TremoloSingleChord;
struct TremoloTwoChord;
} // namespace mu::engraving

namespace mu::engraving::compat {
struct TremoloCompat {
    DummyParentOr<Chord> parent;
    TremoloSingleChord *single = nullptr;
    TremoloTwoChord *two = nullptr;
};
} // namespace mu::engraving::compat
