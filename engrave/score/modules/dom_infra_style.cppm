/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

module;
#include <loia/macros/assert.h>

export module engrave.engraving.dom:infra_style;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;

export namespace engrave::score {

//---------------------------------------------------------
//   ImageStoreItem
//---------------------------------------------------------

struct ImageStoreItem {
    ImageStoreItem(loia::StrView p);
    void dereference(Image *);
    void reference(Image *);

    inline loia::Vec<loia::u8> &buffer() { return buffer_; }

    inline const loia::Vec<loia::u8> &buffer() const { return buffer_; }

    inline bool loaded() const { return !buffer_.empty(); }

    bool is_used(Score *) const;

    inline bool is_used() const { return !references_.empty(); }

    loia::String hash_name() const;

    inline const loia::Vec<loia::u8> &hash() const { return hash_; }

    inline const loia::String &type() const { return type_; }

    inline void set(loia::Span<const loia::u8> b, loia::Span<const loia::u8> h) {
        buffer_.assign(b);
        hash_.assign(h);
    }

private:

    loia::Vec<Image *> references_;
    loia::String type_; // image type (file extension)
    loia::Vec<loia::u8> buffer_;
    loia::Vec<loia::u8> hash_; // 16 byte content key of buffer_
};

//---------------------------------------------------------
//   ImageStore
//---------------------------------------------------------

struct ImageStore {
    ImageStore();
    ImageStore(const ImageStore &) = delete;
    ImageStore &operator=(const ImageStore &) = delete;
    ~ImageStore();

    ImageStoreItem *get_image(loia::StrView name) const;
    ImageStoreItem *add(loia::StrView name, loia::Span<const loia::u8>);
    void clear_unused();

    typedef loia::Vec<ImageStoreItem *> ItemList;
    typedef ItemList::iterator iterator;
    typedef ItemList::const_iterator const_iterator;

    inline iterator begin() { return items_.begin(); }

    inline const_iterator begin() const { return items_.begin(); }

    inline iterator end() { return items_.end(); }

    inline const_iterator end() const { return items_.end(); }

private:

    ItemList items_;
};

ImageStore &image_store();
} // namespace engrave::score

export namespace engrave::score {
//! NOTE The main format is MuseScore, is a zip archive with a specific structure
inline constexpr loia::StrView mscz = "mscz";

//! NOTE This is the automatically generated backup file.
inline constexpr loia::StrView mscz_backup = "mscz~";

//! NOTE Before MuseScore 4, MuseScore could save data in one xml file (excluding binary) with `.mscx` extension.
//! Starting from MuseScore 4, only the score domain model store to the `.mscx` file,
//! and other data, such as styles, chordlist, synthesizer settings, etc. are stored in separate files.
//! We can choose to save a `.mscx` file, in this case a folder with the same structure
//! as a zip container will be created (i.e. an unpacked zip container)
//! We can select `.mscx` to open, in this case it is now expected that it is in a folder
//! in which there are also other data, structured as in a zip container.
inline constexpr loia::StrView mscx = "mscx";

//! NOTE For testing purposes and some workflows of work with score, there is a need to store all data in one text file.
//! Therefore, a new file type has been introduced for this.
//! This is a XML file that stores all files from the ZIP container by concatenation (excluding binaries)
inline constexpr loia::StrView mscs = "mscs";

inline bool is_muse_score_file(loia::StrView suffix) {
    return suffix == ::engrave::score::mscz || suffix == ::engrave::score::mscx || suffix == ::engrave::score::mscs ||
           suffix == ::engrave::score::mscz_backup;
}

enum class MscIoMode : unsigned char { UNKNOWN = 0, ZIP, DIR, XML_FILE };

inline MscIoMode msc_io_mode_by_suffix(loia::StrView suffix) {
    if (suffix == ::engrave::score::mscz || suffix == ::engrave::score::mscz_backup) {
        return MscIoMode::ZIP;
    } else if (suffix == ::engrave::score::mscx) {
        return MscIoMode::DIR;
    } else if (suffix == ::engrave::score::mscs) {
        return MscIoMode::XML_FILE;
    }
    return MscIoMode::UNKNOWN;
}

inline loia::String suffix_lower(loia::StrView path) {
    const auto extension = loia::path::extension(path);
    if (extension.empty()) return {};
    loia::String suffix(extension.substr(1));
    for (char &c : suffix) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return suffix;
}

inline loia::String container_path(loia::StrView path) {
    if (suffix_lower(path) != mscx) return loia::String(path);
    const auto absolute = loia::fs::absolute(path);
    if (!absolute) return {};
    return loia::String(loia::path::parent(loia::path::lexically_normal(*absolute)));
}
} // namespace engrave::score

