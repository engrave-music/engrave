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

/**
 \file
 Definition of Score class.
*/

#include <loia/arc.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../automation/automationtypes_fwd.h"
#include "../editing/cmd.h"
#include "../engravingerrors.h"
#include "../engravingservices.h"
#include "../infrastructure/dompoolstore.h"
#include "../infrastructure/linkgrouppool.h"
#include "../rendering/layoutoptions.h"
#include "../style/pagestyle.h"
#include "../style/style.h"
#include "../types/constants.h"
#include "chordlist.h"
#include "mscore.h"
#include "normalization/normalize.h"
#include "noteval.h"
#include "ownedptr.h"
#include "property.h"
#include "rangelock.h"
#include "segment.h"
#include "spannermap.h"
#include "synthesizerstate.h"
#include "tuplet.h"

namespace mu::engraving::rw {
struct Reader;
} // namespace mu::engraving::rw

namespace mu::engraving::write {
struct Writer;
} // namespace mu::engraving::write

namespace mu::engraving {
struct ScoreOrder;
struct PaddingTables;
struct DummyParent;
struct GuitarBend;
enum class GuitarBendType : unsigned char;
struct StringTunings;
struct StringData;
struct Instrument;

struct Articulation;
struct Box;
struct Chord;
struct ChordRest;
struct Element;
struct Excerpt;
struct Harmony;
struct InstrumentTemplate;
struct KeyList;
struct KeySigEvent;
struct LayoutBoundaries;
struct Lyrics;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct MutationSession;
struct Note;
struct Page;
struct Part;
struct RehearsalMark;
struct RepeatList;
struct RepeatSegmentInfo;
struct Rest;
struct Score;
struct EngravingFont;
struct Segment;
struct Slur;
struct Spanner;
struct Staff;
struct MStaff;
struct System;
struct TDuration;
struct TempoTimeline;
struct Text;
struct TimeSig;
struct TimeSigMap;
struct Tuplet;

struct Interval;

enum class BeatType : unsigned char;
enum class Key : signed char;
enum class NoteType : unsigned char;
enum class SegmentType;
enum class OttavaType : unsigned char;
enum class Prefer : char;
enum class AccidentalType : unsigned char;
enum class LayoutBreakType : unsigned char;
enum class SystemDividerType : unsigned char;

// A cache that follows the committed changes of a master score (the playback
// model). MasterScore calls it synchronously, in registration order, when a
// transaction commits or an undo/redo completes.

//   @P composer        string            composer of the score (read only)
//   @P duration        int               duration of score in seconds (read only)
//   @P excerpts        array[Excerpt]    the list of the excerpts (linked parts)
//   @P firstMeasure    Measure           the first measure of the score (read only)
//   @P firstMeasureMM  Measure           the first multi-measure rest measure of the score (read only)
//   @P harmonyCount    int               number of harmony items (read only)
//   @P hasHarmonies    bool              score has chord symbols (read only)
//   @P hasLyrics       bool              score has lyrics (read only)
//   @P keysig          int               key signature at the start of the score (read only)
//   @P lastMeasure     Measure           the last measure of the score (read only)
//   @P lastMeasureMM   Measure           the last multi-measure rest measure of the score (read only)
//   @P lastSegment     Segment           the last score segment (read-only)
//   @P lyricCount      int               number of lyric items (read only)
//   @P name            string            name of the score
//   @P nmeasures       int               number of measures (read only)
//   @P npages          int               number of pages (read only)
//   @P nstaves         int               number of staves (read only)
//   @P ntracks         int               number of tracks (staves * 4) (read only)
// not to be documented?
//   @P parts           array[Part]       the list of parts (read only)
//
//    a Score has always an associated MasterScore

struct ScoreSlotTable {
    struct Slot {
        Score *score = nullptr;
        loia::u32 generation = 1;
    };

    loia::Vec<Slot> slots;

    DomId register_score(Score *score) {
        for (loia::usize i = 0; i < slots.size(); ++i) {
            if (!slots[i].score && slots[i].generation < DomId::max_generation) {
                slots[i].score = score;
                return DomId::make(static_cast<loia::u32>(i + 1u), slots[i].generation, ElementType::SCORE);
            }
        }
        slots.push_back(Slot{score, 1u});
        return DomId::make(static_cast<loia::u32>(slots.size()), 1u, ElementType::SCORE);
    }

