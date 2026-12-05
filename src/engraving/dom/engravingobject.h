/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

#pragma once

#include <cstddef>
#include <new>

#include <loia/alloc.h>
#include <loia/fn.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../infrastructure/eid.h"
#include "../infrastructure/rtti.h" // IWYU pragma: export
#include "../infrastructure/sourcehandle.h"
#include "../style/sid.h"
#include "../style/styletypes.h"
#include "../types/propertyvalue.h"
#include "../types/types.h"
#include "elementtypetraits.h"
#include "smalllinklist.h"

namespace mu::engraving {
struct Accidental;
struct Ambitus;
struct Arpeggio;
struct Articulation;
struct BSymbol;
struct BagpipeEmbellishment;
struct BarLine;
struct Beam;
struct BeamSegment;
struct Bend;
struct Box;
struct Bracket;
struct BracketItem;
struct Breath;
struct Chord;
struct ChordBracket;
struct ChordLine;
struct ChordRest;
struct Clef;
struct Capo;
struct DeadSlapped;
struct DummyParent;
struct DurationElement;
struct Dynamic;
struct Expression;
struct EngravingItem;
struct EngravingObject;
struct FBox;
struct FSymbol;
struct Fermata;
struct FiguredBass;
struct FiguredBassItem;
struct Fingering;
struct FretDiagram;
struct Glissando;
struct GlissandoSegment;
struct GraceNotesGroup;
struct GradualTempoChange;
struct GradualTempoChangeSegment;
struct GuitarBend;
struct GuitarBendSegment;
struct GuitarBendHold;
struct GuitarBendHoldSegment;
struct GuitarBendText;
struct HBox;
struct Hairpin;
struct HairpinSegment;
struct HammerOnPullOff;
struct HammerOnPullOffSegment;
struct HammerOnPullOffText;
struct HarmonicMark;
struct HarmonicMarkSegment;
struct Harmony;
struct HarpPedalDiagram;
struct Hook;
struct Image;
struct InstrumentChange;
struct InstrumentName;
struct JianpuDurationLine;
struct JianpuOctaveDot;
struct Jump;
struct KeySig;
struct LayoutBreak;
struct LaissezVib;
struct LaissezVibSegment;
struct LedgerLine;
struct LetRing;
struct LetRingSegment;
struct LineSegment;
struct Lyrics;
struct LyricsLine;
struct LyricsLineSegment;
struct MMRest;
struct MMRestRange;
struct Marker;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct MeasureNumber;
struct MeasureRepeat;
struct MStyle;
struct Note;
struct NoteDot;
struct NoteHead;
struct NoteLine;
struct NoteLineSegment;
struct Ornament;
struct Ottava;
struct OttavaSegment;
struct Page;
struct PalmMute;
struct PalmMuteSegment;
struct Parenthesis;
struct Part;
struct PartialLyricsLine;
struct PartialLyricsLineSegment;
struct PartialTie;
struct PartialTieSegment;
struct Pedal;
struct PedalSegment;
struct PickScrape;
struct PickScrapeSegment;
struct PlayCountText;
struct PlayTechAnnotation;
struct Rasgueado;
struct RasgueadoSegment;
struct RehearsalMark;
struct Rest;
struct Score;
struct Segment;
struct SharedPart;
struct SLine;
struct Slur;
struct SlurSegment;
struct SlurTie;
struct SlurTieSegment;
struct Spacer;
struct Spanner;
struct SpannerSegment;
struct Staff;
struct StaffLines;
struct StaffState;
struct StaffText;
struct StaveSharingLabel;
struct StaffTextBase;
struct StaffTypeChange;
struct Stem;
struct StemSlash;
struct Sticking;
struct StringTunings;
struct Symbol;
struct System;
struct SystemDivider;
struct SystemText;
struct SoundFlag;
struct Tapping;
struct TappingHalfSlur;
struct TappingHalfSlurSegment;
struct TBox;
struct TempoText;
struct Text;
struct TextBase;
struct TextLine;
struct TextLineBase;
struct TextLineBaseSegment;
struct TextLineSegment;
struct Tie;
struct TieSegment;
struct TimeSig;
struct TimeTickAnchor;
struct TremoloBar;
struct Trill;
struct TrillSegment;
struct TripletFeel;
struct Tuplet;
struct VBox;
struct Vibrato;
struct VibratoSegment;
struct Volta;
struct VoltaSegment;
struct WhammyBar;
struct WhammyBarSegment;

struct LinkedObjects;

enum class Pid : short;
enum class PropertyFlags : char;

using EngravingObjectList = loia::Vec<EngravingObject *>;
using EngravingItemList = loia::Vec<EngravingItem *>;

//! Parameter type for a parent that is either a real parent of one of the given types,
//! or the dummy, i.e. no parent at all. It holds nothing but the pointer and makes no
//! difference at runtime; the point is that "not attached to anything" has to be said
//! rather than slipped in as a pointer of the wrong kind.
//!
//! Best-effort only: it narrows what a call site can pass, it does not prove anything.
template <typename... ParentTypes>
struct DummyParentOr {
    template <typename T, loia::enable_if_t<loia::is_same_v<T, DummyParent> || (loia::is_base_of_v<ParentTypes, T> || ...), int> = 0>
    DummyParentOr(T *parent) : parent_(parent) {}

    operator EngravingObject *() const { return parent_; }

    //! The parent as one of the accepted types, or null when it is the dummy - i.e.
    //! when there is no parent to speak to yet.
    template <typename T>
    T *as() const;

private:
    EngravingObject *parent_ = nullptr;
};

//! The given parent if there is one, the dummy otherwise.
template <typename T>
DummyParentOr<T> parent_or_dummy(T *parent, DummyParent *dummy) {
    return parent ? DummyParentOr<T>(parent) : DummyParentOr<T>(dummy);
}

// Compact 8-byte storage for 2-bit PropertyFlags arrays.
// Bit 0 discriminates representation (8-byte-aligned heap pointers always have LSB == 0):
//   raw_ == 0                  : empty (0 slots, no allocation)
//   (raw_ & 1) == 1            : inline mode, up to 31 2-bit flags packed in bits [1..62]
//   raw_ != 0 && (raw_ & 1)==0 : heap array of (1 + ceil(count / 32)) u64 words; data[0] == count
struct PropertyFlagsStorage {
    static constexpr loia::usize inline_capacity = 31;
    static constexpr loia::usize flags_per_word = 32;

