#pragma once

#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace mu::iex::guitarpro {
struct GPTrack {
    struct RSE {
        float pan{0};
        float volume{0};
        float chorus{0};
        float reverb{0};
        float phase{0};
        float tremolo{0};
    };

    struct StaffProperties {
        int fret_count{24};
        int capo_fret{0};
        loia::Vec<int> tuning;
        bool use_flats{false};
        bool ignore_flats{false};
    };

    struct InstrumentString {
        int num{0};
        int tunning{0};
    };

    struct Diagram {
        int id{0};
        loia::String name;
        int string_count{0};
        int fret_count{0};
        int base_fret{0};
        loia::BTreeMap<int, int> frets;
        // there are some other tags
        // which cant be used in MU
    };

    struct Sound {
        int programm{0};
        loia::String name;
        loia::String label;
        loia::String path;
        loia::String role;
    };

    struct SoundAutomation {
        loia::String type;
        loia::String value;
        int bar = 0;
        bool linear = 0;
        float position = 0;
    };

    inline GPTrack(int idx) : idx_value(idx) {}

    ~GPTrack() = default;

    inline void set_name(const loia::String &n) { name_value = n; }

    inline loia::String name() const { return name_value; }

    inline void set_short_name(const loia::String &s) { short_name_value = s; }

    inline loia::String short_name() const { return short_name_value; }

    inline void set_instrument(const loia::String &s) { instrument_value = s; }

    inline loia::String instrument() const { return instrument_value; }

    inline void set_rse(const RSE &r) { rse_value = r; }

    inline const RSE &rse() const { return rse_value; }

    inline void set_programm(int pr) { programm_value = pr; }

    inline int programm() const { return programm_value; }

    inline void set_midi_channel(int ch) { midi_channel_value = ch; }

    inline int midi_channel() const { return midi_channel_value; }

    inline void set_is_guitar(bool arg) { is_guitar_value = arg; }

    inline bool is_guitar() const { return is_guitar_value; }

    inline void set_staff_properties(const StaffProperties &st) { staff_properties_value = st; }

    inline const StaffProperties &staff_properties() const { return staff_properties_value; }

    void add_sound(Sound sound);

    struct SoundAutomationPos {
        int bar = 0;
        float pos = 0;

        inline bool operator<(const SoundAutomationPos &other) const noexcept {
            if (bar != other.bar) return bar < other.bar;
            return pos < other.pos;
        }
    };

    inline void add_sound_automation(SoundAutomation val) { automations.emplace(SoundAutomationPos{val.bar, val.position}, val); }

    inline const loia::HashMap<loia::String, Sound> &sounds() const { return sounds_value; }

    inline const loia::BTreeMap<SoundAutomationPos, SoundAutomation> &sound_automations() const { return automations; }

    inline loia::Vec<InstrumentString> strings() const {
        loia::Vec<InstrumentString> ss;
        for (loia::usize i = 0; i < staff_properties_value.tuning.size(); ++i) {
            ss.push_back({static_cast<int>(i + 1), staff_properties_value.tuning[i]});
        }

        return ss;
    }

    inline void set_staff_count(loia::usize n) { staff_count_value = n; }

    inline loia::usize staff_count() const { return staff_count_value; }

    inline void set_transpose(int t) { transpose_value = t; }

    inline int transpose() const { return transpose_value; }

    inline void add_diagram(loia::Pair<int, Diagram> &&d) { diagrams.insert(loia::move(d)); }

    inline const loia::HashMap<int, Diagram> &diagram() const { return diagrams; }

    inline void set_lyrics(const loia::String &l) { lyrics_value = l; }

    inline const loia::String &lyrics() const { return lyrics_value; }

    inline void set_lyrics_offset(int n) { lyrics_offset_value = n; }

    inline int lyrics_offset() const { return lyrics_offset_value; }

    inline void set_line_count(int n) { line_count_value = n; }

    inline int line_count() const { return line_count_value; }

    inline int idx() const { return idx_value; }

protected:

    loia::String name_value;
    loia::String short_name_value;
    loia::String instrument_value;
    RSE rse_value;
    int programm_value{0};
    int midi_channel_value{0};
    bool is_guitar_value{false};
    int idx_value{-1};
    loia::usize staff_count_value{1};
    StaffProperties staff_properties_value;
    loia::HashMap<loia::String, Sound> sounds_value;
    loia::BTreeMap<SoundAutomationPos, SoundAutomation> automations;
    int transpose_value{0};
    loia::HashMap<int, Diagram> diagrams;
    loia::String lyrics_value;
    int lyrics_offset_value = {0};
    int line_count_value{5}; // for percussion lines
};
} // namespace mu::iex::guitarpro