    void unregister_score(DomId id) noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return;
        Slot &slot = slots[idx];
        if (slot.generation != id.generation()) return;
        slot.score = nullptr;
        if (slot.generation < DomId::max_generation) ++slot.generation;
    }

    Score *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return nullptr;
        const Slot &slot = slots[idx];
        return slot.score && slot.generation == id.generation() ? slot.score : nullptr;
    }
};

struct Score : EngravingObject {
private:
    // Declared first so score_slots_, dom_pool_, and link_pool_ outlive all DOM children and layout teardown.
    loia::Optional<loia::Box<ScoreSlotTable>> owned_score_slots_;
    ScoreSlotTable *score_slots_ = nullptr;
    loia::Optional<loia::Box<DomPoolStore>> owned_dom_pool_;
    DomPoolStore *dom_pool_ = nullptr;
    loia::Optional<loia::Box<LinkGroupPool>> owned_link_pool_;
    LinkGroupPool *link_pool_ = nullptr;
    // Borrowed from Document's output owner, or renderer-owned import scratch.
    rendering::score::LayoutDataStore *layout_data_store_ = nullptr;
    DomPoolStore *layout_dom_pool_ = nullptr;
    DECLARE_CLASSOF(ElementType::SCORE)

public:
    const EngravingServices &services() const { return services_; }

    EngravingConfiguration *configuration() const { return services_.configuration; }

    EngravingFontsProvider *engraving_fonts() const { return services_.engraving_fonts; }

    rendering::score::ScoreRenderer *renderer() const { return services_.renderer; }

    Score(const Score &) = delete;
    Score &operator=(const Score &) = delete;
    ~Score();
    Score *clone();

    bool is_master() const { return is_master_; }

    bool read_only() const;

    static void on_element_destruction(EngravingItem *se);
    // Whether the score has not started destructing: code that reaches a score
    // through a pointer it does not own checks this before touching it.
    static bool is_alive(const Score *score);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    DummyParent *dummy() const { return resolve(dummy_); }

    DomHandleRange<EngravingObject> owned_children() const noexcept {
        return DomHandleRange<EngravingObject>(this, owned_children_.as_span());
    }

    const loia::Vec<ObjectId> &owned_child_ids() const noexcept { return owned_children_; }

    bool no_staves() const { return staves_.empty(); }

    void insert_part(Part *, loia::usize target_part_idx);
    void append_part(Part *);
    void remove_part(Part *);
    void insert_staff(Staff *, staff_idx_t);
    void append_staff(Staff *);
    void cmd_remove_staff(staff_idx_t staff_idx);
    void remove_staff(Staff *);
    void add_measure(MeasureBase *, MeasureBase *);

    Excerpt *excerpt() { return excerpt_; }

    void set_excerpt(Excerpt *e) { excerpt_ = e; }

    void cmd_remove_part(Part *);

    void remove_chord_rest(ChordRest *cr, bool clear_segment);

    DomHandleRange<Staff> staves() const noexcept { return DomHandleRange<Staff>(this, staves_.as_span()); }

    const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    loia::usize nstaves() const { return staves_.size(); }

    loia::usize visible_staves_count() const;
    bool all_staves_invisible() const;

    loia::usize ntracks() const { return staves_.size() * ::mu::engraving::voices; }

    staff_idx_t staff_idx(const Staff *) const;
    staff_idx_t staff_idx(const Part *) const;

    Staff *staff(loia::usize n) const { return (n < staves_.size()) ? resolve(staves_[n]) : nullptr; }

    Staff *staff_by_id(const muse::ID &staff_id) const;
    Part *part_by_id(const muse::ID &part_id) const;

    void clear_system_object_staves();
    void add_system_object_staff(Staff *staff, loia::usize position = muse::nidx);
    void remove_system_object_staff(Staff *staff);

    loia::Vec<Staff *> system_object_staves() const;

    const loia::Vec<StaffId> &system_object_staff_ids() const noexcept { return system_object_staves_; }

    const loia::Vec<Staff *> system_object_staves_with_top_staff() const;

