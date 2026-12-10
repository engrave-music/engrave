#pragma once

#include <loia/bitset.h>
#include <loia/box.h>
#include <loia/string.h>

namespace mu::iex::guitarpro {
struct GPNote {
    enum class TieType { NONE, START, MEDIATE, END };
    enum class VibratoType { NONE, SLIGHT, WIDE };
    enum class Ornament { NONE, LOWER_MORDENT, UPPER_MORDENT, INVERTED_TURN, TURN };
    enum class HammerOn { NONE, START, END };

    enum class PickScrape { NONE, DOWN, UP };

    struct Harmonic {
        enum class Type { NONE, NATURAL, ARTIFICIAL, PINCH, TAP, SEMI, FEED_BACK, TYPES };
        float fret{0};
        Type type{Type::NONE};

        static inline bool is_artificial(Type type) {
            return type == Type::ARTIFICIAL || type == Type::PINCH || type == Type::TAP || type == Type::SEMI || type == Type::FEED_BACK;
        }
    };

    struct MidiPitch {
        int midi{-1};
        int string{-1};
        int fret{-1};
        int octave{-1};
        int tone{0};
        int element{0};
        int variation{-1};
    };

    struct Bend {
        float destination_offset{-1};
        float destination_value{-1};
        float middle_offset1{-1};
        float middle_offset2{-1};
        float middle_value{-1};
        float origin_offset{-1};
        float origin_value{-1};

        inline bool is_empty() const {
            return destination_value == -1 && destination_offset == -1 && middle_value == -1 && middle_offset1 == -1 &&
                   middle_offset2 == -1 && origin_offset == -1 && origin_value == -1;
        }
    };

    struct Trill {
        int auxillary_fret{-1};
        int speed{-1};
    };

    inline void set_tie_type(GPNote::TieType t) { tie = t; }

    inline void set_midi(int m) { midi_pitch_value.midi = m; }

    inline int midi() const { return midi_pitch_value.midi; }

    inline void set_string(int s) { midi_pitch_value.string = s; }

    inline int string() const { return midi_pitch_value.string; }

    inline void set_fret(int f) { midi_pitch_value.fret = f; }

    inline int fret() const { return midi_pitch_value.fret; }

    inline void set_octave(int o) { midi_pitch_value.octave = o; }

    inline void set_tone(int t) { midi_pitch_value.tone = t; }

    inline void set_variation(int t) { midi_pitch_value.variation = t; }

    inline void set_element(int t) { midi_pitch_value.element = t; }

    inline void set_accidental(int acc) { accidental_value = acc; }

    inline int accidental() const { return accidental_value; }

    inline void set_harmonic_fret(float f) { harmonic_value.fret = f; }

    inline void set_harmonic_type(Harmonic::Type t) { harmonic_value.type = t; }

    inline const Harmonic &harmonic() const { return harmonic_value; }

    inline void set_let_ring(bool lr) { let_ring_value = lr; }

    inline bool let_ring() const { return let_ring_value; }

    inline void set_palm_mute(bool pm) { palm_muted = pm; }

    inline bool palm_mute() const { return palm_muted; }

    inline const MidiPitch &midi_pitch() const { return midi_pitch_value; }

    inline TieType tie_type() const { return tie; }

    inline void set_bend(loia::Box<Bend> &&b) { bend_value = loia::move(b); }

    inline const Bend *bend() const { return bend_value ? bend_value->get() : nullptr; }

    inline void set_ghost_note(bool b) { ghost_note_value = b; }

    inline bool ghost_note() const { return ghost_note_value; }

    inline void set_mute(bool m) { muted_value = m; }

    //! muted = dead note
    inline bool muted() const { return muted_value; }

    inline void set_right_hand_tapping(bool t) { right_hand_tapping_value = t; }

    inline bool right_hand_tapping() const { return right_hand_tapping_value; }

    inline void set_left_hand_tapped(bool v) { left_hand_tapped_value = v; }

    inline bool left_hand_tapped() const { return left_hand_tapped_value; }

    inline void set_accent(const loia::BitSet<4> &b) { accent = b; }

    inline void set_accent(loia::u64 mask) { accent = bitset_from_mask<4>(mask); }

    inline const loia::BitSet<4> &accents() const { return accent; }

    inline void set_slides(const loia::BitSet<6> &s) { slides_value = s; }

    inline void set_slides(loia::u64 mask) { slides_value = bitset_from_mask<6>(mask); }

    inline const loia::BitSet<6> &slides() const { return slides_value; }

    inline void set_left_fingering(const loia::String &ch) { left_fingering_value = ch; }

    inline const loia::String &left_fingering() const { return left_fingering_value; }

    inline void set_right_fingering(const loia::String &ch) { right_fingering_value = ch; }

    inline const loia::String &right_fingering() const { return right_fingering_value; }

    inline void set_show_string_number(bool show) { show_string_number_ = show; }

    inline bool show_string_number() const { return show_string_number_; }

    inline void set_vibrato_type(VibratoType v) { vibrato = v; }

    inline VibratoType vibrato_type() const { return vibrato; }

    inline void set_trill_fret(int fr) { trill_value.auxillary_fret = fr; }

    inline void set_trill_speed(int tr) { trill_value.speed = tr; }

    inline Trill trill() const { return trill_value; }

    inline void set_ornament(Ornament o) { ornament_value = o; }

    inline Ornament ornament() const { return ornament_value; }

    inline void set_hammer_on(HammerOn h) { hammer = h; }

    inline HammerOn hammer_on() const { return hammer; }

    inline void set_pick_scrape(PickScrape p) { pick_scrape_value = p; }

    inline PickScrape pick_scrape() const { return pick_scrape_value; }

    inline void set_id(int id) { id_value = id; }

    inline int id() const { return id_value; }

    static constexpr int invalid_accidental = -10;

private:
    int id_value{-1};
    TieType tie{TieType::NONE};
    MidiPitch midi_pitch_value;

    int accidental_value = ::mu::iex::guitarpro::GPNote::invalid_accidental;
    Harmonic harmonic_value;
    loia::Optional<loia::Box<Bend>> bend_value;
    bool let_ring_value{false};
    bool palm_muted{false};
    bool ghost_note_value{false};
    bool muted_value{false};

    template <loia::usize N>
    static constexpr loia::BitSet<N> bitset_from_mask(loia::u64 mask) noexcept {
        loia::BitSet<N> bits;
        for (loia::usize i = 0; i < N; ++i) {
            if ((mask & (loia::u64{1} << i)) != 0) {
                bits.set(i);
            }
        }
        return bits;
    }

    //[0] - staccato, [1] - unknown, [2] - heavily accidental, [3] - accidental
    loia::BitSet<4> accent{};
    //[0] shifSlide, [1] - legatoSlide, [2] - slideDownWard, [3] - slidewUpWard, [4] - slideInFormBelow, [5] - slideInFormAbove,
    loia::BitSet<6> slides_value{};
    loia::String left_fingering_value;
    loia::String right_fingering_value;
    VibratoType vibrato{VibratoType::NONE};
    Trill trill_value;
    Ornament ornament_value{Ornament::NONE};
    bool right_hand_tapping_value = false;
    bool left_hand_tapped_value = false;
    HammerOn hammer{HammerOn::NONE};
    PickScrape pick_scrape_value{PickScrape::NONE};
    bool show_string_number_ = false;
};
} // namespace mu::iex::guitarpro
