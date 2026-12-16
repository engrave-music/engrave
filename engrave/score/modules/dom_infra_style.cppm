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

export module engrave.score.dom:infra_style;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

    inline void retain_tx_snapshot() noexcept { ++retained_; }

    inline void release_tx_snapshot() noexcept { --retained_; }

    inline bool retained() const noexcept { return retained_ != 0; }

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

    loia::usize retained_ = 0;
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

    ImageStoreItem *get_image(loia::StrView name);
    ImageStoreItem *add(loia::StrView name, loia::Span<const loia::u8>);
    void clear_unused();

    using ItemList = loia::Vec<loia::Box<ImageStoreItem>>;
    using iterator = ItemList::iterator;
    using const_iterator = ItemList::const_iterator;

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

enum struct MscIoMode : unsigned char { UNKNOWN = 0, ZIP, DIR, XML_FILE };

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
    MStyle();
    MStyle(const MStyle &) = default;
    MStyle &operator=(const MStyle &) = default;
    MStyle(MStyle &&other) noexcept;
    MStyle &operator=(MStyle &&other) noexcept;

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

    inline bool has_explicit_value(Sid idx) const { return idx != Sid::NOSTYLE && storage().values[loia::usize(idx)].is_valid(); }

    void set_default_style_version(const int defaults_version);
    int default_style_version() const;

    bool read(engrave::base::io::IODevice *device, bool ign = false);
    void read(XmlReader &e, compat::ReadChordListHook *read_chord_list_hook, int msc_version);
    bool write(engrave::base::io::IODevice *device, bool transaction_snapshot = false) const;
    void save(XmlWriter &xml, bool optimize) const;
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

    struct Storage {
        loia::Array<PropertyValue, loia::usize(Sid::STYLES)> values{};
        loia::Array<double, loia::usize(Sid::STYLES)> precomputed{};
    };

    static const loia::Arc<Storage> &defaults();

    inline const Storage &storage() const noexcept { return storage_ ? **storage_ : *defaults(); }

    Storage &ensure_unique();
    loia::Optional<loia::Arc<Storage>> storage_;
    loia::u64 revision_;
};

static_assert(sizeof(MStyle) <= 24);

loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);
} // namespace engrave::score

// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::score {

bool style_sid_is_470_compatible(const MStyle &style, Sid sid, const write::Write470Features &features);
bool is_style_470_compatible(const MStyle &style, const write::Write470Features &features);
loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);

} // namespace engrave::score

export namespace engrave::score {

struct OffsetSids {
    Sid above = Sid::NOSTYLE;
    Sid below = Sid::NOSTYLE;
};

enum struct TextStylePropertyType : char {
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
        loia::Vec<loia::String> *consumed = nullptr;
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

    loia::Vec<loia::u8> read_style_file();
    loia::Vec<loia::u8> read_score_file();

    loia::Vec<loia::String> excerpt_file_names();
    loia::Vec<loia::u8> read_excerpt_style_file(const loia::String &excerpt_file_name);
    loia::Vec<loia::u8> read_excerpt_file(const loia::String &excerpt_file_name);

    loia::Vec<loia::u8> read_chord_list_file();

    loia::Vec<loia::String> image_file_names();
    loia::Vec<loia::u8> read_image_file(const loia::String &file_name);

    loia::Vec<loia::u8> read_automation_json_file();

private:

    struct ZipFileReader {
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        bool has_error() const;
        loia::Vec<loia::String> file_list();
        bool file_exists(const loia::String &file_name);
        loia::Vec<loia::u8> file_data(const loia::String &file_name);
    private:
        engrave::base::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<engrave::base::io::Buffer>> owned_device_;
        loia::Optional<loia::Box<engrave::base::ZipReader>> zip_;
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

        inline loia::Vec<loia::String> file_list() {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::String> { return backend.file_list(); }, implementation);
        }

        inline bool file_exists(const loia::String &file_name) {
            return loia::visit([&](auto &backend) -> bool { return backend.file_exists(file_name); }, implementation);
        }

        inline loia::Vec<loia::u8> file_data(const loia::String &file_name) {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::u8> { return backend.file_data(file_name); }, implementation);
        }

        loia::Variant<ZipFileReader, DirReader, XmlFileReader> implementation;
    };

    Reader *reader();
    bool file_exists(const loia::String &file_name);
    loia::Vec<loia::u8> file_data(const loia::String &file_name);

    loia::String main_file_name() const;

    Params params_;
    loia::Optional<loia::Box<Reader>> reader_;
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

    inline loia::Span<const loia::String> members() const { return meta_.files.as_span(); }

    inline bool add_member(const loia::String &path, loia::Span<const loia::u8> data) {
        return !meta_.contains(path) && add_file_data(path, data);
    }

private:

    struct ZipFileWriter {
        inline explicit ZipFileWriter(bool compress) : compress_(compress) {}

        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    private:
        engrave::base::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<engrave::base::ZipWriter>> zip_;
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
        EngravingResult<void> open(engrave::base::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        engrave::base::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<engrave::base::TextStream>> stream_;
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

    Writer *writer();

    bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    void write_meta();
    void write_container(const loia::Vec<loia::String> &paths);

    loia::String main_file_name() const;

    Params params_;
    loia::Optional<loia::Box<Writer>> writer_;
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
    engrave::base::draw::Font font_;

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
    Fallback fallback_;
    loia::Vec<loia::Arc<EngravingFont>> symbol_fonts_;
    loia::HashMap<loia::String, loia::Arc<EngravingFont>> external_symbol_fonts_;
};
} // namespace engrave::score