export namespace engrave::score {
struct Smufl {

    static bool init();

    struct Code {
        char32_t smufl_code = 0;
        char32_t music_sym_block_code = 0;

        inline bool is_valid() const { return smufl_code != 0 || music_sym_block_code != 0; }
    };

    static const Code code(SymId id);
    static char32_t smufl_code(SymId id);

private:

    static bool load_glyph_names_json();

    static loia::Array<Code, loia::usize(SymId::LAST_SYM) + 1> s_sym_id_codes;
};
} // namespace engrave::score

export namespace engrave::score {
const loia::Vec<Sid> &page_styles();

struct PageSizeGetAccessor {
    PageSizeGetAccessor(const MStyle &style);

    double width() const;
    double height() const;
    double printable_width() const;
    double even_top_margin() const;
    double even_bottom_margin() const;
    double even_left_margin() const;
    double odd_top_margin() const;
    double odd_bottom_margin() const;
    double odd_left_margin() const;
    double spatium() const;

private:
    const MStyle &style_;
};

struct PageSizeSetAccessor {
    PageSizeSetAccessor(MStyle &style);

    double width() const;
    double height() const;
    double printable_width() const;
    double even_top_margin() const;
    double even_bottom_margin() const;
    double even_left_margin() const;
    double odd_top_margin() const;
    double odd_bottom_margin() const;
    double odd_left_margin() const;
    double spatium() const;

    void set_width(double v);
    void set_height(double v);
    void set_printable_width(double v);
    void set_even_top_margin(double v);
    void set_even_bottom_margin(double v);
    void set_even_left_margin(double v);
    void set_odd_top_margin(double v);
    void set_odd_bottom_margin(double v);
    void set_odd_left_margin(double v);
    void set_twosided(double v);
    void set_spatium(double v);

private:
    MStyle &style_;
};
} // namespace engrave::score

export namespace engrave::score {

struct MStyle {
    inline MStyle() : revision_(next_content_revision()) {}

    // Changes on every write; copies keep it, so equal revisions mean equal values.
    inline loia::u64 revision() const noexcept { return revision_; }

    inline const PropertyValue &style_v(Sid idx) const { return value(idx); }

    inline Spatium style_s(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value(idx).value<Spatium>();
    }

    inline double style_absolute(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value_absolute(idx);
    }

    inline loia::String style_st(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::STRING);
        return value(idx).value<loia::String>();
    }

    inline bool style_b(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::BOOL);
        return value(idx).to_bool();
    }

    inline double style_d(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::REAL);
        return value(idx).to_real();
    }

    inline int style_i(Sid idx) const { /* can be int or enum, so no assert */ return value(idx).to_int(); }

    const PropertyValue &value(Sid idx) const;
    double value_absolute(Sid idx) const;

    void set(Sid idx, const PropertyValue &v);
    void clear(Sid idx);

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline void set_spatium(double v) { set(Sid::SPATIUM, v); }

    double default_spatium() const;

    bool is_default(Sid idx) const;

    inline bool has_explicit_value(Sid idx) const { return idx != Sid::NOSTYLE && values_[loia::usize(idx)].is_valid(); }

    void set_default_style_version(const int defaults_version);
    int default_style_version() const;

    bool read(engrave::base::io::IODevice *device, bool ign = false);
    void read(XmlReader &e, compat::ReadChordListHook *read_chord_list_hook, int msc_version);
    bool write(engrave::base::io::IODevice *device, bool transaction_snapshot = false);
    void save(XmlWriter &xml, bool optimize);
    void save_470(XmlWriter &xml, const write::Write470Features &features, bool force_show_one_instrument,
                  loia::Optional<loia::FnRef<void(XmlWriter &)>> write_inline_chord_list = loia::nullopt) const;
    static bool is_valid(engrave::base::io::IODevice *device);

    void precompute_values();

    static PType value_type(const Sid);
    static const char *value_name(const Sid);
    static Sid style_idx(loia::StrView name);