    void add_element_linked(EngravingItem *element, bool add_to_linked_staves = true, bool ctrl_modifier = false,
                            EngravingItem *element_to_relink = nullptr);
    void add_cr(ChordRest *element, Measure *, const Fraction &tick);
    void remove_element_linked(EngravingItem *element, bool remove_linked = true);
    void change_spanner_elements(Spanner *spanner, EngravingItem *start_element, EngravingItem *end_element);
    void change_element(EngravingItem *old_element, EngravingItem *new_element);
    void change_chord_rest_len(ChordRest *cr, const TDuration &);
    void remove_part_tracked(Part *part, loia::usize part_idx = muse::nidx);
    void insert_part_tracked(Part *part, loia::usize target_part_index);
    void remove_staff_tracked(Staff *staff);
    void insert_staff_tracked(Staff *staff, staff_idx_t idx, bool create_rests = true);

    MutationSession *mutation_session() const;
    void remove_measures(Measure *, Measure *, bool preserve_ties = false, bool move_staff_type_changes = true);
    void change_measure_repeat_count(Measure *m, int count, staff_idx_t staff_idx);
    void insert_time_linked(const Fraction &tick, const Fraction &len);
    void change_style_val(Sid idx, const PropertyValue &v);

    void change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t input_staff, bool change_links_parents = true);

    void update_play_count_text(Measure *m);
    void change_bar_line_type(BarLine *bl, BarLineType bar_type, bool all_staves, bool replace = false);

    void update_instrument_change_transpositions(KeySigEvent &key, Staff *staff, const Fraction &tick);

    Note *set_grace_note(Chord *, int pitch, NoteType type, int len, loia::usize index = 0);
    Note *set_grace_note(Chord *, int pitch, NoteType type, const TDuration &duration, loia::usize index = 0);

    GuitarBend *add_guitar_bend(GuitarBendType type, Note *note, Note *end_note = nullptr);

    Segment *set_note_rest_at(Segment *, track_idx_t track, NoteVal nval, Fraction, DirectionV stem_direction = DirectionV::AUTO,
                              bool force_accidental = false, const loia::FlatSet<SymId> &articulation_ids = {}, bool rhythmic = false,
                              EngravingItem **last_entered = nullptr);
    Segment *set_note_rest(Segment *, track_idx_t track, NoteVal nval, Fraction, DirectionV stem_direction = DirectionV::AUTO,
                           bool force_accidental = false, const loia::FlatSet<SymId> &articulation_ids = {}, bool rhythmic = false);
    void change_c_rlen(ChordRest *cr, const TDuration &);
    void change_c_rlen(ChordRest *cr, const Fraction &, bool fill_with_rest = true);

    Fraction make_gap(Segment *, track_idx_t track, const Fraction &, Tuplet *, bool keep_chord = false, bool delete_annotations = true);

    Rest *add_rest(const Fraction &tick, track_idx_t track, TDuration, Tuplet *);
    Rest *add_rest(Segment *seg, track_idx_t track, TDuration d, Tuplet *);
    Chord *add_chord(const Fraction &tick, TDuration d, Chord *oc, bool gen_tie, Tuplet *tuplet);

    Tuplet *add_tuplet(ChordRest *destination_chord_rest, Fraction ratio, TupletNumberType number_type, TupletBracketType bracket_type);
    Tuplet *add_tuplet(ChordRest *destination_chord_rest, const Fraction &ratio, const TDuration &base_len, TupletNumberType number_type,
                       TupletBracketType bracket_type);
    bool can_add_tuplet(const ChordRest *chord_rest, const Fraction &ratio, const TDuration &base_len) const;

    ChordRest *add_clone(ChordRest *cr, const Fraction &tick, const TDuration &d);
    Rest *set_rest(const Fraction &tick, track_idx_t track, const Fraction &, bool use_dots, Tuplet *tuplet,
                   bool use_full_measure_rest = true);
    loia::Vec<Rest *> set_rests(const Fraction &tick, track_idx_t track, const Fraction &l, bool use_dots, Tuplet *tuplet,
                                bool use_full_measure_rest = true);

    // undo/redo ops
    void add_element(EngravingItem *);
    void add_element_tracked(EngravingItem *);
    void remove_element(EngravingItem *);
    void remove_element_tracked(EngravingItem *);

    Slur *add_slur(ChordRest *first_chord_rest, ChordRest *second_chord_rest, const Slur *slur_template);
    TextBase *add_text(TextStyleType type, EngravingItem *destination_element = nullptr);

    void delete_item(EngravingItem *);
    void delete_measures(MeasureBase *first_measure, MeasureBase *last_measure, bool preserve_ties = false);
    void restore_initial_key_sig_and_time_sig();
    void reconnect_slurs(MeasureBase *mb_start, MeasureBase *mb_last);

    void update();

    void set_update_all();
    void set_layout_all(staff_idx_t staff = muse::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);
    CmdState &cmd_state();
    const CmdState &cmd_state() const;
    void add_layout_flags(LayoutFlags);
    void set_instruments_changed(bool);

    DomHandleRange<Part> parts() const noexcept { return DomHandleRange<Part>(this, parts_.as_span()); }

    const loia::Vec<PartId> &part_ids() const noexcept { return parts_; }

    loia::usize visible_part_count() const;
    loia::Vec<Part *> visible_parts() const;
    loia::Vec<SharedPart *> shared_parts() const;
    bool has_shared_parts() const;

    using StaffAccepted = loia::Optional<loia::FnRef<bool(const Staff &)>>;
    loia::FlatSet<staff_idx_t> staff_idx_set_from_range(const track_idx_t track_from, const track_idx_t track_to,
                                                        StaffAccepted staff_accepted = loia::nullopt) const;

    void append_part(const InstrumentTemplate *);
    void sort_system_objects(loia::Vec<staff_idx_t> &dst);
    void sort_staves(loia::Vec<staff_idx_t> &dst);

    Measure *tick2measure(const Fraction &tick) const;
    Measure *tick2measure_mm(const Fraction &tick) const;
    MeasureBase *tick2measure_base(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first, SegmentType st, bool use_m_mrest = false) const;

    Segment *find_rendered_segment(const Fraction &tick, bool first, SegmentType type, bool use_mmrest = false) const;

    Segment *find_rendered_right_segment(const Fraction &tick, bool use_mmrest = false, SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2segment(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first, SegmentType st) const;
    Segment *tick2segment_mm(const Fraction &tick) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first) const;
    Segment *tick2left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    Segment *find_rendered_left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2right_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    Segment *tick2left_segment_mm(const Fraction &tick) { return tick2left_segment(tick, /* useMMRest */ true); }

    void update_ticks_and_time_sig_map(bool sync_mm_rests = true);

    void update_ticks_and_time_sig_map_later() { need_update_ticks_and_time_sig_map_ = true; }

    bool need_update_ticks_and_time_sig_map() const { return need_update_ticks_and_time_sig_map_; }

    MeasureBase *get_next_prev_section_break(MeasureBase *, bool) const;
    EngravingItem *get_score_element_of_measure_base(MeasureBase *) const;

    int file_division(int t) const {
        return static_cast<int>((static_cast<loia::i64>(t) * Constants::division + file_division_ / 2) / file_division_);
    }

    void set_file_division(int t) { file_division_ = t; }

    bool dirty() const;

    bool saved_capture() const { return saved_capture_; }

    void set_saved_capture(bool v) { saved_capture_ = v; }

    bool has_corrupted_measures() const { return corrupted_; }

    void set_has_corrupted_measures(bool val) { corrupted_ = val; }

    bool is_open() const;
    void set_is_open(bool open);

    ChordList *chord_list() { return &chord_list_; }

    const ChordList *chord_list() const { return &chord_list_; }

    void check_chord_list();

    MStyle &style() { return style_; }

    const MStyle &style() const { return style_; }

    PageSizeGetAccessor page_size() const { return PageSizeGetAccessor(style_); }

    PageSizeSetAccessor page_size() { return PageSizeSetAccessor(style_); }

    void reset_style_value(Sid style_to_reset);

    void set_style(const MStyle &s, const bool overlap = false);

    // These position are in ticks and not uticks
    Fraction loop_in_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_IN); }

    Fraction loop_out_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_OUT); }

    void set_loop_in_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_IN, tick); }

    void set_loop_out_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_OUT, tick); }

    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void spatium_changed(double old_value, double new_value);
    void style_changed_impl();

    BeatType tick2beat_type(const Fraction &tick) const;

    int msc_version() const { return msc_version_; }

    void set_msc_version(int v) { msc_version_ = v; }

    void add_lyrics(const Fraction &tick, staff_idx_t staff_idx, const loia::String &);

    void update_swing();

    void update_capo(bool ignore_notation_update = false);
    void update_channel();

    void cmd_concert_pitch_changed(bool);

    TimeSigMap *sigmap() const;

    BeatsPerSecond tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo_at_utick(int utick) const;

    Text *get_text(TextStyleType subtype) const;

    ScoreOrder score_order() const;
    void set_score_order(ScoreOrder order);
    void update_braces_and_barlines(Part *part, loia::usize index);
    void set_brackets_and_barlines();
    void remap_brackets_and_barlines();

    void cmd_delete_tuplet(Tuplet *, bool replace_with_rest);

    void adjust_key_sigs(track_idx_t sidx, track_idx_t eidx, KeyList km);
    KeyList key_list() const;

    /// To be used together with setExpandRepeats.
    /// For bigger operations, where suboperations might also use it,
    /// where those need to have the same value for expandRepeats.
    const RepeatList &repeat_list() const;
    /// For small, one-step operations, where you need to get the relevant repeatList just once
    const RepeatList &repeat_list(bool expand_repeats) const;
    /// Read-only snapshot, safe to call mid-edit (e.g. before a structural change invalidates the current repeatList)
    loia::Vec<RepeatSegmentInfo> repeat_segment_info_list(bool expand_repeats) const;
    /// Always the repeat-expanded list, regardless of the current playback setting
    const RepeatList &expanded_repeat_list() const;

    void invalidate_repeat_list();

    double utick2utime(int tick) const;
    int utime2utick(double utime) const;

    const TempoTimeline &tempo_timeline() const;
    const TempoTimeline &tempo_timeline(bool expand_repeats) const;
    void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);

    loia::usize npages() const { return pages().size(); }

    page_idx_t page_idx(const Page *page) const { return muse::index_of(pages(), page); }

    const loia::Vec<Page *> &pages() const;

    loia::Vec<Page *> &pages();

    const loia::Vec<System *> &systems() const;

    loia::Vec<System *> &systems();

    MeasureBaseList *measures() { return &measures_; }

    const MeasureBaseList *measures() const { return &measures_; }

    bool check_has_measures() const;

    MeasureBase *first() const noexcept { return measures_.first(); }

    MeasureBase *first_mm() const;

    MeasureBase *last() const noexcept { return measures_.last(); }

    Measure *first_measure() const;
    Measure *first_measure_mm() const;
    Measure *last_measure() const;
    Measure *last_measure_mm() const;
    MeasureBase *measure(int idx) const;
    Measure *cr_measure(int idx) const;

    Fraction end_tick() const;

    Segment *first_segment(SegmentType s) const;
    Segment *first_segment_mm(SegmentType s) const;
    Segment *last_segment() const;
    Segment *last_segment_mm() const;

    void connect_ties(bool silent = false);
    void remove_stale_tie_jump_points(bool undo = true);

    int file_division() const { return file_division_; } ///< division of current loading *.msc file

    void split_staff(staff_idx_t staff_idx, int split_point);
    void expand_voice(Segment *s, track_idx_t track);

    void cmd_create_tuplet(ChordRest *, Tuplet *);

    bool auto_layout_enabled() const;

    // Persistent geometry state: CmdState is reset after each mutation session.
    struct LayoutState {
        bool dirty = true;
        Fraction start{0, 1};
        Fraction end{-1, 1};
        loia::u64 whole_count = 0;
        loia::u64 range_count = 0;
        loia::u64 font_generation = 0;
        loia::u64 revision = 0;
        Fraction last_start{0, 1};
        Fraction last_end{-1, 1};
    };

    // Geometry consumers use this map after ensure_layout(); semantic readers
    // always keep the original source item. Copies are owned by display measures.
    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);

    LayoutState layout_state;

    rendering::score::LayoutDataStore *layout_data_store() const { return layout_data_store_; }

    void bind_layout_data_store(rendering::score::LayoutDataStore *store);

    DomPoolStore *dom_pool() const noexcept { return dom_pool_; }

    DomPoolStore *layout_dom_pool() const noexcept { return layout_dom_pool_; }

    [[gnu::noinline]] Score *resolve_score_slot(DomId id) const noexcept;

    template <typename T>
    T *resolve(DomHandle<T> h) const noexcept {
        if (h.is_null()) [[unlikely]]
            return nullptr;
        if constexpr (loia::is_same_v<T, MasterScore>) {
            if (h.id.type() == ElementType::SCORE) {
                Score *sc = resolve_score_slot(h.id);
                return sc && sc->is_master() ? static_cast<T *>(sc) : nullptr;
            }
            return nullptr;
        } else if constexpr (loia::is_same_v<T, Score>) {
            return h.id.type() == ElementType::SCORE ? resolve_score_slot(h.id) : nullptr;
        } else {
            if constexpr (loia::is_same_v<T, EngravingObject>) {
                if (h.id.type() == ElementType::SCORE) [[unlikely]] {
                    return resolve_score_slot(h.id);
                }
            }
            const DomPoolStore *pool = h.id.is_layout_pool() ? layout_dom_pool_ : dom_pool_;
            return pool ? pool->get_unchecked(h) : nullptr;
        }
    }

    EngravingObject *resolve_object(DomId id) const noexcept {
        if (id.is_null()) [[unlikely]]
            return nullptr;
        if (id.type() == ElementType::SCORE) [[unlikely]] {
            return resolve_score_slot(id);
        }
        const DomPoolStore *pool = id.is_layout_pool() ? layout_dom_pool_ : dom_pool_;
        return pool ? pool->get_object_unchecked(id) : nullptr;
    }

    LinkGroupPool *link_pool() const noexcept { return link_pool_; }

    NormalizeState normalize_state;
    // Installed on the master by Document; excerpts resolve through their master.
    loia::Optional<loia::Box<LayoutBoundaries>> layout_boundaries;
    void invalidate_layout(const Fraction &start, const Fraction &end);
    void invalidate_layouts(const Fraction &start, const Fraction &end);
    void ensure_layout();
    void layout_if_dirty();
    void do_layout();
    void do_layout_range(const Fraction &st, const Fraction &et);

    SynthesizerState &synthesizer_state() { return synthesizer_state_; }

    void set_synthesizer_state(const SynthesizerState &s);

    MasterScore *master_score() const { return master_score_; }

    void set_master_score(MasterScore *s) { master_score_ = s; }

    const loia::BTreeMap<loia::String, loia::String> &meta_tags() const { return *meta_tags_; }

    loia::BTreeMap<loia::String, loia::String> &meta_tags() {
        if (meta_tags_.use_count() > 1) {
            meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(*meta_tags_);
        }
        return *meta_tags_;
    }

    void set_meta_tags(const loia::BTreeMap<loia::String, loia::String> &t) {
        meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(t);
    }

    loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags_arc() const noexcept { return meta_tags_; }

    void restore_meta_tags_arc(loia::Arc<loia::BTreeMap<loia::String, loia::String>> arc) noexcept { meta_tags_ = loia::move(arc); }

    loia::String meta_tag(const loia::String &tag) const;
    void set_meta_tag(const loia::String &tag, const loia::String &val);

    int page_number_offset() const { return page_number_offset_; }

    void set_page_number_offset(int v) { page_number_offset_ = v; }

    const loia::String &mscore_version() const { return mscore_version_; }

    int mscore_revision() const { return mscore_revision_; }

    void set_mscore_version(const loia::String &val) { mscore_version_ = val; }

    void set_mscore_revision(int val) { mscore_revision_ = val; }

    //! NOTE Layout
    const LayoutOptions &layout_options() const { return layout_options_; }

    void set_layout_mode(LayoutMode lm) {
        if (layout_options_.mode == lm) return;
        layout_options_.mode = lm;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    void set_show_v_box(bool v) {
        if (layout_options_.is_show_v_box == v) return;
        layout_options_.is_show_v_box = v;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    double note_head_width() const { return layout_options_.note_head_width; }

    void set_note_head_width(double n) { layout_options_.note_head_width = n; }

    // temporary methods
    bool is_layout_mode(LayoutMode lm) const { return layout_options_.is_mode(lm); }

    LayoutMode layout_mode() const { return layout_options_.mode; }

    bool line_mode() const { return layout_options_.is_mode(LayoutMode::LINE); }

    bool linear_mode() const { return false; }

    // ----

    struct InsertMeasureOptions {
        InsertMeasureOptions() {}

        bool create_measure_rests = false;
        bool move_signatures_clef = true;
        bool clone_box_to_all_parts = true;
        bool move_staff_type_changes = true;
        bool ignore_bar_lines = false;
    };

    MeasureBase *insert_measure(ElementType type, MeasureBase *before_measure = nullptr,
                                const InsertMeasureOptions &options = InsertMeasureOptions());
    MeasureBase *insert_box(ElementType type, MeasureBase *before_measure = nullptr,
                            const InsertMeasureOptions &options = InsertMeasureOptions());
    MeasureBase *insert_box(MeasureBase *box, MeasureBase *before_measure = nullptr,
                            const InsertMeasureOptions &options = InsertMeasureOptions());

    loia::Vec<Score *> score_list();

    void append_measures(int num_measures);

    SpannerMap::MapView spanner() const noexcept { return spanner_.map(); }

    SpannerMap &spanner_map() { return spanner_; }

    const SpannerMap &spanner_map() const { return spanner_; }

    loia::Vec<Spanner *> spanner_list() const; // Return all spanners as a vector for Plugin API
    bool is_spanner_start_end(const Fraction &tick, track_idx_t track) const;
    void remove_spanner(Spanner *);
    void add_spanner(Spanner *, bool compute_start_end = true);
    void check_spanner(const Fraction &start_tick, const Fraction &last_tick, bool remove_orphans = true);

    loia::Vec<Spanner *> unmanaged_spanners() const;

    const loia::Vec<SpannerId> &unmanaged_spanner_ids() const noexcept { return unmanaged_spanner_; }

    void add_unmanaged_spanner(Spanner *);
    void remove_unmanaged_spanner(Spanner *);

    ChordRest *find_cr(Fraction tick, track_idx_t track) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, voice_idx_t voice) const;
    ChordRest *find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx) const;
    void insert_time(const Fraction &tick_pos, const Fraction &tick_len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    EngravingFont *engraving_font() const { return engraving_font_; }

    void set_engraving_font(EngravingFont *f) { engraving_font_ = f; }

    loia::Vec<staff_idx_t> unique_staves() const;

    loia::usize nmeasures() const;

    bool has_harmonies() const;
    int harmony_count() const;

    bool has_lyrics() const;
    int lyric_count() const;
    loia::Vec<Lyrics *> lyrics() const;
    loia::String extract_lyrics() const;

    int keysig() const;
    int duration() const;
    int duration_without_repeats() const;

    Measure *first_trailing_measure(ChordRest **cr = nullptr);

    EngravingResult<void> sanity_check_local();

    bool check_keys();

    void switch_to_page_mode();

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    /// For MasterScores: returns the filename without extension
    /// For Scores: returns the excerpt name
    loia::String name() const;

    void for_all_lyrics(loia::FnRef<void(Lyrics *)> f);

    void update_padding_tables();

    const PaddingTables &padding_tables() const;

    bool is_layout_allocation_active() const noexcept { return layout_alloc_depth_ > 0; }

    void begin_layout_allocation() noexcept { ++layout_alloc_depth_; }

    void end_layout_allocation() noexcept {
        LOIA_DEBUG_ASSERT(layout_alloc_depth_ > 0);
        --layout_alloc_depth_;
    }

    const RangeLocks *system_locks() const { return &system_locks_; }

    void add_system_lock(const RangeLock &lock);
    void remove_system_lock(const RangeLock &lock);

    void clear_system_locks() { system_locks_.clear(); }

    const RangeLocks *page_locks() const { return &page_locks_; }

    void add_page_lock(const RangeLock &lock);
    void remove_page_lock(const RangeLock &lock);

    void rebuild_fret_box();

    const auto &system_dividers() const { return system_dividers_; }

    const SystemDivider *system_divider(loia::usize system_idx, SystemDividerType type) const;
    void add_system_divider(loia::usize system_idx, OwnedPtr<SystemDivider> divider);

    AutomationDataConstPtr automation_data() const;

    friend struct Chord;

    BracketType bracket_type(staff_idx_t staff_idx, loia::usize idx) const;
    loia::usize bracket_span(staff_idx_t staff_idx, loia::usize idx) const;
    DomHandleRange<BracketItem> brackets(staff_idx_t staff_idx) const;
    loia::Vec<BracketItemId> &mut_bracket_ids(staff_idx_t staff_idx);
    loia::usize bracket_levels(staff_idx_t staff_idx) const;

protected:
    void on_time_inserted(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    friend struct MasterScore;
    explicit Score(const EngravingServices &services, bool is_master = false, MasterScore *master = nullptr);
    Score(MasterScore *, bool force_part_style = true);
    Score(MasterScore *, const MStyle &);

    int file_division_ = 0; // division of current loading *.msc file
    SynthesizerState synthesizer_state_;

private:

    friend struct CheckpointAccess;
    friend struct rw::Reader;
    friend struct write::Writer;

    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                     voice_idx_t voice) const;

    void check_score();

    loia::Vec<Fraction> split_gap_to_measure_boundaries(ChordRest *, Fraction);

    void rebuild_time_sig_map(Measure *m);

    void remove_stale_tie_jump_point(Tie *tie, bool undo = true);
    void reset_partial_slur(Slur *slur, bool undo);

    void delete_slurs_from_range(const Fraction &t1, const Fraction &t2, track_idx_t track_start, track_idx_t track_end);

    muse::ID new_staff_id() const;
    muse::ID new_part_id() const;

    void assign_id_if_need(Staff &staff) const;
    void assign_id_if_need(Part &part) const;

    void update_staves_number_for_systems();

    FBox *find_fret_box() const;

    const EngravingServices &services_;
    const bool is_master_ = false;
    MasterScore *master_score_ = nullptr;
    Excerpt *excerpt_ = nullptr;

    loia::String mscore_version_;
    int mscore_revision_ = 0;

    EngravingFont *engraving_font_ = nullptr;

    int page_number_offset_ = 0; // Offset for page numbers.

    MeasureBaseList measures_{this}; // here are the notes
    loia::Vec<PartId> parts_;
    loia::Vec<StaffId> staves_;
    loia::Vec<StaffId> system_object_staves_;
    RangeLocks system_locks_{this};

    RangeLocks page_locks_{this};

    SpannerMap spanner_{this};
    loia::Vec<SpannerId> unmanaged_spanner_;

    loia::Vec<loia::Vec<BracketItemId>> brackets_;

    //
    // objects generated by layout:
    //

    // Authored entries never participate in layout; systems own generated clones.
    loia::BTreeMap<loia::usize, loia::Array<SystemDividerId, 2>> system_dividers_;

    MStyle style_;
    ChordList chord_list_;

    bool show_invisible_ = true;
    bool show_unprintable_ = true;
    bool show_frames_ = true;
    bool show_pageborders_ = false;
    bool show_sound_flags_ = true;
    bool mark_irregular_measures_ = true;
    bool saved_capture_ = false; // True if we saved an image capture
    bool corrupted_ = false;
    bool need_update_ticks_and_time_sig_map_ = false;

    loia::Optional<loia::Box<ScoreOrder>> score_order_;
    int msc_version_ = Constants::msc_version; // version of current loading *.msc file

    bool is_open_ = false;

    loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>();

    friend struct EngravingObject;
    void add_owned_child(EngravingObject *o);
    void remove_owned_child(ObjectId id);

    DummyParentId dummy_{};
    loia::Vec<ObjectId> owned_children_;
    LayoutOptions layout_options_;

    loia::Optional<loia::Box<PaddingTables>> padding_tables_;
    double minimum_padding_unit_ = 0.0;
    loia::u32 layout_alloc_depth_ = 0;
};