    static_assert(sizeof(void *) == sizeof(loia::u64), "PropertyFlagsStorage requires 64-bit pointers");
    static_assert(sizeof(loia::uptr) == sizeof(loia::u64), "PropertyFlagsStorage requires 64-bit loia::uptr");
    static_assert(static_cast<loia::u8>(PropertyFlags::NOSTYLE) == 0u);
    static_assert(static_cast<loia::u8>(PropertyFlags::UNSTYLED) <= 3u);
    static_assert(static_cast<loia::u8>(PropertyFlags::STYLED) <= 3u);

    constexpr PropertyFlagsStorage() noexcept = default;

    PropertyFlagsStorage(const PropertyFlagsStorage &other) {
        if (other.is_heap()) {
            const loia::u64 *src = other.heap_ptr();
            const loia::usize count = static_cast<loia::usize>(src[0]);
            const loia::usize words = word_count_for(count);
            loia::u64 *dst = alloc_heap(count);
            for (loia::usize w = 0; w < words; ++w) {
                dst[1u + w] = src[1u + w];
            }
            raw_ = static_cast<loia::u64>(reinterpret_cast<loia::uptr>(dst));
        } else {
            raw_ = other.raw_;
        }
    }

    PropertyFlagsStorage(PropertyFlagsStorage &&other) noexcept : raw_(other.raw_) { other.raw_ = 0; }

    PropertyFlagsStorage &operator=(const PropertyFlagsStorage &other) {
        if (this == &other) {
            return *this;
        }
        if (other.is_heap()) {
            const loia::u64 *src = other.heap_ptr();
            const loia::usize count = static_cast<loia::usize>(src[0]);
            const loia::usize words = word_count_for(count);
            loia::u64 *dst = nullptr;
            if (is_heap() && word_count_for(static_cast<loia::usize>(heap_ptr()[0])) == words) {
                dst = heap_ptr();
                dst[0] = static_cast<loia::u64>(count);
            } else {
                dst = alloc_heap(count);
                if (is_heap()) {
                    free_heap(heap_ptr());
                }
            }
            for (loia::usize w = 0; w < words; ++w) {
                dst[1u + w] = src[1u + w];
            }
            raw_ = static_cast<loia::u64>(reinterpret_cast<loia::uptr>(dst));
        } else {
            if (is_heap()) {
                free_heap(heap_ptr());
            }
            raw_ = other.raw_;
        }
        return *this;
    }

    PropertyFlagsStorage &operator=(PropertyFlagsStorage &&other) noexcept {
        if (this == &other) {
            return *this;
        }
        if (is_heap()) {
            free_heap(heap_ptr());
        }
        raw_ = other.raw_;
        other.raw_ = 0;
        return *this;
    }

    ~PropertyFlagsStorage() noexcept {
        if (is_heap()) {
            free_heap(heap_ptr());
        }
    }

    bool is_heap() const noexcept { return raw_ != 0 && (raw_ & loia::u64{1}) == 0; }

    bool is_inline() const noexcept { return (raw_ & loia::u64{1}) != 0; }

    bool empty() const noexcept { return raw_ == 0; }

    void reset(loia::usize count, PropertyFlags fill = PropertyFlags::STYLED) {
        const loia::u64 fill_bits = static_cast<loia::u64>(static_cast<loia::u8>(fill)) & loia::u64{3};
        const loia::u64 word_pattern = loia::u64{0x5555555555555555ULL} * fill_bits;
        if (count == 0) {
            if (is_heap()) {
                free_heap(heap_ptr());
            }
            raw_ = 0;
            return;
        }
        if (count <= inline_capacity) {
            if (is_heap()) {
                free_heap(heap_ptr());
            }
            const loia::u64 mask = (loia::u64{1} << (2u * count)) - loia::u64{1};
            raw_ = ((word_pattern & mask) << 1u) | loia::u64{1};
            return;
        }
        const loia::usize words = word_count_for(count);
        loia::u64 *data = nullptr;
        if (is_heap() && word_count_for(static_cast<loia::usize>(heap_ptr()[0])) == words) {
            data = heap_ptr();
            data[0] = static_cast<loia::u64>(count);
        } else {
            data = alloc_heap(count);
            if (is_heap()) {
                free_heap(heap_ptr());
            }
            raw_ = static_cast<loia::u64>(reinterpret_cast<loia::uptr>(data));
        }
        for (loia::usize w = 0; w < words; ++w) {
            data[1u + w] = word_pattern;
        }
        const loia::usize tail = count % flags_per_word;
        if (tail != 0) {
            data[words] &= (loia::u64{1} << (2u * tail)) - loia::u64{1};
        }
    }

    PropertyFlags get(loia::usize index) const noexcept {
        if (is_heap()) {
            const loia::u64 *data = heap_ptr();
            if (index >= static_cast<loia::usize>(data[0])) {
                return PropertyFlags::NOSTYLE;
            }
            const loia::usize word_idx = index / flags_per_word;
            const loia::usize shift = 2u * (index % flags_per_word);
            return static_cast<PropertyFlags>((data[1u + word_idx] >> shift) & loia::u64{3});
        }
        if (!is_inline() || index >= inline_capacity) {
            return PropertyFlags::NOSTYLE;
        }
        const loia::usize shift = 1u + 2u * index;
        return static_cast<PropertyFlags>((raw_ >> shift) & loia::u64{3});
    }