private:
    bool read_properties(XmlReader &);

    void apply_compat_style_vals(int msc_version);

    loia::Array<PropertyValue, loia::usize(Sid::STYLES)> values_;
    loia::Array<double, loia::usize(Sid::STYLES)> precomputed_values_;
    loia::u64 revision_;
};

loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);
} // namespace engrave::score

// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::score {

enum class Style470Disposition : loia::u8 {
    LEGACY,
    DROP_ALWAYS,
    CHECK_IF_JIANPU,
    CHECK_IF_NAMES,
    CHECK_IF_DASHED_BARS,
    CHECK_IF_LYRICS,
    CHECK_IF_LYRICS_AND_GRAND_STAFF,
    CHECK_IF_LYRICS_AND_VOCAL_STAVES,
    CHECK_IF_DYNAMICS_AND_VOCAL_STAVES,
    CHECK_IF_SLURS_EXPLICIT,
    CHECK_IF_TIES_EXPLICIT,
};

inline constexpr loia::usize style470_expected_sid_count = 2079;
inline constexpr loia::usize style470_five_only_count = 107;
inline constexpr loia::usize style470_legacy_count = style470_expected_sid_count - style470_five_only_count;

// Any Sid addition or reordering must update the 4.70 disposition table before bumping this count.
static_assert(static_cast<loia::usize>(Sid::STYLES) == style470_expected_sid_count,
              "Classify new Sid entries for 4.70 export in style470.h before updating style470_expected_sid_count.");
static_assert(static_cast<loia::usize>(Sid::JIANPU_DURATION_LINE_THICKNESS) + 1 == static_cast<loia::usize>(Sid::STYLES),
              "Appended Sid detected: classify its 4.70 disposition in style470.h.");

namespace detail {
consteval loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> build_style470_dispositions() {
    loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> table{};
    loia::usize five_only = 0;

    const auto set = [&](Sid sid, Style470Disposition disposition) {
        const auto idx = static_cast<loia::usize>(sid);
        if (idx >= table.size() || disposition == Style470Disposition::LEGACY || table[idx] != Style470Disposition::LEGACY) {
            loia::consteval_fail("invalid or duplicate 4.70 style disposition entry");
        }
        table[idx] = disposition;
        ++five_only;
    };

    // Styles already projected by part, bracket, and label conversions (71).
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_ALIGN_INCLUDE_GROUP_BRACKETS, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_VERTICAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HORIZONTAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::TEXT_FOR_UNISON_LABEL, Style470Disposition::DROP_ALWAYS);
    set(Sid::UNISON_LABEL_RESTATE_ON_NEW_SYSTEM, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_FOLLOW_INSTRUMENT_NUMERALS, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_INSTR_CHANGE_PLAYER_NUM, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_CHANGE_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::WINDS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::VOCALS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::STRINGS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::OTHERS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HOOK_LEN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_NAMES, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET, Style470Disposition::DROP_ALWAYS);
    set(Sid::ENABLE_STAVE_SHARING, Style470Disposition::DROP_ALWAYS);
    set(Sid::ALLOW_VOICE_CROSSING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_OFFSET, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_OFFSET_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_PLACEMENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_ABOVE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_BELOW, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_MUSICAL_SYMBOL_SIZE, Style470Disposition::DROP_ALWAYS);

    // Feature-gated 5.0-only styles (36).
    set(Sid::INSTRUMENT_NAMES_ALIGN_LONG, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_ALIGN_SHORT, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_STACK_VERTICALLY, Style470Disposition::CHECK_IF_NAMES);

    set(Sid::DASH_BAR_WIDTH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_DASH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_GAP, Style470Disposition::CHECK_IF_DASHED_BARS);

    set(Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF, Style470Disposition::CHECK_IF_LYRICS_AND_GRAND_STAFF);
    set(Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_LYRICS_AND_VOCAL_STAVES);
    set(Sid::LYRICS_STACKING_ORDER, Style470Disposition::CHECK_IF_LYRICS);
    set(Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_DYNAMICS_AND_VOCAL_STAVES);

    set(Sid::MASK_SLURS, Style470Disposition::CHECK_IF_SLURS_EXPLICIT);
    set(Sid::MASK_TIES, Style470Disposition::CHECK_IF_TIES_EXPLICIT);

