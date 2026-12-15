// SPDX-License-Identifier: GPL-3.0-only
export module engrave.engraving.rw:xml;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

export extern "C++" {

    namespace engrave::score {

    struct XmlReader : engrave::base::XmlStreamReader {
        XmlReader() = default;

        inline XmlReader(loia::Span<const loia::u8> d) : XmlStreamReader(d) {}

        inline XmlReader(loia::StrView d) : XmlStreamReader(d) {}

        inline XmlReader(engrave::base::io::IODevice *d) : XmlStreamReader(d) {}

        XmlReader(const XmlReader &) = delete;
        XmlReader &operator=(const XmlReader &) = delete;

        ~XmlReader();

        void unknown();

        inline bool read_bool() { return XmlStreamReader::read_int(); }

        inline double read_double(bool *ok = nullptr) { return XmlStreamReader::read_double(ok); }

        double read_double(double min, double max);

        PointF read_point();
        SizeF read_size();
        ScaleF read_scale();
        RectF read_rect();
        Color read_color();
        Fraction read_fraction();
        loia::String read_xml();

        inline void set_doc_name(const loia::String &s) { doc_name_ = s; }

        inline loia::String doc_name() const { return doc_name_; }

        // for reading old files (< 3.01)
        inline void set_byte_offset_adjustment(loia::i64 val) { byte_offset_adjustment_ = val; }

    private:
        void html_to_string(int level, loia::String *);

        loia::String doc_name_; // used for error reporting
        loia::i64 byte_offset_adjustment_ = 0;
    };

    struct XmlWriter : engrave::base::XmlStreamWriter {
        XmlWriter() = default;
        XmlWriter(engrave::base::io::IODevice *dev);
        ~XmlWriter();

        inline const loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> &elements() const { return elements_value; }

        inline void set_record_elements(bool record) { record_elements = record; }

        void start_element_raw(const loia::String &name);
        void start_element(loia::StrView name, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(loia::StrView name, const Attribute (&attrs)[N]) {
            start_element(name, loia::Span<const Attribute>(attrs, N));
        }

        void start_element(const EngravingObject *se, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(const EngravingObject *se, const Attribute (&attrs)[N]) {
            start_element(se, loia::Span<const Attribute>(attrs, N));
        }

        void start_element(loia::StrView name, const EngravingObject *se, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(loia::StrView name, const EngravingObject *se, const Attribute (&attrs)[N]) {
            start_element(name, se, loia::Span<const Attribute>(attrs, N));
        }

        void tag(loia::StrView name, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void tag(loia::StrView name, const Attribute (&attrs)[N]) {
            tag(name, loia::Span<const Attribute>(attrs, N));
        }

        void tag(loia::StrView name, const Value &body);
        void tag(loia::StrView name, const Value &val, const Value &def);
        void tag(loia::StrView name, loia::Span<const Attribute> attrs, const Value &body);

        template <loia::usize N>
        void tag(loia::StrView name, const Attribute (&attrs)[N], const Value &body) {
            tag(name, loia::Span<const Attribute>(attrs, N), body);
        }

        void tag_raw(const loia::String &element_with_attrs, const Value &body = Value());

        void tag_property(Pid id, const PropertyValue &data, const PropertyValue &def = PropertyValue());
        void tag_property(loia::StrView name, const PropertyValue &data, const PropertyValue &def = PropertyValue());

        void tag_fraction(loia::StrView name, const Fraction &v, const Fraction &def = Fraction());
        void tag_point(loia::StrView name, const PointF &v);

        void write_xml(const loia::String &name, const loia::String &text, bool line_breaks = false);
        void write_xml(const loia::String &name, loia::Span<const Attribute> attrs, const loia::String &text, bool line_breaks = false);

        template <loia::usize N>
        void write_xml(const loia::String &name, const Attribute (&attrs)[N], const loia::String &text, bool line_breaks = false) {
            write_xml(name, loia::Span<const Attribute>(attrs, N), text, line_breaks);
        }

        void comment(const loia::String &text);

        void fail(loia::String message);

        inline const loia::String &error_string() const noexcept { return error_string_; }

        static loia::String xml_string(const loia::String &);

    private:
        void tag_property(loia::StrView name, PType type, const PropertyValue &data);

        loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> elements_value;
        loia::String error_string_;
        bool record_elements = false;
    };

    namespace compat {
    struct ReadChordListHook {
        ReadChordListHook(Score *score);

        void read(XmlReader &e);
        void validate();

    private:
        Score *score_ = nullptr;
        bool chord_list_tag_ = false;
        loia::String old_chord_description_file_;
    };
    } // namespace compat

    } // namespace engrave::score
} // extern "C++"

export namespace engrave::score {

struct AutomationRW {
    static void read(AutomationData &data, loia::Span<const loia::u8> json);
    static loia::Expected<loia::Vec<loia::u8>, loia::String> write(const AutomationData &data, bool write_generated);
};

struct LinksIndexer {
    inline bool operator==(const LinksIndexer &i) const {
        return last_local_index == i.last_local_index && last_linked_element_loc == i.last_linked_element_loc;
    }

    inline int assign_local_index(const Location &main_element_location) {
        if (last_linked_element_loc == main_element_location) {
            return ++last_local_index;
        }

        last_local_index = 0;
        last_linked_element_loc = main_element_location;

        return 0;
    }

private:
    int last_local_index = -1;
    Location last_linked_element_loc = Location::absolute();
};

namespace compat {
struct CompatUtils {
    static void do_compatibility_conversions(MasterScore *master_score);
    static const loia::FlatMap<Sid, Sid> align_vals_to_convert;
    static void set_position_styles_from_align(MStyle *style, loia::Vec<Sid> ignore_sids = {});
    static void set_text_line_text_position_from_align(TextLineBase *tl);
    static void set_music_symbol_size470(MStyle &style);
    static Spatium convert_pre470_frame_radius(double frame_radius);
    static void convert_pre470_image_size(Image *image);
    static void do_migrate_note_parens(EngravingItem *item);
    static PointF get_adjusted_offset(EngravingItem *item, PointF offset);
    static void migrate_offset500(EngravingItem *item, PropertyValue &offset);

private:
    static Sid position_style_from_align(Sid align);
    static void remove_mm_rest_elements(MasterScore *master_score);
};
} // namespace compat

namespace rw {
struct HarmonyToDiagramReader {
    struct FretDiagramInfo {
        loia::String xml;
        loia::String pattern;
    };

    static loia::HashMap<loia::String, FretDiagramInfo> read(XmlReader &reader);
};
} // namespace rw

} // namespace engrave::score