    void set(loia::usize index, PropertyFlags flags) noexcept {
        const loia::u64 bits = static_cast<loia::u64>(static_cast<loia::u8>(flags)) & loia::u64{3};
        if (is_heap()) {
            loia::u64 *data = heap_ptr();
            if (index >= static_cast<loia::usize>(data[0])) {
                return;
            }
            const loia::usize word_idx = index / flags_per_word;
            const loia::usize shift = 2u * (index % flags_per_word);
            data[1u + word_idx] = (data[1u + word_idx] & ~(loia::u64{3} << shift)) | (bits << shift);
            return;
        }
        if (!is_inline() || index >= inline_capacity) {
            return;
        }
        const loia::usize shift = 1u + 2u * index;
        raw_ = (raw_ & ~(loia::u64{3} << shift)) | (bits << shift);
    }

private:
    static constexpr loia::usize word_count_for(loia::usize count) noexcept { return (count + flags_per_word - 1u) / flags_per_word; }

    static loia::u64 *alloc_heap(loia::usize count) {
        const loia::usize total_words = 1u + word_count_for(count);
        auto *data = static_cast<loia::u64 *>(loia::alloc_bytes(total_words * sizeof(loia::u64), alignof(loia::u64)));
        if (!data) {
            throw std::bad_alloc();
        }
        data[0] = static_cast<loia::u64>(count);
        return data;
    }

    static void free_heap(loia::u64 *data) noexcept {
        const loia::usize total_words = 1u + word_count_for(static_cast<loia::usize>(data[0]));
        loia::free_bytes(data, total_words * sizeof(loia::u64), alignof(loia::u64));
    }

    loia::u64 *heap_ptr() const noexcept { return reinterpret_cast<loia::u64 *>(static_cast<loia::uptr>(raw_)); }

    loia::u64 raw_ = 0;
};

static_assert(sizeof(PropertyFlagsStorage) == sizeof(void *));
static_assert(alignof(PropertyFlagsStorage) == alignof(void *));

struct EngravingObject {
    EngravingObject(const ElementType &type, EngravingObject *parent);
    EngravingObject(const EngravingObject &se);
    EngravingObject &operator=(const EngravingObject &) = delete;

    ~EngravingObject();

    static void operator delete(EngravingObject *ptr, std::destroying_delete_t) noexcept;

    static void operator delete(void *ptr) noexcept { ::operator delete(ptr); }

    static void operator delete(void *ptr, std::size_t sz) noexcept { ::operator delete(ptr, sz); }

    static void operator delete(void *ptr, std::align_val_t al) noexcept { ::operator delete(ptr, al); }

    static void operator delete(void *ptr, std::size_t sz, std::align_val_t al) noexcept { ::operator delete(ptr, sz, al); }

    static void operator delete(void *ptr, void *place) noexcept { ::operator delete(ptr, place); }

    inline ElementType type() const { return type_; }

    bool is_layout_owned() const noexcept { return layout_owned_; }

    void set_layout_owned(bool v);

    inline bool is_type(ElementType t) const { return t == type_; }

    const char *type_name() const;

    EID eid() const;
    bool set_eid(EID id) const;
    EID assign_new_eid() const;

    SourceHandle source_handle() const { return source_handle_; }

    //! The raw tree link: the ownership parent if there is one, otherwise the
    //! dummy the object is parked on. Prefer ownership_parent(), which reports
    //! "not attached to anything" as null.
    EngravingObject *parent() const;

    void set_ownership_parent(EngravingObject *p);
    //! The parent this object is attached to. Null while it is parked on the dummy,
    //! i.e. not attached to anything.
    EngravingObject *ownership_parent() const;
    void move_to_dummy();

    loia::Vec<EngravingItem *> get_children(bool include_invisible = true) const;

    void scan_elements(loia::FnRef<void(EngravingItem *)> func);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)>) {}

    // context
    void set_score(Score *s);
    void set_score_impl(Score *s);
    Score *score() const;
    MasterScore *master_score() const;
    bool on_same_score(const EngravingObject *other) const;
    const MStyle &style() const;

    EngravingObject *property_delegate(Pid id) const;
    PropertyValue get_property(Pid id) const;
    bool set_property(Pid id, const PropertyValue &v);
    PropertyValue property_default(Pid id) const;

    EngravingObject *property_delegate_impl(Pid) const { return nullptr; }

    PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    bool set_property_impl(Pid, const PropertyValue &) { return false; }

    PropertyValue property_default_impl(Pid) const;
    Sid get_property_style_impl(Pid) const;

    void reset_property(Pid id);
    void reset_property_impl(Pid id);

    bool size_is_spatium_dependent() const;

    bool offset_is_spatium_dependent() const;

    void reset(); // reset all properties & position to default
    void reset_impl();

    void init_element_style(const ElementStyle *);
    void init_element_style_impl(const ElementStyle *);

    const ElementStyle *styled_properties() const { return element_style_ ? element_style_ : &empty_style(); }

    PropertyFlags property_flags_at(loia::usize index) const noexcept { return property_flags_.get(index); }

    void set_property_flags_at(loia::usize index, PropertyFlags flags) noexcept { property_flags_.set(index, flags); }

    PropertyFlags property_flags(Pid) const;
    PropertyFlags property_flags_impl(Pid) const;
    bool is_styled(Pid pid) const;
    PropertyValue style_value(Pid, Sid) const;

    void set_property_flags(Pid, PropertyFlags);
    void set_property_flags_impl(Pid, PropertyFlags);

    int get_property_flags_idx(Pid id) const;
    int get_property_flags_idx_impl(Pid id) const;

    Sid get_property_style(Pid id) const;

    void style_changed();
    void style_changed_impl();

    void change_property(Pid id, const PropertyValue &, PropertyFlags ps);
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    void change_property(Pid id, const PropertyValue &);
    void reset_property_linked(Pid id);

    void notify_property_change(Pid);

    SmallLinkList link_list() const;

    void link_to(EngravingObject *);
    void unlink();
    bool is_linked(EngravingObject *se = nullptr) const;

    void unlink_tracked();
    void unlink_tracked_impl();

    LinkedObjects *links() const { return links_; }

    void set_links(LinkedObjects *le);

