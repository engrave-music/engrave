#pragma once

#include <base/optional.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

#include <engrave/handle.h>
#include <engrave/value.h>

namespace engrave {

// One property of one element: what it holds, whether that is the default the
// engine would use, and whether the value comes from a style rather than from
// the element itself.
struct PropertyRead {
    base::String name; // the catalogue's name, as in describe()
    Value value;       // monostate when the engine has no value for the property
    // The engine knows a default for the property and the element's value is
    // that default. A property without a default (pitch, track, ...) is never
    // default.
    bool is_default = false;
    // The engine marks the value as its style's (PropertyFlags::STYLED); an edit that
    // overrides the property clears the mark.
    bool styled = false;
};

// Where an element is on the page, in the engine's layout units (1/1200 inch).
struct LayoutBox {
    base::i32 page = 0; // page index in the score
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};

// One element of a score.  A query reports the elements that have an id, which is
// every element an edit or get() can name; a segment, a page or a system has none and
// is reached through an Address instead, and an element layout builds (a stem, a
// system) is not part of the score's content at all.
struct ElementInfo {
    ElementId id;
    base::String type;                 // the MSCX type name, e.g. "Note"
    ScoreSel score;                    // the master, or the excerpt it belongs to
    base::Optional<ElementId> measure; // the measure it sits in
    base::i32 measure_index = -1;      // ... and that measure's index in the score
    base::i32 staff = -1;              // 0-based staff index; -1 when it is on none
    base::i32 voice = -1;              // 0-based voice; -1 when it has none
    Fraction tick;                     // position in the score, in whole notes
    Fraction duration;                 // its length; zero for a point event
    base::Optional<ElementId> parent;  // the element it hangs off, when that has an id
    base::Vec<ElementId> links;        // its link group (linked parts), master first
    base::Optional<LayoutBox> box;     // where it is, when the query asked for layout_boxes
    base::Vec<PropertyRead> props;     // the properties the query asked for
};

// The score's structure, without its notes: what a caller needs to plan an edit
// or a query.
struct StaffInfo {
    ElementId id;
    base::i32 index = 0; // the score's staff index
    base::i32 part = 0;  // index of the part in Outline::parts
    base::String group;  // "pitched", "percussion", "tablature" or "jianpu"
    base::i32 lines = 5;
    bool invisible = false;
};

struct PartInfo {
    ElementId id;
    base::String name;          // the long name, plain text
    base::String instrument_id; // e.g. "keyboard.piano"
    base::Vec<StaffInfo> staves;
};

struct MeasureInfo {
    ElementId id;
    base::i32 index = 0; // index in score order, 0-based
    Fraction tick;
    Fraction duration;
};

// A time signature, key signature or tempo marking.  Which of the value fields
// apply is decided by type.
struct SignatureInfo {
    base::String type; // "TimeSig", "KeySig" or "Tempo"
    Fraction tick;
    base::i32 staff = -1;             // -1 for a tempo, which is the score's
    base::Optional<Fraction> timesig; // a TimeSig's signature
    base::i32 key = 0;                // a KeySig's concert key, in fifths
    double bpm = 0;                   // a Tempo's beats per minute
    base::String text;                // a Tempo's own text
    base::Optional<ElementId> id;
};

struct ExcerptInfo {
    ElementId id;
    base::String name;
    // Unset until layout is current for the source revision and font resources.
    // page_count() explicitly computes a current count.
    base::Optional<base::i32> pages;
};

struct Outline {
    // The metadata of the score, as the engine's own metadata export derives it.
    base::String title;
    base::String subtitle;
    base::String composer;
    base::String poet;
    base::String timesig; // "4/4"; empty when the score has no time signature
    base::String mscore_version;
    base::i32 file_version = 0;
    // Unset until layout is current for the source revision and font resources.
    // page_count() explicitly computes a current count.
    base::Optional<base::i32> pages;
    base::i32 measure_count = 0;
    base::i32 key = 0;   // the key signature number of the first measure
    double duration = 0; // seconds

    base::Vec<PartInfo> parts;           // in score order
    base::Vec<MeasureInfo> measures;     // every measure, in score order
    base::Vec<SignatureInfo> signatures; // in score order, then staff, then type
    base::Vec<ExcerptInfo> excerpts;     // the master's linked parts
};

// Which elements a query reports, and how many.
struct Query {
    ScoreSel score; // the master, or one excerpt

    // Empty: every type. A type name is the catalogue's ("Note", "Chord").
    base::Vec<base::String> types;

    // The measures to report, by index range or by the ids of the first and last
    // measure. An unset index or count means the score's first measure or all of
    // them; both forms together are invalid. A window is at most
    // max_query_measures wide.
    base::Optional<base::i32> first_measure;
    base::Optional<base::i32> measure_count;
    base::Optional<ElementId> from_measure;
    base::Optional<ElementId> to_measure;

    // Empty: every staff or voice. Staff indices are the score's, voices 0..3.
    base::Vec<base::i32> staves;
    base::Vec<base::i32> voices;

    // The half-open tick range [from_tick, to_tick) in whole notes; an element is
    // reported when its tick is in it. Denominators must be positive.
    base::Optional<Fraction> from_tick;
    base::Optional<Fraction> to_tick;

    // The properties to read for every element, by catalogue name. Empty: none. A
    // property the element's type does not have is left out, because one query can
    // cover several types; get() reports it instead.
    base::Vec<base::String> props;

    // Fill ElementInfo::box, requesting current layout through the geometry boundary.
    bool layout_boxes = false;

    // Paging. The result order is stable: by score, measure, tick, staff, voice and
    // id, so the pages of one query concatenate to what one call with a larger
    // limit returns. A query that matches more than max_query_results elements is
    // a ResourceLimit: narrow it with types or a measure window.
    base::usize limit = 4096;
    base::usize cursor = 0;
};

// The elements a query matched, and how to ask for the rest.
struct QueryResult {
    base::Vec<ElementInfo> elements;
    base::usize total = 0;                   // how many elements the filter matched
    base::Optional<base::usize> next_cursor; // unset when this page is the last
};

// A measure window wider than this is rejected with InvalidArgument.
inline constexpr base::usize max_query_measures = 128;
// The most elements one query may match; larger is ResourceLimit.
inline constexpr base::usize max_query_results = 4096;

} // namespace engrave
