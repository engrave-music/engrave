#pragma once

#include <loia/utility.h>

namespace mu::iex::guitarpro {
struct GPRhythm {
    enum class RhytmType { SIXTY_FOURTH, THIRTY_SECOND, SIXTEENTH, EIGHTH, QUARTER, HALF, WHOLE };

    struct Tuplet {
        int num{-1};
        int denom{-1};
    };

    inline void set_rhytm(RhytmType t) { rhythm = t; }

    inline loia::Pair<int, RhytmType> length() const { return {dot_count_value, rhythm}; }

    inline RhytmType type() const { return rhythm; }

    inline void set_tuplet(Tuplet t) { tuplet_value = t; }

    inline Tuplet tuplet() const { return tuplet_value; }

    inline void set_dot_count(int c) { dot_count_value = c; }

    inline int dot_count() const { return dot_count_value; }

private:
    RhytmType rhythm{RhytmType::WHOLE};
    Tuplet tuplet_value;
    int dot_count_value{0};
};
} // namespace mu::iex::guitarpro