protected:
    EngravingObject(ElementType type, const EngravingObject &se);

    PropertyValue property_default_from_style(Pid pid, Sid sid) const;

    // Constructor-safe helpers that invoke Self::*_impl directly without
    // routing through PropertyDispatch (which downcasts to the most-derived type_).
    template <typename Self>
    PropertyFlags property_flags_as(Pid id) const {
        if (EngravingObject *e = static_cast<const Self *>(this)->Self::property_delegate_impl(id)) {
            return e->property_flags(id);
        }
        const int i = static_cast<const Self *>(this)->Self::get_property_flags_idx_impl(id);
        if (i == -1) {
            return PropertyFlags::NOSTYLE;
        }
        return property_flags_at(static_cast<loia::usize>(i));
    }

    template <typename Self>
    void set_property_flags_as(Pid id, PropertyFlags f) {
        if (EngravingObject *e = static_cast<const Self *>(this)->Self::property_delegate_impl(id)) {
            e->set_property_flags(id, f);
            return;
        }
        const int i = static_cast<const Self *>(this)->Self::get_property_flags_idx_impl(id);
        if (i == -1) {
            return;
        }
        set_property_flags_at(static_cast<loia::usize>(i), f);
    }

    template <typename Self>
    PropertyValue property_default_as(Pid id) const {
        const auto *self = static_cast<const Self *>(this);
        if constexpr (loia::is_same_v<Self, EngravingObject>) {
            return property_default_from_style(id, self->EngravingObject::get_property_style_impl(id));
        } else {
            return self->Self::property_default_impl(id);
        }
    }

    template <typename Self>
    void reset_property_to_value_as(Pid pid, const PropertyValue &v) {
        if (v.is_valid()) {
            static_cast<Self *>(this)->Self::set_property_impl(pid, v);
            const PropertyFlags p = property_flags_as<Self>(pid);
            if (p == PropertyFlags::UNSTYLED) {
                set_property_flags_as<Self>(pid, PropertyFlags::STYLED);
            }
        }
    }

    template <typename Self>
    void reset_property_as(Pid pid) {
        reset_property_to_value_as<Self>(pid, property_default_as<Self>(pid));
    }

    template <typename Self>
    void init_element_style_as(const ElementStyle *ss) {
        reset_property_flags_storage(ss, ss ? ss->size() : 0, PropertyFlags::STYLED);
        auto *self = static_cast<Self *>(this);
        for (const StyledProperty &spp : *styled_properties()) {
            self->Self::set_property_impl(spp.pid, style_value(spp.pid, self->Self::get_property_style_impl(spp.pid)));
        }
    }

    void attach_tuplet_to_measure();
    void detach_from_parent_list();

    void reset_property_flags_storage(const ElementStyle *style, loia::usize count, PropertyFlags fill = PropertyFlags::STYLED) {
        property_flags_.reset(count, fill);
        element_style_ = style;
    }

    const ElementStyle *element_style_{nullptr};
    PropertyFlagsStorage property_flags_;
    LinkedObjects *links_ = nullptr;
    Score *score_ = nullptr;

private:
    friend struct EIDRegister;
    friend struct Factory;

    SourceHandle source_handle_;
    static const ElementStyle &empty_style();

    enum class ParentListKind : uint8_t {
        NONE,
        DUMMY,
        SCORE,
        MEASURE_TUPLET,
    };

    void init_parent(EngravingObject *p);
    void do_set_parent(EngravingObject *p);
    void attach_to_parent_list(bool allow_measure_tuplet);
    void do_set_score(Score *sc);

    const ElementType type_ = ElementType::INVALID;
    bool layout_owned_ = false;
    ParentListKind parent_list_kind_ = ParentListKind::NONE;

    EngravingObject *parent_ = nullptr;

public:

    SmallLinkList link_list_for_property_propagation() const;

    SmallLinkList link_list_for_property_propagation_impl() const { return link_list(); }

    //---------------------------------------------------
    // check type
    //
    // Example for ChordRest:
    //
    //    bool             isChordRest()
    //---------------------------------------------------