    set(Sid::JIANPU_NUMBER_FONT_FACE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_LINE_SPACING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SPATIUM_DEPENDENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_STYLE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_ALIGN, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_OFFSET, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_TYPE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_PADDING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_WIDTH, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_ROUND, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_FG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_BG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_POSITION, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_MUSICAL_SYMBOL_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_VOICE_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_RADIUS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DURATION_LINE_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);

    if (five_only != style470_five_only_count) {
        loia::consteval_fail("4.70 five-only style count mismatch");
    }
    return table;
}
} // namespace detail

inline constexpr loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> style470_dispositions =
    detail::build_style470_dispositions();

static_assert(style470_dispositions.size() == static_cast<loia::usize>(Sid::STYLES));

[[nodiscard]] constexpr Style470Disposition style470_disposition(Sid sid) noexcept {
    if (sid == Sid::NOSTYLE || static_cast<loia::usize>(sid) >= style470_dispositions.size()) {
        return Style470Disposition::LEGACY;
    }
    return style470_dispositions[static_cast<loia::usize>(sid)];
}

[[nodiscard]] constexpr bool is_legacy_style_470(Sid sid) noexcept { return style470_disposition(sid) == Style470Disposition::LEGACY; }

bool style_sid_is_470_compatible(const MStyle &style, Sid sid, const write::Write470Features &features);
bool is_style_470_compatible(const MStyle &style, const write::Write470Features &features);
loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);

} // namespace engrave::score

export namespace engrave::score {

struct OffsetSids {
    Sid above = Sid::NOSTYLE;
    Sid below = Sid::NOSTYLE;
};

enum class TextStylePropertyType : char {
    UNDEFINED = 0,
    FONT_FACE,
    FONT_SIZE,
    LINE_SPACING,
    SIZE_SPATIUM_DEPENDENT,
    FONT_STYLE,
    COLOR,
    TEXT_ALIGN,
    OFFSET,
    FRAME_TYPE,
    FRAME_PADDING,
    FRAME_WIDTH,
    FRAME_ROUND,
    FRAME_BORDER_COLOR,
    FRAME_FILL_COLOR,
    MUSICAL_SYMBOLS_SCALE,
    MUSICAL_SYMBOLS_SIZE,
    POSITION
};

struct TextStyleProperty {
    TextStylePropertyType type;
    Sid sid;
    Pid pid;
};

inline constexpr loia::usize text_style_size = 16;

struct TextStyle {
    loia::Array<TextStyleProperty, ::engrave::score::text_style_size> properties;
    OffsetSids offset_sids;

    inline auto begin() { return properties.begin(); }

    inline auto end() { return properties.end(); }

    inline auto begin() const { return properties.begin(); }

    inline auto end() const { return properties.end(); }

    inline auto size() const { return properties.size(); }

    inline auto &operator[](loia::usize i) { return properties[i]; }

    inline const auto &operator[](loia::usize i) const { return properties[i]; }

    inline auto &at(loia::usize i) {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }

    inline const auto &at(loia::usize i) const {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }
};

const TextStyle *text_style(TextStyleType);
const loia::Vec<TextStyleType> &all_text_styles();
const loia::Vec<TextStyleType> &editable_text_styles();
const loia::Vec<TextStyleType> &primary_text_styles();
} // namespace engrave::score

export namespace engrave::score {
struct MscReader {

    struct Params {
        engrave::base::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
    };

    MscReader() = default;
    MscReader(const Params &params);
    ~MscReader();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool is_container() const;
    bool has_error() const;

    loia::Vec<loia::u8> read_style_file() const;
    loia::Vec<loia::u8> read_score_file() const;

    loia::Vec<loia::String> excerpt_file_names() const;
    loia::Vec<loia::u8> read_excerpt_style_file(const loia::String &excerpt_file_name) const;
    loia::Vec<loia::u8> read_excerpt_file(const loia::String &excerpt_file_name) const;

    loia::Vec<loia::u8> read_chord_list_file() const;

    loia::Vec<loia::String> image_file_names() const;
    loia::Vec<loia::u8> read_image_file(const loia::String &file_name) const;

    loia::Vec<loia::u8> read_automation_json_file() const;

private:

    struct ZipFileReader {
        ~ZipFileReader();
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        bool has_error() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        engrave::base::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<engrave::base::io::Buffer>> owned_device_;
        engrave::base::ZipReader *zip_ = nullptr;
    };

    struct DirReader {
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        loia::String root_path_;
    };

    struct XmlFileReader {
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        engrave::base::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<engrave::base::io::Buffer>> owned_device_;
    };