struct ScopedLayoutAllocation {
    Score *score = nullptr;

    explicit ScopedLayoutAllocation(Score *sc) noexcept : score(sc) {
        if (score) score->begin_layout_allocation();
    }

    explicit ScopedLayoutAllocation(Score &sc) noexcept : score(&sc) { score->begin_layout_allocation(); }

    ~ScopedLayoutAllocation() noexcept {
        if (score) score->end_layout_allocation();
    }

    ScopedLayoutAllocation(const ScopedLayoutAllocation &) = delete;
    ScopedLayoutAllocation &operator=(const ScopedLayoutAllocation &) = delete;
};

static inline Score *to_score(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<Score *>(e);
}

static inline const Score *to_score(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<const Score *>(e);
}

template <typename T>
inline T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept {
    return score ? score->resolve(h) : nullptr;
}

template <typename T>
inline T *EngravingObject::resolve(DomHandle<T> h) const noexcept {
    return score_ ? score_->resolve(h) : nullptr;
}

inline MasterScore *EngravingObject::master_score() const { return score_->master_score(); }

inline const MStyle &EngravingObject::style() const { return score_->style(); }

inline Staff *EngravingItem::staff() const noexcept {
    if (!has_staff() || score_->no_staves()) {
        return nullptr;
    }
    return score_->staff(staff_idx());
}

struct ScoreLoad {
private:
    static int loading_;

public:
    ScoreLoad() { ++loading_; }

    ~ScoreLoad() { --loading_; }

    static bool loading() { return loading_ > 0; }
};

DECLARE_OPERATORS_FOR_FLAGS(LayoutFlags)
} // namespace mu::engraving