#define CONVERT(predicate, kind) \
    bool predicate() const { return type() == ElementType::kind; }

    CONVERT(is_note, NOTE)
    CONVERT(is_rest, REST)
    CONVERT(is_mm_rest, MMREST)
    CONVERT(is_dead_slapped, DEAD_SLAPPED)
    CONVERT(is_chord, CHORD)
    CONVERT(is_bar_line, BAR_LINE)
    CONVERT(is_articulation, ARTICULATION)
    CONVERT(is_ornament, ORNAMENT)
    CONVERT(is_fermata, FERMATA)
    CONVERT(is_marker, MARKER)
    CONVERT(is_clef, CLEF)
    CONVERT(is_key_sig, KEYSIG)
    CONVERT(is_time_sig, TIMESIG)
    CONVERT(is_measure, MEASURE)
    CONVERT(is_tempo_text, TEMPO_TEXT)
    CONVERT(is_breath, BREATH)
    CONVERT(is_h_box, HBOX)
    CONVERT(is_v_box, VBOX)
    CONVERT(is_t_box, TBOX)
    CONVERT(is_f_box, FBOX)
    CONVERT(is_glissando, GLISSANDO)
    CONVERT(is_glissando_segment, GLISSANDO_SEGMENT)
    CONVERT(is_guitar_bend, GUITAR_BEND)
    CONVERT(is_guitar_bend_segment, GUITAR_BEND_SEGMENT)
    CONVERT(is_guitar_bend_hold, GUITAR_BEND_HOLD)
    CONVERT(is_guitar_bend_hold_segment, GUITAR_BEND_HOLD_SEGMENT)
    CONVERT(is_guitar_bend_text, GUITAR_BEND_TEXT)
    CONVERT(is_system_divider, SYSTEM_DIVIDER)
    CONVERT(is_rehearsal_mark, REHEARSAL_MARK)
    CONVERT(is_triplet_feel, TRIPLET_FEEL)
    CONVERT(is_harmony, HARMONY)
    CONVERT(is_volta, VOLTA)
    CONVERT(is_jump, JUMP)
    CONVERT(is_ottava, OTTAVA)
    CONVERT(is_layout_break, LAYOUT_BREAK)
    CONVERT(is_segment, SEGMENT)
    CONVERT(is_system, SYSTEM)
    CONVERT(is_lyrics, LYRICS)
    CONVERT(is_stem, STEM)
    CONVERT(is_beam, BEAM)
    CONVERT(is_hook, HOOK)
    CONVERT(is_stem_slash, STEM_SLASH)
    CONVERT(is_laissez_vib_segment, LAISSEZ_VIB_SEGMENT)
    CONVERT(is_laissez_vib, LAISSEZ_VIB)
    CONVERT(is_partial_tie_segment, PARTIAL_TIE_SEGMENT)
    CONVERT(is_partial_tie, PARTIAL_TIE)
    CONVERT(is_spacer, SPACER)
    CONVERT(is_staff_lines, STAFF_LINES)
    CONVERT(is_ambitus, AMBITUS)
    CONVERT(is_bracket, BRACKET)
    CONVERT(is_instrument_change, INSTRUMENT_CHANGE)
    CONVERT(is_staff_type_change, STAFFTYPE_CHANGE)
    CONVERT(is_hairpin, HAIRPIN)
    CONVERT(is_hairpin_segment, HAIRPIN_SEGMENT)
    CONVERT(is_bend, BEND)
    CONVERT(is_tremolo_bar, TREMOLOBAR)
    CONVERT(is_measure_repeat, MEASURE_REPEAT)
    CONVERT(is_tuplet, TUPLET)
    CONVERT(is_note_dot, NOTEDOT)
    CONVERT(is_dynamic, DYNAMIC)
    CONVERT(is_expression, EXPRESSION)
    CONVERT(is_instrument_name, INSTRUMENT_NAME)
    CONVERT(is_accidental, ACCIDENTAL)
    CONVERT(is_text_line, TEXTLINE)
    CONVERT(is_text_line_segment, TEXTLINE_SEGMENT)
    CONVERT(is_pedal, PEDAL)
    CONVERT(is_pedal_segment, PEDAL_SEGMENT)
    CONVERT(is_ottava_segment, OTTAVA_SEGMENT)
    CONVERT(is_ledger_line, LEDGER_LINE)
    CONVERT(is_volta_segment, VOLTA_SEGMENT)
    CONVERT(is_note_line, NOTELINE)
    CONVERT(is_note_line_segment, NOTELINE_SEGMENT)
    CONVERT(is_trill, TRILL)
    CONVERT(is_trill_segment, TRILL_SEGMENT)
    CONVERT(is_let_ring, LET_RING)
    CONVERT(is_let_ring_segment, LET_RING_SEGMENT)
    CONVERT(is_gradual_tempo_change, GRADUAL_TEMPO_CHANGE)
    CONVERT(is_gradual_tempo_change_segment, GRADUAL_TEMPO_CHANGE_SEGMENT)
    CONVERT(is_vibrato, VIBRATO)
    CONVERT(is_palm_mute, PALM_MUTE)
    CONVERT(is_palm_mute_segment, PALM_MUTE_SEGMENT)
    CONVERT(is_whammy_bar, WHAMMY_BAR)
    CONVERT(is_whammy_bar_segment, WHAMMY_BAR_SEGMENT)
    CONVERT(is_rasgueado, RASGUEADO)
    CONVERT(is_rasgueado_segment, RASGUEADO_SEGMENT)
    CONVERT(is_harmonic_mark, HARMONIC_MARK)
    CONVERT(is_harmonic_mark_segment, HARMONIC_MARK_SEGMENT)
    CONVERT(is_pick_scrape, PICK_SCRAPE)
    CONVERT(is_pick_scrape_segment, PICK_SCRAPE_SEGMENT)
    CONVERT(is_vibrato_segment, VIBRATO_SEGMENT)
    CONVERT(is_symbol, SYMBOL)
    CONVERT(is_f_symbol, FSYMBOL)
    CONVERT(is_fingering, FINGERING)
    CONVERT(is_note_head, NOTEHEAD)
    CONVERT(is_partial_lyrics_line, PARTIAL_LYRICSLINE)
    CONVERT(is_partial_lyrics_line_segment, PARTIAL_LYRICSLINE_SEGMENT)
    CONVERT(is_figured_bass, FIGURED_BASS)
    CONVERT(is_figured_bass_item, FIGURED_BASS_ITEM)
    CONVERT(is_staff_state, STAFF_STATE)
    CONVERT(is_arpeggio, ARPEGGIO)
    CONVERT(is_chord_bracket, CHORD_BRACKET)
    CONVERT(is_image, IMAGE)
    CONVERT(is_chord_line, CHORDLINE)
    CONVERT(is_fret_diagram, FRET_DIAGRAM)
    CONVERT(is_harp_pedal_diagram, HARP_DIAGRAM)
    CONVERT(is_page, PAGE)
    CONVERT(is_text, TEXT)
    CONVERT(is_measure_number, MEASURE_NUMBER)
    CONVERT(is_mm_rest_range, MMREST_RANGE)
    CONVERT(is_staff_text, STAFF_TEXT)
    CONVERT(is_stave_sharing_label, STAVE_SHARING_LABEL)
    CONVERT(is_system_text, SYSTEM_TEXT)
    CONVERT(is_sound_flag, SOUND_FLAG)
    CONVERT(is_play_count_text, PLAY_COUNT_TEXT)
    CONVERT(is_play_tech_annotation, PLAYTECH_ANNOTATION)
    CONVERT(is_capo, CAPO)
    CONVERT(is_bracket_item, BRACKET_ITEM)
    CONVERT(is_score, SCORE)
    CONVERT(is_staff, STAFF)
    CONVERT(is_part, PART)
    CONVERT(is_shared_part, SHARED_PART)
    CONVERT(is_bagpipe_embellishment, BAGPIPE_EMBELLISHMENT)
    CONVERT(is_sticking, STICKING)
    CONVERT(is_grace_notes_group, GRACE_NOTES_GROUP)
    CONVERT(is_string_tunings, STRING_TUNINGS)
    CONVERT(is_time_tick_anchor, TIME_TICK_ANCHOR)
    CONVERT(is_parenthesis, PARENTHESIS)
    CONVERT(is_tapping_text, TAPPING_TEXT)
    CONVERT(is_hammer_on_pull_off, HAMMER_ON_PULL_OFF)
    CONVERT(is_hammer_on_pull_off_segment, HAMMER_ON_PULL_OFF_SEGMENT)
    CONVERT(is_hammer_on_pull_off_text, HAMMER_ON_PULL_OFF_TEXT)
    CONVERT(is_tapping, TAPPING)
    CONVERT(is_tapping_half_slur, TAPPING_HALF_SLUR)
    CONVERT(is_tapping_half_slur_segment, TAPPING_HALF_SLUR_SEGMENT)
    CONVERT(is_jianpu_octave_dot, JIANPU_OCTAVE_DOT)
    CONVERT(is_jianpu_duration_line, JIANPU_DURATION_LINE)
