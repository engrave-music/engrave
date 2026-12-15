module engrave.iex.guitarpro;

import loia;

namespace engrave::io::guitarpro {
loia::Pair<int, GPRhythm::RhytmType> GPBeat::lenth() const {
    if (!rhythm) {
        return {0, GPRhythm::RhytmType::QUARTER};
    }
    return (*rhythm)->length();
}

GPRhythm::Tuplet GPBeat::tuplet() const {
    if (!rhythm) {
        return {};
    }
    return (*rhythm)->tuplet();
}

void GPBeat::add_harmonic_mark_type(GPBeat::HarmonicMarkType type) {
    switch (type) {
        case GPBeat::HarmonicMarkType::ARTIFICIAL: harmonic_mark_info.artificial = true; break;
        case GPBeat::HarmonicMarkType::PINCH: harmonic_mark_info.pinch = true; break;
        case GPBeat::HarmonicMarkType::TAP: harmonic_mark_info.tap = true; break;
        case GPBeat::HarmonicMarkType::SEMI: harmonic_mark_info.semi = true; break;
        case GPBeat::HarmonicMarkType::FEED_BACK: harmonic_mark_info.feedback = true; break;
        case GPBeat::HarmonicMarkType::NONE: break;
    }
}

void GPBeat::sort_gp_notes() { loia::sort(notes_value.begin(), notes_value.end(), compare_pitch); }
} // namespace engrave::io::guitarpro