    struct Reader {
        template <typename T, typename... Args>
        explicit Reader(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        inline EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        inline void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        inline bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        inline bool is_container() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_container(); }, implementation);
        }

        inline loia::Vec<loia::String> file_list() const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::String> { return backend.file_list(); }, implementation);
        }

        inline bool file_exists(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> bool { return backend.file_exists(file_name); }, implementation);
        }

        inline loia::Vec<loia::u8> file_data(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::u8> { return backend.file_data(file_name); }, implementation);
        }

        loia::Variant<ZipFileReader, DirReader, XmlFileReader> implementation;
    };

    Reader *reader() const;
    bool file_exists(const loia::String &file_name) const;
    loia::Vec<loia::u8> file_data(const loia::String &file_name) const;

    loia::String main_file_name() const;

    Params params_;
    mutable Reader *reader_ = nullptr;
};
} // namespace engrave::score

export namespace engrave::score {
struct MscWriter {

    struct Params {
        engrave::base::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
        bool compress = true;
    };

    MscWriter() = default;
    MscWriter(const Params &params);
    ~MscWriter();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool has_error() const noexcept;
    void set_error() noexcept;

    void write_style_file(loia::Span<const loia::u8> data);
    void write_score_file(loia::Span<const loia::u8> data);
    void add_excerpt_style_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void add_excerpt_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void write_chord_list_file(loia::Span<const loia::u8> data);
    void add_image_file(const loia::String &file_name, loia::Span<const loia::u8> data);
    void write_automation_json_file(loia::Span<const loia::u8> data);

private:

    struct ZipFileWriter {
        inline explicit ZipFileWriter(bool compress) : compress_(compress) {}

        ~ZipFileWriter();
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    private:
        engrave::base::io::IODevice *device_ = nullptr;
        engrave::base::ZipWriter *zip_ = nullptr;
        bool compress_;
    };

    struct DirWriter {
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        loia::String root_path_;
        bool has_error_ = false;
    };

    struct XmlFileWriter {
        ~XmlFileWriter();
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        engrave::base::io::IODevice *device_ = nullptr;
        engrave::base::TextStream *stream_ = nullptr;
    };

    struct Meta {
        loia::Vec<loia::String> files;
        bool is_written = false;

        bool contains(const loia::String &file) const;
        void add_file(const loia::String &file);
    };

    struct Writer {
        template <typename T, typename... Args>
        explicit Writer(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        inline EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        inline void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        inline bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        inline bool has_error() const {
            return loia::visit([&](auto &backend) -> bool { return backend.has_error(); }, implementation);
        }

        inline bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
            return loia::visit([&](auto &backend) -> bool { return backend.add_file_data(file_name, data); }, implementation);
        }

        loia::Variant<ZipFileWriter, DirWriter, XmlFileWriter> implementation;
    };

    Writer *writer() const;

    bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    void write_meta();
    void write_container(const loia::Vec<loia::String> &paths);

    loia::String main_file_name() const;

    Params params_;
    mutable Writer *writer_ = nullptr;
    Meta meta_;
    bool had_error_ = false;
};
} // namespace engrave::score

export namespace engrave::score {
using EngravingFontPtr = EngravingFont *;

struct EngravingFont {