#undef CONVERT

    bool is_engraving_item() const noexcept { return element_type_traits(type_).is_engraving_item; }

    bool is_rest_family() const { return is_rest() || is_mm_rest() || is_measure_repeat(); }

    bool is_chord_rest() const { return is_rest_family() || is_chord(); }

    bool is_duration_element() const { return is_chord_rest() || is_tuplet(); }

    bool is_slur_tie() const { return is_slur() || is_tie(); }

    bool is_slur_tie_segment() const { return is_slur_segment() || is_tie_segment(); }

    bool is_s_line_segment() const;

    bool is_box() const { return is_v_box() || is_h_box() || is_t_box() || is_f_box(); }

    bool is_v_box_base() const { return is_v_box() || is_t_box() || is_f_box(); }

    bool is_measure_base() const { return is_measure() || is_box(); }

    bool is_text_base() const;

    bool is_text_line_base_segment() const {
        return is_hairpin_segment() || is_let_ring_segment() || is_gradual_tempo_change_segment() || is_text_line_segment() ||
               is_ottava_segment() || is_palm_mute_segment() || is_pick_scrape_segment() || is_whammy_bar_segment() ||
               is_rasgueado_segment() || is_harmonic_mark_segment() || is_pedal_segment() || is_volta_segment() || is_note_line_segment();
    }

    bool is_slur() const {
        return type() == ElementType::SLUR || type() == ElementType::HAMMER_ON_PULL_OFF || type() == ElementType::TAPPING_HALF_SLUR;
    }

    bool is_slur_segment() const {
        return type() == ElementType::SLUR_SEGMENT || type() == ElementType::HAMMER_ON_PULL_OFF_SEGMENT ||
               type() == ElementType::TAPPING_HALF_SLUR_SEGMENT;
    }

    bool is_line_segment() const {
        return is_glissando_segment() || is_lyrics_line_segment() || is_text_line_base_segment() || is_trill_segment() ||
               is_vibrato_segment() || is_guitar_bend_segment() || is_guitar_bend_hold_segment();
    }

    bool is_tie_segment() const {
        return type() == ElementType::TIE_SEGMENT || type() == ElementType::LAISSEZ_VIB_SEGMENT ||
               type() == ElementType::PARTIAL_TIE_SEGMENT;
    }

    bool is_tie() const { return type() == ElementType::TIE || type() == ElementType::LAISSEZ_VIB || type() == ElementType::PARTIAL_TIE; }

    bool is_spanner_segment() const { return is_line_segment() || is_text_line_base_segment() || is_slur_segment() || is_tie_segment(); }

    bool is_b_symbol() const { return is_image() || is_symbol(); }

    bool is_text_line_base() const {
        return is_hairpin() || is_let_ring() || is_gradual_tempo_change() || is_text_line() || is_ottava() || is_palm_mute() ||
               is_pick_scrape() || is_whammy_bar() || is_rasgueado() || is_harmonic_mark() || is_pedal() || is_volta() || is_note_line();
    }

    bool is_lyrics_line() const { return type() == ElementType::LYRICSLINE || type() == ElementType::PARTIAL_LYRICSLINE; }

    bool is_lyrics_line_segment() const {
        return type() == ElementType::LYRICSLINE_SEGMENT || type() == ElementType::PARTIAL_LYRICSLINE_SEGMENT;
    }

    bool is_s_line() const {
        return is_text_line_base() || is_trill() || is_glissando() || is_vibrato() || is_guitar_bend() || is_guitar_bend_hold();
    }

    bool is_spanner() const { return is_slur() || is_tie() || is_lyrics_line() || is_s_line(); }

    bool is_staff_text_base() const {
        return is_staff_text() || is_stave_sharing_label() || is_system_text() || is_triplet_feel() || is_play_tech_annotation() ||
               is_capo() || is_string_tunings();
    }

    bool is_articulation_family() const { return is_articulation() || is_ornament() || is_tapping(); }

    bool is_articulation_or_fermata() const { return is_articulation_family() || is_fermata(); }
};

template <typename... ParentTypes>
template <typename T>
T *DummyParentOr<ParentTypes...>::as() const {
    return parent_ && !parent_->is_type(ElementType::DUMMY) ? static_cast<T *>(parent_) : nullptr;
}

//---------------------------------------------------
// safe casting of EngravingObject
//
// Example for ChordRest:
//
//    ChordRest* toChordRest(EngravingItem* e)
//---------------------------------------------------

static inline Rest *to_rest(EngravingObject *e) {
    assert(!e || e->is_rest_family());
    return (Rest *) e;
}

static inline const Rest *to_rest(const EngravingObject *e) {
    assert(!e || e->is_rest_family());
    return (const Rest *) e;
}

static inline Articulation *to_articulation(EngravingObject *e) {
    assert(!e || e->is_articulation_family());
    return (Articulation *) e;
}

static inline const Articulation *to_articulation(const EngravingObject *e) {
    assert(!e || e->is_articulation_family());
    return (const Articulation *) e;
}

static inline Arpeggio *to_arpeggio(EngravingObject *e) {
    assert(!e || e->is_arpeggio() || e->is_chord_bracket());
    return (Arpeggio *) e;
}

static inline const Arpeggio *to_arpeggio(const EngravingObject *e) {
    assert(!e || e->is_arpeggio() || e->is_chord_bracket());
    return (const Arpeggio *) e;
}

#define CONVERT(a, cast_name, predicate)                         \
    static inline a *cast_name(EngravingObject *e) {             \
        assert(!e || e->predicate());                            \
        return (a *) e;                                          \
    }                                                            \
    static inline const a *cast_name(const EngravingObject *e) { \
        assert(!e || e->predicate());                            \
        return (const a *) e;                                    \
    }

CONVERT(EngravingItem, to_engraving_item, is_engraving_item)
CONVERT(Note, to_note, is_note)
CONVERT(Chord, to_chord, is_chord)
CONVERT(BarLine, to_bar_line, is_bar_line)
CONVERT(Ornament, to_ornament, is_ornament)
CONVERT(Fermata, to_fermata, is_fermata)
CONVERT(Marker, to_marker, is_marker)
CONVERT(Clef, to_clef, is_clef)
CONVERT(KeySig, to_key_sig, is_key_sig)
CONVERT(TimeSig, to_time_sig, is_time_sig)
CONVERT(Measure, to_measure, is_measure)
CONVERT(MeasureBase, to_measure_base, is_measure_base)
CONVERT(DurationElement, to_duration_element, is_duration_element)
CONVERT(ChordRest, to_chord_rest, is_chord_rest)
CONVERT(TempoText, to_tempo_text, is_tempo_text)
CONVERT(Breath, to_breath, is_breath)
CONVERT(Box, to_box, is_box)
CONVERT(HBox, to_h_box, is_h_box)
CONVERT(VBox, to_v_box, is_v_box)
CONVERT(TBox, to_t_box, is_t_box)
CONVERT(FBox, to_f_box, is_f_box)
CONVERT(Spanner, to_spanner, is_spanner)
CONVERT(SpannerSegment, to_spanner_segment, is_spanner_segment)
CONVERT(Glissando, to_glissando, is_glissando)
CONVERT(GlissandoSegment, to_glissando_segment, is_glissando_segment)
CONVERT(GuitarBend, to_guitar_bend, is_guitar_bend)
CONVERT(GuitarBendSegment, to_guitar_bend_segment, is_guitar_bend_segment)
CONVERT(GuitarBendHold, to_guitar_bend_hold, is_guitar_bend_hold)
CONVERT(GuitarBendHoldSegment, to_guitar_bend_hold_segment, is_guitar_bend_hold_segment)
CONVERT(GuitarBendText, to_guitar_bend_text, is_guitar_bend_text)
CONVERT(SystemDivider, to_system_divider, is_system_divider)
CONVERT(RehearsalMark, to_rehearsal_mark, is_rehearsal_mark)
CONVERT(Bend, to_bend, is_bend)
CONVERT(TripletFeel, to_triplet_feel, is_triplet_feel)
CONVERT(Harmony, to_harmony, is_harmony)
CONVERT(Jump, to_jump, is_jump)
CONVERT(StaffText, to_staff_text, is_staff_text)
CONVERT(StaveSharingLabel, to_stave_sharing_label, is_stave_sharing_label);
CONVERT(StaffTextBase, to_staff_text_base, is_staff_text_base)
CONVERT(TextBase, to_text_base, is_text_base)
CONVERT(TextLineBase, to_text_line_base, is_text_line_base)
CONVERT(TextLineBaseSegment, to_text_line_base_segment, is_text_line_base_segment)
CONVERT(PlayCountText, to_play_count_text, is_play_count_text)
CONVERT(PlayTechAnnotation, to_play_tech_annotation, is_play_tech_annotation)
CONVERT(Capo, to_capo, is_capo)
CONVERT(Ottava, to_ottava, is_ottava)
CONVERT(LayoutBreak, to_layout_break, is_layout_break)
CONVERT(Segment, to_segment, is_segment)
CONVERT(System, to_system, is_system)
CONVERT(Lyrics, to_lyrics, is_lyrics)
CONVERT(Stem, to_stem, is_stem)
CONVERT(Beam, to_beam, is_beam)
CONVERT(Hook, to_hook, is_hook)
CONVERT(StemSlash, to_stem_slash, is_stem_slash)
CONVERT(SLine, to_s_line, is_s_line)
CONVERT(LineSegment, to_line_segment, is_line_segment)
CONVERT(Slur, to_slur, is_slur)
CONVERT(SlurSegment, to_slur_segment, is_slur_segment)
CONVERT(Tie, to_tie, is_tie)
CONVERT(TieSegment, to_tie_segment, is_tie_segment)
CONVERT(SlurTie, to_slur_tie, is_slur_tie)
CONVERT(SlurTieSegment, to_slur_tie_segment, is_slur_tie_segment)
CONVERT(LaissezVibSegment, to_laissez_vib_segment, is_laissez_vib_segment)
CONVERT(PartialTieSegment, to_partial_tie_segment, is_partial_tie_segment)
CONVERT(Spacer, to_spacer, is_spacer)
CONVERT(StaffLines, to_staff_lines, is_staff_lines)
CONVERT(Ambitus, to_ambitus, is_ambitus)
CONVERT(Bracket, to_bracket, is_bracket)
CONVERT(InstrumentChange, to_instrument_change, is_instrument_change)
CONVERT(StaffTypeChange, to_staff_type_change, is_staff_type_change)
CONVERT(Text, to_text, is_text)
CONVERT(MeasureNumber, to_measure_number, is_measure_number)
CONVERT(MMRestRange, to_mm_rest_range, is_mm_rest_range)
CONVERT(Hairpin, to_hairpin, is_hairpin)
CONVERT(HairpinSegment, to_hairpin_segment, is_hairpin_segment)
CONVERT(TremoloBar, to_tremolo_bar, is_tremolo_bar)
CONVERT(MeasureRepeat, to_measure_repeat, is_measure_repeat)
CONVERT(MMRest, to_mm_rest, is_mm_rest)
CONVERT(Tuplet, to_tuplet, is_tuplet)
CONVERT(NoteDot, to_note_dot, is_note_dot)
CONVERT(Dynamic, to_dynamic, is_dynamic)
CONVERT(Expression, to_expression, is_expression)
CONVERT(InstrumentName, to_instrument_name, is_instrument_name)
CONVERT(Accidental, to_accidental, is_accidental)
CONVERT(TextLine, to_text_line, is_text_line)
CONVERT(TextLineSegment, to_text_line_segment, is_text_line_segment)
CONVERT(Pedal, to_pedal, is_pedal)
CONVERT(PedalSegment, to_pedal_segment, is_pedal_segment)
CONVERT(OttavaSegment, to_ottava_segment, is_ottava_segment)
CONVERT(LedgerLine, to_ledger_line, is_ledger_line)
CONVERT(Volta, to_volta, is_volta)
CONVERT(VoltaSegment, to_volta_segment, is_volta_segment)
CONVERT(NoteLine, to_note_line, is_note_line)
CONVERT(NoteLineSegment, to_note_line_segment, is_note_line_segment)
CONVERT(Trill, to_trill, is_trill)
CONVERT(TrillSegment, to_trill_segment, is_trill_segment)
CONVERT(LetRing, to_let_ring, is_let_ring)
CONVERT(LetRingSegment, to_let_ring_segment, is_let_ring_segment)
CONVERT(GradualTempoChange, to_gradual_tempo_change, is_gradual_tempo_change)
CONVERT(GradualTempoChangeSegment, to_gradual_tempo_change_segment, is_gradual_tempo_change_segment)
CONVERT(Vibrato, to_vibrato, is_vibrato)
CONVERT(VibratoSegment, to_vibrato_segment, is_vibrato_segment)
CONVERT(PalmMute, to_palm_mute, is_palm_mute)
CONVERT(PalmMuteSegment, to_palm_mute_segment, is_palm_mute_segment)
CONVERT(WhammyBar, to_whammy_bar, is_whammy_bar)
CONVERT(WhammyBarSegment, to_whammy_bar_segment, is_whammy_bar_segment)
CONVERT(Rasgueado, to_rasgueado, is_rasgueado)
CONVERT(RasgueadoSegment, to_rasgueado_segment, is_rasgueado_segment)
CONVERT(HarmonicMark, to_harmonic_mark, is_harmonic_mark)
CONVERT(HarmonicMarkSegment, to_harmonic_mark_segment, is_harmonic_mark_segment)
CONVERT(PickScrape, to_pick_scrape, is_pick_scrape)
CONVERT(PickScrapeSegment, to_pick_scrape_segment, is_pick_scrape_segment)
CONVERT(Symbol, to_symbol, is_symbol)
CONVERT(FSymbol, to_f_symbol, is_f_symbol)
CONVERT(BSymbol, to_b_symbol, is_b_symbol)
CONVERT(Fingering, to_fingering, is_fingering)
CONVERT(NoteHead, to_note_head, is_note_head)
CONVERT(LyricsLine, to_lyrics_line, is_lyrics_line)
CONVERT(LyricsLineSegment, to_lyrics_line_segment, is_lyrics_line_segment)
CONVERT(FiguredBass, to_figured_bass, is_figured_bass)
CONVERT(FiguredBassItem, to_figured_bass_item, is_figured_bass_item)
CONVERT(StaffState, to_staff_state, is_staff_state)
CONVERT(ChordBracket, to_chord_bracket, is_chord_bracket)
CONVERT(Image, to_image, is_image)
CONVERT(ChordLine, to_chord_line, is_chord_line)
CONVERT(FretDiagram, to_fret_diagram, is_fret_diagram)
CONVERT(HarpPedalDiagram, to_harp_pedal_diagram, is_harp_pedal_diagram)
CONVERT(Page, to_page, is_page)
CONVERT(SystemText, to_system_text, is_system_text)
CONVERT(BracketItem, to_bracket_item, is_bracket_item)
CONVERT(Staff, to_staff, is_staff)
CONVERT(Part, to_part, is_part)
CONVERT(SharedPart, to_shared_part, is_shared_part)
CONVERT(BagpipeEmbellishment, to_bagpipe_embellishment, is_bagpipe_embellishment)
CONVERT(Sticking, to_sticking, is_sticking)
CONVERT(GraceNotesGroup, to_grace_notes_group, is_grace_notes_group)
CONVERT(DeadSlapped, to_dead_slapped, is_dead_slapped)
CONVERT(StringTunings, to_string_tunings, is_string_tunings)
CONVERT(SoundFlag, to_sound_flag, is_sound_flag)
CONVERT(TimeTickAnchor, to_time_tick_anchor, is_time_tick_anchor)
CONVERT(LaissezVib, to_laissez_vib, is_laissez_vib)
CONVERT(PartialTie, to_partial_tie, is_partial_tie)
CONVERT(PartialLyricsLine, to_partial_lyrics_line, is_partial_lyrics_line)
CONVERT(PartialLyricsLineSegment, to_partial_lyrics_line_segment, is_partial_lyrics_line_segment)
CONVERT(Parenthesis, to_parenthesis, is_parenthesis)
CONVERT(HammerOnPullOff, to_hammer_on_pull_off, is_hammer_on_pull_off)
CONVERT(HammerOnPullOffSegment, to_hammer_on_pull_off_segment, is_hammer_on_pull_off_segment)
CONVERT(HammerOnPullOffText, to_hammer_on_pull_off_text, is_hammer_on_pull_off_text)
CONVERT(Tapping, to_tapping, is_tapping)
CONVERT(TappingHalfSlur, to_tapping_half_slur, is_tapping_half_slur)
CONVERT(TappingHalfSlurSegment, to_tapping_half_slur_segment, is_tapping_half_slur_segment)
CONVERT(JianpuOctaveDot, to_jianpu_octave_dot, is_jianpu_octave_dot)
CONVERT(JianpuDurationLine, to_jianpu_duration_line, is_jianpu_duration_line)
#undef CONVERT
} // namespace mu::engraving