    EngravingFont(engrave::base::draw::FontEngine &font_engine, const EngravingFontsProvider &engraving_fonts, loia::StrView name,
                  loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFont(const EngravingFont &other);

    const loia::String &name() const;
    const loia::String &family() const;

    loia::HashMap<Sid, PropertyValue> engraving_defaults() const;
    double text_enclosure_thickness();

    char32_t sym_code(SymId id) const;
    SymId from_code(char32_t code) const;
    loia::String to_string(SymId id) const;

    bool is_valid(SymId id) const;

    RectF bbox(SymId id, double mag) const;
    RectF bbox(SymId id, const SizeF &) const;
    RectF bbox(const SymIdList &s, double mag) const;
    RectF bbox(const SymIdList &s, const SizeF &mag) const;
    Shape shape(const SymIdList &s, double mag) const;
    Shape shape(const SymIdList &s, const SizeF &mag) const;
    Shape shape_with_cutouts(SymId id, double mag);
    Shape shape_with_cutouts(SymId id, const SizeF &mag);

    double width(SymId id, double mag) const;
    double width(const SymIdList &, double mag) const;
    double height(SymId id, double mag) const;
    double advance(SymId id, double mag) const;

    PointF smufl_anchor(SymId sym_id, SmuflAnchorId anchor_id, double mag) const;

    // Draw
    void draw(SymId id, engrave::base::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(SymId id, engrave::base::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void draw(const SymIdList &ids, engrave::base::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(const SymIdList &ids, engrave::base::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void ensure_load();

private:

    friend struct SymbolFonts;

    struct Sym {
        char32_t code;
        RectF bbox;
        Shape shape_with_cutouts;
        double advance = 0.0;

        loia::FlatMap<SmuflAnchorId, PointF> smufl_anchors;
        SymIdList sub_symbol_ids;

        inline bool is_valid() const { return code != 0 && bbox.is_valid(); }

        inline bool is_compound() const { return !sub_symbol_ids.empty(); }
    };

    struct Metadata;
    void load_glyphs_with_anchors(const Metadata &metadata);
    void load_composed_glyphs();
    void load_stylistic_alternates(const Metadata &metadata);
    void load_engraving_defaults(const Metadata &metadata);
    void compute_metrics(Sym &sym, const Smufl::Code &code);

    void construct_shape_with_cutouts(Shape &shape, SymId id);

    Sym &sym(SymId id);
    const Sym &sym(SymId id) const;

    bool use_fallback_font(SymId id) const;

    inline engrave::base::draw::FontEngine *font_engine() const { return font_engine_; }

    inline const EngravingFontsProvider *engraving_fonts() const { return engraving_fonts_; }

    engrave::base::draw::FontEngine *font_engine_ = nullptr;
    const EngravingFontsProvider *engraving_fonts_ = nullptr;
    bool loaded_ = false;
    loia::Vec<Sym> symbols_;
    mutable engrave::base::draw::Font font_;

    loia::String name_;
    loia::String family_;
    loia::String font_path_;
    loia::String metadata_path_;

    loia::HashMap<Sid, PropertyValue> engraving_defaults_;
    double text_enclosure_thickness_ = 0;
};
} // namespace engrave::score

export namespace engrave::score {
struct DefaultStyle {
    static DefaultStyle *instance();

    void init(loia::StrView default_style_file_path, loia::StrView part_style_file_path, const SizeF &default_page_size);

    static const MStyle &base_style();

    static const MStyle &default_style();
    static const MStyle *default_style_for_parts();

    static const MStyle &resolve_style_defaults(const int defaults_version);

private:
    DefaultStyle() = default;

    static bool do_load_style(MStyle *style, loia::StrView file_path);

    struct LegacyStyleCache {
        loia::Optional<loia::Box<MStyle>> style;
        bool attempted = false;
    };

    MStyle base_style_;    // builtin initial style
    MStyle default_style_; // builtin modified by preferences
    loia::Optional<loia::Box<MStyle>> default_style_for_parts_;
    LegacyStyleCache legacy_v450_;
    LegacyStyleCache legacy_v302_;
    LegacyStyleCache legacy_v3_;
    LegacyStyleCache legacy_v2_;
    LegacyStyleCache legacy_v1_;
};
} // namespace engrave::score

export namespace engrave::score {

struct EngravingFontsProvider {

    inline explicit EngravingFontsProvider(engrave::base::draw::FontEngine &font_engine) : font_engine_(font_engine) {}

    void deinit();

    void add_internal_font(loia::StrView name, loia::StrView family, loia::StrView file_path);
    void add_external_font(loia::StrView name, loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFontPtr font_by_name(loia::StrView name) const;
    loia::Vec<EngravingFontPtr> fonts() const;

    void set_fallback_font(loia::StrView name);
    EngravingFontPtr fallback_font() const;
    bool is_fallback_font(const EngravingFont *f) const;

    void clear_external_fonts();

    void load_all_fonts();

private:
    EngravingFont *do_font_by_name(loia::StrView name) const;
    EngravingFont *do_fallback_font() const;

    struct Fallback {
        loia::String name;
        EngravingFont *font = nullptr;
    };

    engrave::base::draw::FontEngine &font_engine_;
    mutable Fallback fallback_;
    loia::Vec<loia::Arc<EngravingFont>> symbol_fonts_;
    loia::HashMap<loia::String, loia::Arc<EngravingFont>> external_symbol_fonts_;
};
} // namespace engrave::score
