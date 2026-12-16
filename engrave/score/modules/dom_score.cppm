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

#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

export module engrave.score.dom:score;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :parts;
import :page_layout;

export namespace engrave::score {
struct RhythmRowId {
    DomId score, bar;
    constexpr bool operator==(const RhythmRowId &) const noexcept = default;
};

struct RhythmRowHash {
    inline loia::u64 operator()(const RhythmRowId &row) const noexcept {
        return loia::hash_combine(loia::Hash<DomId>{}(row.score), loia::Hash<DomId>{}(row.bar));
    }
};

struct RhythmDefect {
    loia::String key;
    loia::u64 count;
};

struct RhythmBaseline {
    loia::HashMap<RhythmRowId, loia::Vec<RhythmDefect>, RhythmRowHash> nonempty;
    loia::HashMap<loia::String, loia::u64> multiplicity;
    loia::HashMap<DomId, loia::usize> ordinals;
    // Tuplet membership need not respect bar boundaries, even on input.
    loia::HashMap<RhythmRowId, loia::Vec<DomId>, RhythmRowHash> inputs;
    loia::HashMap<DomId, loia::HashSet<RhythmRowId, RhythmRowHash>> readers;
    loia::u64 document_epoch = 0;
};

enum struct EditScope : loia::u8 { PitchOnly, TrackLocal, MeasureLocal, MeterOrTime, PartTopology, FullScore };

namespace edit_effect {
inline constexpr loia::u32 rhythm = 1u << 0, anchors = 1u << 1, note_derivation = 1u << 2, signatures = 1u << 3, stretch = 1u << 4,
                           numbering = 1u << 5, ticks = 1u << 6, repeats = 1u << 7, tie_jumps = 1u << 8, midi = 1u << 9,
                           automation = 1u << 10, layout = 1u << 11, topology = 1u << 12;
inline constexpr loia::u32 timeline = signatures | stretch | numbering | ticks | repeats | tie_jumps | automation;
inline constexpr loia::u32 all = rhythm | anchors | note_derivation | timeline | midi | layout | topology;
} // namespace edit_effect

namespace layout_effect {
inline constexpr loia::u32 appearance = 1u << 0, content = 1u << 1, spacing = 1u << 2, structure = 1u << 3, timeline = 1u << 4,
                           locks = 1u << 5, mmrest = 1u << 6, sharing = 1u << 7, style = 1u << 8, font = 1u << 9, unknown = 1u << 10;
inline constexpr loia::u32 global = structure | timeline | locks | mmrest | sharing | style | font | unknown;
} // namespace layout_effect

struct LayoutVersions {
    loia::u64 structure_version = 0;
    loia::u64 timeline_version = 0;
    loia::u64 lock_version = 0;
    loia::u64 mmrest_version = 0;
    inline bool operator==(const LayoutVersions &) const noexcept = default;
};

// Bounds are source measure intervals, captured while the old owner is
// still available. Reparenting and replacement include both owners.
struct LayoutImpact {
    loia::u32 effects = 0;
    Fraction start{-1, 1};
    Fraction end{-1, 1};
    staff_idx_t first_staff = engrave::base::nidx;
    staff_idx_t last_staff = engrave::base::nidx;

    inline void include(Fraction from, Fraction to, staff_idx_t staff = engrave::base::nidx) noexcept {
        if (from < Fraction(0, 1) || to < from) {
            effects |= layout_effect::unknown;
            return;
        }
        if (start < Fraction(0, 1) || from < start) start = from;
        if (end < to) end = to;
        if (staff == engrave::base::nidx) return;
        if (first_staff == engrave::base::nidx || staff < first_staff) first_staff = staff;
        if (last_staff == engrave::base::nidx || staff > last_staff) last_staff = staff;
    }

    inline void merge(const LayoutImpact &other) noexcept {
        effects |= other.effects;
        include(other.start, other.end, other.first_staff);
        if (other.last_staff != other.first_staff) include(other.start, other.end, other.last_staff);
    }
};

struct EditImpact {
    loia::HashMap<DomId, LayoutImpact> layouts;
    AutomationImpact automation;
    EditScope scope = EditScope::PitchOnly;
    loia::u32 effects = 0;
    loia::HashSet<RhythmRowId, RhythmRowHash> rows;

    inline void merge(EditScope next, loia::u32 bits) noexcept {
        if (scope < next) scope = next;
        effects |= bits;
    }
};

// Source ticks [start, end) of whole source measures.
struct NormalizeSpan {
    Fraction start;
    Fraction end;

    bool operator==(const NormalizeSpan &) const = default;
};

// Cross-measure semantic dependencies a measure-local pass cannot repair. Any
// of them makes the next normalization a whole-score run.
using NormalizeDeps = loia::u16;

namespace normalize_dep {
inline constexpr NormalizeDeps timeline = 1u << 0;     // measure structure, tick map, numbering
inline constexpr NormalizeDeps repeats = 1u << 1;      // repeats, barlines, jumps, voltas
inline constexpr NormalizeDeps anchors = 1u << 2;      // spanners, ties, tuplets, lyrics, cross-staff
inline constexpr NormalizeDeps signatures = 1u << 3;   // time and key signatures, clefs
inline constexpr NormalizeDeps fret_boxes = 1u << 4;   // harmonies, fret diagrams, frames
inline constexpr NormalizeDeps midi_mapping = 1u << 5; // parts, staves, instruments, channels
inline constexpr NormalizeDeps general = 1u << 6;      // whole-score request or unclassified mutation
inline constexpr NormalizeDeps local = 1u << 7;        // derived note data in dirty measures
inline constexpr NormalizeDeps linked = 1u << 8;       // derived identities in a linked score
inline constexpr NormalizeDeps all = timeline | repeats | anchors | signatures | fret_boxes | midi_mapping | general | local | linked;
} // namespace normalize_dep

// Pending normalization work is captured with the hot score header.
struct NormalizeState {
    enum struct Scope : loia::u8 { CLEAN, MEASURES, FULL };
    // Position of the score in the run that has it queued.
    enum struct Pass : loia::u8 { IDLE, QUEUED, ACTIVE, DONE };

    Scope scope = Scope::FULL;
    // Sorted and disjoint; meaningful for MEASURES.
    loia::Vec<NormalizeSpan> spans;
    NormalizeDeps deps = normalize_dep::general;
    // Advanced by every recorded invalidation, including those left pending.
    loia::u64 generation = 0;
    // Writes that reach the score after its content pass started in the
    // running normalization. Linked copies written by a later score survive
    // the run as the state for the next one.
    Scope pending_scope = Scope::CLEAN;
    loia::Vec<NormalizeSpan> pending_spans;
    NormalizeDeps pending_deps = 0;
    // Mutations whose derived state was recomputed mid-batch (via derive_state)
    // still owe their repair pass at commit time (via repair_document / normalize_document).
    Scope repair_scope = Scope::CLEAN;
    loia::Vec<NormalizeSpan> repair_spans;
    NormalizeDeps repair_deps = 0;
    Pass pass = Pass::IDLE;
    loia::Vec<SpannerId> added_spanners;
    loia::HashSet<SpannerId> added_spanner_ids;
    bool running = false;
    bool includes_hidden_staves = false;
    bool rebuild_midi_mapping = false;
    // A whole-score pass met a lyric melisma: its end may lie in any later measure.
    bool melisma_lyrics = false;

    inline bool dirty() const noexcept { return scope != Scope::CLEAN; }

    inline bool repair_dirty() const noexcept { return repair_scope != Scope::CLEAN; }

    void mark_full(NormalizeDeps reason);
    void mark_span(const NormalizeSpan &span);
    void mark_pending_full(NormalizeDeps reason);
    void mark_pending_span(const NormalizeSpan &span);
    void clear_pending() noexcept;
    void merge_scope_into_repair();
    void merge_repair_into_scope();
    void clear_repair() noexcept;
};

// Counters of the normalizations of one document, for tests and benchmarks.
struct NormalizeStats {
    loia::u64 rhythm_rows = 0;
    loia::u64 baseline_rebuilds = 0;
    loia::u64 local_spanners = 0;
    loia::u64 full_runs = 0;      // runs that visited every measure of every queued score
    loia::u64 narrow_runs = 0;    // runs that visited dirty source measures only
    loia::u64 measure_visits = 0; // measures visited, summed over passes and scores
    loia::u64 scores_normalized = 0;
    loia::u64 scores_skipped = 0; // clean scores left out of a run
    loia::u64 escalations = 0;    // narrow content passes widened to the whole score
    loia::u64 carried = 0;        // scores left dirty by writes after their content pass
};

// Document-wide bookkeeping of normalization scoping; not part of the source.
struct NormalizeTracking {
    // Test-only reference mode: every invalidation dirties every source score
    // and every dirty score is normalized in full.
    bool force_full = false;
    loia::u32 running_depth = 0;
    NormalizeStats stats;
};

enum struct NormalizeMode { TRANSACTION, LOAD };

struct NormalizeOptions {
    NormalizeMode mode = NormalizeMode::TRANSACTION;
    // Semantic state is current even for staves with no display geometry.
    bool include_hidden_staves = true;
};

// Whole-score invalidation: load, restore, set_layout_all and direct setters.
void invalidate_normalization(Score &score, NormalizeDeps reason = normalize_dep::general);
// Direct setters outside a mutation session have no write record.
void invalidate_normalization_at(MasterScore &master, const EngravingItem *item = nullptr);
void record_normalize_change(EngravingObject &object, bool adding = false);
// Pure derived-state recomputation (timeline, anchor ticks, measure numbers,
// cross-measure values, accidentals, tab fretting, non-destructive repeat list,
// MIDI mapping). Never destroys or rewrites authored lyrics/melismas mid-batch.
void derive_state(MasterScore &master, NormalizeOptions options = {});
// Destructive / rewriting document repairs (signature placement, grace tracks,
// lyric melisma cleanup, fret boxes, tie-jump cleanup, glissando/bend repairs).
// Run on load and at transaction commit, not mid-batch between steps.
void repair_document(MasterScore &master, NormalizeOptions options = {});
void normalize_score(Score &score, NormalizeOptions options = {});
void normalize_document(MasterScore &master, NormalizeOptions options = {});
// Explicit command barrier; getters only read the published semantic state.
void prepare_semantic_edit(Score &score);
void normalize_measure_notes(Measure &measure, bool include_hidden_staves);
Fraction normalize_lyric_ticks(Lyrics &lyrics);
int normalize_measure_number(Measure &measure, int number);

// Returns whether the cross-measure change requires a stem refresh.
bool normalize_cross_measure(Chord &chord, bool enabled);

enum struct GuitarBendType : unsigned char;

enum struct BeatType : unsigned char;
enum struct NoteType : unsigned char;
enum struct SegmentType;
enum struct OttavaType : unsigned char;
enum struct Prefer : char;
enum struct AccidentalType : unsigned char;
enum struct SystemDividerType : unsigned char;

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
    loia::Vec<loia::u32> free;
    IssuanceFloors floors;
    const DomPoolStore *store = nullptr;

    inline DomId register_score(Score *score) {
        for (;;) {
            auto *tx = store ? store->recorder : nullptr;
            auto idx = static_cast<loia::u32>(slots.size());
            if (!free.empty()) {
                if (tx) tx->before_splice([this]() -> auto & { return free; }, free.size() - 1, 1, 0);
                idx = free.back();
                free.pop_back();
                if (tx) tx->entry(slots, idx, TxTable::SCORE_SLOT);
            } else {
                if (idx >= DomId::slot_mask) loia::panic("score slot space exhausted");
                if (tx) tx->length(slots, TxTable::SCORE_SLOTS_HEADER);
                slots.emplace_back();
            }
            auto &slot = slots[idx];
            const auto issued = floors.issue(idx, slot.generation);
            if (!issued) continue;
            slot = {score, issued};
            return DomId::make(idx + 1u, issued, ElementType::SCORE);
        }
    }

    inline void unregister_score(DomId id) noexcept {
        if (!get(id)) return;
        const auto idx = id.index();
        auto &slot = slots[idx];
        auto *tx = store ? store->recorder : nullptr;
        if (tx) tx->entry(slots, idx, TxTable::SCORE_SLOT);
        slot.score = nullptr;
        if (floors.lane(idx) < DomId::max_generation) {
            if (tx) tx->before_splice([this]() -> auto & { return free; }, free.size(), 0, 1);
            free.push_back(idx);
        }
    }

    inline Score *get(DomId id) noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return nullptr;
        const Slot &slot = slots[idx];
        return slot.score && slot.generation == id.generation() ? slot.score : nullptr;
    }

    inline const Score *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return nullptr;
        const Slot &slot = slots[idx];
        return slot.score && slot.generation == id.generation() ? slot.score : nullptr;
    }
};

// Borrowed for traversals that do not change the excerpt list.
struct ScoreListView {
    Score *root;
    loia::Span<Excerpt *const> excerpts;

    struct Iterator {
        Score *current;
        loia::Span<Excerpt *const> excerpts;
        loia::usize next = 0;

        inline Score *operator*() const noexcept { return current; }

        inline Iterator &operator++() noexcept {
            current = nullptr;
            while (!current && next < excerpts.size()) current = excerpts[next++]->excerpt_score();
            return *this;
        }

        inline bool operator!=(decltype(nullptr)) const noexcept { return current != nullptr; }
    };

    inline Iterator begin() const noexcept { return {root, excerpts}; }

    inline auto end() const noexcept { return nullptr; }
};

struct Score : EngravingObject {
private:
    // Declared first so score_slots_, dom_pool_, and link_pool_ outlive all DOM children and layout teardown.
    bool master_tearing_down_ = false;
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
    inline const EngravingServices &services() const { return services_; }

    inline EngravingConfiguration *configuration() const { return services_.configuration; }

    inline EngravingFontsProvider *engraving_fonts() const { return services_.engraving_fonts; }

    inline rendering::score::ScoreRenderer *renderer() const { return services_.renderer; }

    explicit Score(MasterScore *, bool force_part_style = true);
    Score(MasterScore *, const MStyle &);
    Score(const Score &) = delete;
    Score &operator=(const Score &) = delete;
    ~Score();

    inline bool is_master() const { return is_master_; }

    bool read_only() const;

    static void on_element_destruction(EngravingItem *se);
    // Whether the score has not started destructing: code that reaches a score
    // through a pointer it does not own checks this before touching it.
    static bool is_alive(const Score *score);

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
    void scan_source_items(loia::FnRef<void(EngravingItem *)> func);

    bool source_anchors_only() const { return normalize_state.running || LayoutReadBarrier::active(); }

    inline DummyParent *dummy() { return resolve(dummy_); }

    inline const DummyParent *dummy() const { return resolve(dummy_); }

    inline DomHandleRange<EngravingObject> owned_children() noexcept {
        return DomHandleRange<EngravingObject>(this, owned_children_.as_span());
    }

    inline DomHandleRange<const EngravingObject> owned_children() const noexcept {
        return DomHandleRange<const EngravingObject>(this, owned_children_.as_span());
    }

    inline const loia::Vec<ObjectId> &owned_child_ids() const noexcept { return owned_children_; }

    inline bool no_staves() const { return staves_.empty(); }

    void insert_part(Part *, loia::usize target_part_idx);
    void append_part(Part *);
    void remove_part(Part *);
    void insert_staff(Staff *, staff_idx_t);
    void append_staff(Staff *);
    void cmd_remove_staff(staff_idx_t staff_idx);
    void remove_staff(Staff *);
    void add_measure(MeasureBase *, MeasureBase *);

    inline Excerpt *excerpt() { return excerpt_; }

    inline const Excerpt *excerpt() const { return excerpt_; }

    void capture_header();
    void capture_hot_header();

    inline void set_excerpt(Excerpt *e) {
        capture_header();
        excerpt_ = e;
    }

    void cmd_remove_part(Part *);

    void remove_chord_rest(ChordRest *cr, bool clear_segment);

    inline DomHandleRange<Staff> staves() noexcept { return DomHandleRange<Staff>(this, staves_.as_span()); }

    inline DomHandleRange<const Staff> staves() const noexcept { return DomHandleRange<const Staff>(this, staves_.as_span()); }

    inline const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    inline loia::usize nstaves() const { return staves_.size(); }

    loia::usize visible_staves_count() const;
    bool all_staves_invisible() const;

    inline loia::usize ntracks() const { return staves_.size() * ::engrave::score::voices; }

    staff_idx_t staff_idx(const Staff *) const;
    staff_idx_t staff_idx(const Part *) const;

    inline Staff *staff(loia::usize n) { return (n < staves_.size()) ? resolve(staves_[n]) : nullptr; }

    inline const Staff *staff(loia::usize n) const { return (n < staves_.size()) ? resolve(staves_[n]) : nullptr; }

    Staff *staff_by_id(const engrave::base::ID &staff_id);
    const Staff *staff_by_id(const engrave::base::ID &staff_id) const;
    Part *part_by_id(const engrave::base::ID &part_id);
    const Part *part_by_id(const engrave::base::ID &part_id) const;

    void clear_system_object_staves();
    void add_system_object_staff(Staff *staff, loia::usize position = engrave::base::nidx);
    void remove_system_object_staff(Staff *staff);

    loia::Vec<Staff *> system_object_staves();
    loia::Vec<const Staff *> system_object_staves() const;

    inline const loia::Vec<StaffId> &system_object_staff_ids() const noexcept { return system_object_staves_; }

    loia::Vec<Staff *> system_object_staves_with_top_staff();

    void add_element_linked(EngravingItem *element, bool add_to_linked_staves = true, EngravingItem *element_to_relink = nullptr);
    void add_cr(ChordRest *element, Measure *, const Fraction &tick);
    void remove_element_linked(EngravingItem *element, bool remove_linked = true);
    void change_spanner_elements(Spanner *spanner, EngravingItem *start_element, EngravingItem *end_element);
    void change_element(EngravingItem *old_element, EngravingItem *new_element);
    void change_chord_rest_len(ChordRest *cr, const TDuration &);
    void remove_part_tracked(Part *part, loia::usize part_idx = engrave::base::nidx);
    void insert_part_tracked(Part *part, loia::usize target_part_index);
    void remove_staff_tracked(Staff *staff);
    void insert_staff_tracked(Staff *staff, staff_idx_t idx, bool create_rests = true);

    MutationSession *mutation_session();
    void remove_measures(Measure *, Measure *, bool preserve_ties = false, bool move_staff_type_changes = true);
    void change_measure_repeat_count(Measure *m, int count, staff_idx_t staff_idx);
    void insert_time_linked(const Fraction &tick, const Fraction &len);
    void change_style_val(Sid idx, const PropertyValue &v);

    void change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t input_staff, bool change_links_parents = true);

    void update_play_count_text(Measure *m);
    engrave::Result<void> change_bar_line_type(BarLine *bl, BarLineType bar_type, bool all_staves, bool replace = false);

    void update_instrument_change_transpositions(KeySigEvent &key, Staff *staff, const Fraction &tick);

    GuitarBend *add_guitar_bend(GuitarBendType type, Note *note, Note *end_note = nullptr);

    void change_c_rlen(ChordRest *cr, const Fraction &, bool fill_with_rest = true);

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

    engrave::Result<void> delete_item(EngravingItem *);
    void delete_measures(MeasureBase *first_measure, MeasureBase *last_measure, bool preserve_ties = false);
    void restore_initial_key_sig_and_time_sig();
    void reconnect_slurs(MeasureBase *mb_start, MeasureBase *mb_last);

    void set_update_all();
    void set_layout_all(staff_idx_t staff = engrave::base::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);
    CmdState &cmd_state();
    const CmdState &cmd_state() const;
    void add_layout_flags(LayoutFlags);
    void set_instruments_changed(bool);

    inline DomHandleRange<Part> parts() noexcept { return DomHandleRange<Part>(this, parts_.as_span()); }

    inline DomHandleRange<const Part> parts() const noexcept { return DomHandleRange<const Part>(this, parts_.as_span()); }

    inline const loia::Vec<PartId> &part_ids() const noexcept { return parts_; }

    loia::usize visible_part_count() const;
    loia::Vec<Part *> visible_parts();
    loia::Vec<const Part *> visible_parts() const;
    loia::Vec<SharedPart *> shared_parts();
    loia::Vec<const SharedPart *> shared_parts() const;
    bool has_shared_parts() const;

    using StaffAccepted = loia::Optional<loia::FnRef<bool(const Staff &)>>;
    loia::FlatSet<staff_idx_t> staff_idx_set_from_range(const track_idx_t track_from, const track_idx_t track_to,
                                                        StaffAccepted staff_accepted = loia::nullopt) const;

    void append_part(const InstrumentTemplate *);
    void sort_system_objects(loia::Vec<staff_idx_t> &dst);
    void sort_staves(loia::Vec<staff_idx_t> &dst);

    Measure *tick2measure(const Fraction &tick);
    const Measure *tick2measure(const Fraction &tick) const;
    Measure *tick2measure_mm(const Fraction &tick);
    const Measure *tick2measure_mm(const Fraction &tick) const;
    MeasureBase *tick2measure_base(const Fraction &tick);
    const MeasureBase *tick2measure_base(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first, SegmentType st, bool use_m_mrest = false);
    const Segment *tick2segment(const Fraction &tick, bool first, SegmentType st, bool use_m_mrest = false) const;

    Segment *find_rendered_segment(const Fraction &tick, bool first, SegmentType type, bool use_mmrest = false);
    const Segment *find_rendered_segment(const Fraction &tick, bool first, SegmentType type, bool use_mmrest = false) const;

    Segment *find_rendered_right_segment(const Fraction &tick, bool use_mmrest = false, SegmentType type = SegmentType::CHORD_REST);
    const Segment *find_rendered_right_segment(const Fraction &tick, bool use_mmrest = false,
                                               SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2segment(const Fraction &tick);
    const Segment *tick2segment(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first);
    const Segment *tick2segment(const Fraction &tick, bool first) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first, SegmentType st);
    const Segment *tick2segment_mm(const Fraction &tick, bool first, SegmentType st) const;
    Segment *tick2segment_mm(const Fraction &tick);
    const Segment *tick2segment_mm(const Fraction &tick) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first);
    const Segment *tick2segment_mm(const Fraction &tick, bool first) const;
    Segment *tick2left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST);
    const Segment *tick2left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    Segment *find_rendered_left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType type = SegmentType::CHORD_REST);
    const Segment *find_rendered_left_segment(const Fraction &tick, bool use_m_mrest = false,
                                              SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2right_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST);
    const Segment *tick2right_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    inline Segment *tick2left_segment_mm(const Fraction &tick) { return tick2left_segment(tick, /* useMMRest */ true); }

    inline const Segment *tick2left_segment_mm(const Fraction &tick) const { return tick2left_segment(tick, /* useMMRest */ true); }

    void update_ticks_and_time_sig_map(bool sync_mm_rests = true);

    inline void update_ticks_and_time_sig_map_later() {
        capture_hot_header();
        need_update_ticks_and_time_sig_map_ = true;
    }

    inline bool need_update_ticks_and_time_sig_map() const { return need_update_ticks_and_time_sig_map_; }

    MeasureBase *get_next_prev_section_break(MeasureBase *, bool);
    const MeasureBase *get_next_prev_section_break(const MeasureBase *, bool) const;
    EngravingItem *get_score_element_of_measure_base(MeasureBase *);
    const EngravingItem *get_score_element_of_measure_base(const MeasureBase *) const;

    inline int file_division(int t) const {
        return static_cast<int>((static_cast<loia::i64>(t) * Constants::division + file_division_ / 2) / file_division_);
    }

    inline void set_file_division(int t) {
        capture_header();
        file_division_ = t;
    }

    bool dirty() const;

    bool is_open() const;
    void set_is_open(bool open);

    // Mutable access may change the list, so it retires the current revision.
    inline ChordList *chord_list() {
        if (auto *tx = dom_pool_->recorder) {
            tx->field(chord_list_, TxTable::STYLE);
            tx->field(chord_list_revision_, TxTable::STYLE);
        }
        chord_list_revision_ = next_content_revision();
        return &chord_list_;
    }

    inline const ChordList *chord_list() const { return &chord_list_; }

    inline loia::u64 chord_list_revision() const noexcept { return chord_list_revision_; }

    void check_chord_list();

    inline MStyle &mut_style() {
        if (dom_pool_ && dom_pool_->recorder) capture_header();
        return style_;
    }

    inline const MStyle &style() const { return style_; }

    inline PageSizeGetAccessor page_size() const { return PageSizeGetAccessor(style_); }

    inline PageSizeSetAccessor page_size() { return PageSizeSetAccessor(mut_style()); }

    void reset_style_value(Sid style_to_reset);

    void set_style(const MStyle &s, const bool overlap = false);

    // These position are in ticks and not uticks
    inline Fraction loop_in_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_IN); }

    inline Fraction loop_out_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_OUT); }

    inline void set_loop_in_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_IN, tick); }

    inline void set_loop_out_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_OUT, tick); }

    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void spatium_changed(double old_value, double new_value);
    void style_changed_impl();

    BeatType tick2beat_type(const Fraction &tick) const;

    inline int msc_version() const { return msc_version_; }

    inline void set_msc_version(int v) {
        capture_header();
        msc_version_ = v;
    }

    void add_lyrics(const Fraction &tick, staff_idx_t staff_idx, const loia::String &);

    void update_swing();

    void update_capo(bool ignore_notation_update = false);
    void update_channel();

    void cmd_concert_pitch_changed(bool);

    TimeSigMap *sigmap();
    const TimeSigMap *sigmap() const;

    BeatsPerSecond tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo_at_utick(int utick) const;

    Text *get_text(TextStyleType subtype);
    const Text *get_text(TextStyleType subtype) const;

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

    inline loia::usize npages() const { return pages().size(); }

    inline page_idx_t page_idx(const Page *page) const { return engrave::base::index_of(pages(), page); }

    const loia::Vec<Page *> &pages() const;

    loia::Vec<Page *> &pages();

    const loia::Vec<System *> &systems() const;

    loia::Vec<System *> &systems();

    inline MeasureBaseList *measures() { return &measures_; }

    inline const MeasureBaseList *measures() const { return &measures_; }

    inline auto measures_view(this auto &self) noexcept { return self.measures_.measures_view(); }

    inline auto measure_bases_view(this auto &self) noexcept { return self.measures_.measure_bases_view(); }

    bool check_has_measures() const;

    inline MeasureBase *first() noexcept { return measures_.first(); }

    inline const MeasureBase *first() const noexcept { return measures_.first(); }

    inline MeasureBase *last() noexcept { return measures_.last(); }

    inline const MeasureBase *last() const noexcept { return measures_.last(); }

    Measure *first_measure();
    const Measure *first_measure() const;
    Measure *first_measure_mm();
    const Measure *first_measure_mm() const;
    Measure *last_measure();
    const Measure *last_measure() const;
    Measure *last_measure_mm();
    const Measure *last_measure_mm() const;
    MeasureBase *measure(int idx);
    const MeasureBase *measure(int idx) const;
    Measure *cr_measure(int idx);
    const Measure *cr_measure(int idx) const;

    Fraction end_tick() const;

    Segment *first_segment(SegmentType s);
    const Segment *first_segment(SegmentType s) const;
    Segment *last_segment();
    const Segment *last_segment() const;

    void connect_ties(bool silent = false);
    void remove_stale_tie_jump_points(bool undo = true);

    inline int file_division() const { return file_division_; } ///< division of current loading *.msc file

    void expand_voice(Segment *s, track_idx_t track);

    void cmd_create_tuplet(ChordRest *, Tuplet *);

    bool auto_layout_enabled() const;

    // Geometry consumers use this map after ensure_layout(); semantic readers
    // always keep the original source item. Copies are owned by display measures.
    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    EngravingItem *layout_copy(const EngravingItem &source);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);

    bool is_layout_locked() const noexcept;

    inline rendering::score::LayoutDataStore *layout_data_store() { return layout_data_store_; }

    inline const rendering::score::LayoutDataStore *layout_data_store() const { return layout_data_store_; }

    void bind_layout_data_store(rendering::score::LayoutDataStore *store);

    inline bool is_tearing_down() const noexcept { return master_tearing_down_; }

    inline void mark_tearing_down() noexcept { master_tearing_down_ = true; }

    inline DomPoolStore *dom_pool() noexcept { return dom_pool_; }

    inline const DomPoolStore *dom_pool() const noexcept { return dom_pool_; }

    inline DomPoolStore *layout_dom_pool() noexcept { return layout_dom_pool_; }

    inline const DomPoolStore *layout_dom_pool() const noexcept { return layout_dom_pool_; }

    Score *resolve_score_slot(DomId id) noexcept;
    const Score *resolve_score_slot(DomId id) const noexcept;

    template <typename T>
    T *resolve(DomHandle<T> h) noexcept {
        return resolve_dom_handle(this, h);
    }

    template <typename T>
    const T *resolve(DomHandle<T> h) const noexcept {
        return resolve_dom_handle(this, h);
    }

    inline EngravingObject *resolve_object(DomId id) noexcept {
        if (id.is_null()) [[unlikely]] {
            return nullptr;
        }
        return resolve_dom_object(this, id);
    }

    inline const EngravingObject *resolve_object(DomId id) const noexcept {
        if (id.is_null()) [[unlikely]] {
            return nullptr;
        }
        return resolve_dom_object(this, id);
    }

    inline LinkGroupPool *link_pool() noexcept { return link_pool_; }

    inline const LinkGroupPool *link_pool() const noexcept { return link_pool_; }

    NormalizeState normalize_state;
    LayoutVersions layout_versions;
    loia::u64 measure_membership_version = 0;
    void record_layout_effect(loia::u32 effects);
    void record_measure_membership();
    // Installed on the master by Document; excerpts resolve through their master.
    loia::Optional<loia::Box<LayoutBoundaries>> layout_boundaries;
    void invalidate_layout(const Fraction &start, const Fraction &end);
    void invalidate_layouts(const Fraction &start, const Fraction &end);
    void ensure_layout() const;
    void do_layout();
    void do_layout_range(const Fraction &st, const Fraction &et);

    inline SynthesizerState &synthesizer_state() {
        capture_header();
        return synthesizer_state_;
    }

    inline MasterScore *master_score() { return master_score_; }

    inline const MasterScore *master_score() const { return master_score_; }

    inline void set_master_score(MasterScore *s) { master_score_ = s; }

    inline const loia::BTreeMap<loia::String, loia::String> &meta_tags() const { return *meta_tags_; }

    inline loia::BTreeMap<loia::String, loia::String> &meta_tags() {
        capture_header();
        if (meta_tags_.use_count() > 1) {
            meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(*meta_tags_);
        }
        return *meta_tags_;
    }

    inline void set_meta_tags(const loia::BTreeMap<loia::String, loia::String> &t) {
        capture_header();
        meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(t);
        notify_meta_tags_changed();
    }

    inline loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags_arc() const noexcept { return meta_tags_; }

    inline void restore_meta_tags_arc(loia::Arc<loia::BTreeMap<loia::String, loia::String>> arc) noexcept { meta_tags_ = loia::move(arc); }

    void notify_meta_tags_changed();
    loia::String meta_tag(const loia::String &tag) const;
    void set_meta_tag(const loia::String &tag, const loia::String &val);

    inline int page_number_offset() const { return page_number_offset_; }

    inline void set_page_number_offset(int v) {
        capture_header();
        page_number_offset_ = v;
    }

    inline const loia::String &mscore_version() const { return mscore_version_; }

    inline int mscore_revision() const { return mscore_revision_; }

    inline void set_mscore_version(const loia::String &val) {
        capture_header();
        mscore_version_ = val;
    }

    inline void set_mscore_revision(int val) {
        capture_header();
        mscore_revision_ = val;
    }

    //! NOTE Layout
    inline const LayoutOptions &layout_options() const { return layout_options_; }

    inline void set_layout_mode(LayoutMode lm) {
        if (layout_options_.mode == lm) return;
        capture_header();
        layout_options_.mode = lm;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    inline void set_show_v_box(bool v) {
        if (layout_options_.is_show_v_box == v) return;
        capture_header();
        layout_options_.is_show_v_box = v;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    inline double note_head_width() const { return layout_data_store_ ? layout_data_store_->layout_state.note_head_width : 0.0; }

    inline void set_note_head_width(double n) {
        capture_hot_header();
        layout_data_store_->layout_state.note_head_width = n;
    }

    // temporary methods
    inline bool is_layout_mode(LayoutMode lm) const { return layout_options_.is_mode(lm); }

    inline LayoutMode layout_mode() const { return layout_options_.mode; }

    inline bool line_mode() const { return layout_options_.is_mode(LayoutMode::LINE); }

    inline bool linear_mode() const { return false; }

    // ----

    struct InsertMeasureOptions {
        inline InsertMeasureOptions() {}

        bool create_measure_rests = false;
        bool move_signatures_clef = true;
        bool clone_box_to_all_parts = true;
        bool move_staff_type_changes = true;
        bool ignore_bar_lines = false;
    };

    engrave::Result<MeasureBase *> insert_measure(ElementType type, MeasureBase *before_measure = nullptr,
                                                  const InsertMeasureOptions &options = InsertMeasureOptions());
    engrave::Result<MeasureBase *> insert_box(ElementType type, MeasureBase *before_measure = nullptr,
                                              const InsertMeasureOptions &options = InsertMeasureOptions());
    engrave::Result<MeasureBase *> insert_box(MeasureBase *box, MeasureBase *before_measure = nullptr,
                                              const InsertMeasureOptions &options = InsertMeasureOptions());

    ScoreListView score_list_view();
    loia::Vec<Score *> score_list();
    loia::Vec<const Score *> score_list() const;

    void append_measures(int num_measures);

    inline SpannerMap::MapView spanner() noexcept { return spanner_.map(); }

    inline SpannerMap::ConstMapView spanner() const noexcept { return spanner_.map(); }

    inline SpannerMap &spanner_map() { return spanner_; }

    inline const SpannerMap &spanner_map() const { return spanner_; }

    loia::Vec<Spanner *> spanner_list(); // Return all spanners as a vector for Plugin API
    loia::Vec<const Spanner *> spanner_list() const;
    bool is_spanner_start_end(const Fraction &tick, track_idx_t track) const;
    void remove_spanner(Spanner *);
    void add_spanner(Spanner *, bool compute_start_end = true);
    void check_spanner(const Fraction &start_tick, const Fraction &last_tick, bool remove_orphans = true);

    loia::Vec<Spanner *> unmanaged_spanners();
    loia::Vec<const Spanner *> unmanaged_spanners() const;

    inline const loia::Vec<SpannerId> &unmanaged_spanner_ids() const noexcept { return unmanaged_spanner_; }

    void add_unmanaged_spanner(Spanner *);
    void remove_unmanaged_spanner(Spanner *);

    ChordRest *find_cr(Fraction tick, track_idx_t track);
    const ChordRest *find_cr(Fraction tick, track_idx_t track) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx);
    const ChordRest *find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, voice_idx_t voice);
    const ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx,
                                                                           voice_idx_t voice) const;
    ChordRest *find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx);
    const ChordRest *find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx) const;
    void insert_time(const Fraction &tick_pos, const Fraction &tick_len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    inline EngravingFont *engraving_font() const {
        return layout_data_store_ && layout_data_store_->layout_state.font ? layout_data_store_->layout_state.font : engraving_font_;
    }

    inline void set_engraving_font(EngravingFont *f) {
        capture_header();
        engraving_font_ = f;
        if (layout_data_store_) {
            capture_hot_header();
            layout_data_store_->layout_state.font = nullptr;
        }
    }

    loia::Vec<staff_idx_t> unique_staves() const;

    loia::usize nmeasures() const;

    bool has_harmonies() const;
    int harmony_count() const;

    bool has_lyrics() const;
    int lyric_count() const;
    loia::Vec<Lyrics *> lyrics();
    loia::Vec<const Lyrics *> lyrics() const;
    loia::String extract_lyrics() const;

    int keysig() const;
    int duration() const;
    int duration_without_repeats() const;

    EngravingResult<void> sanity_check_local();

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    /// For MasterScores: returns the filename without extension
    /// For Scores: returns the excerpt name
    loia::String name() const;

    void update_padding_tables();

    const PaddingTables &padding_tables() const;

    bool is_layout_allocation_active() const noexcept;

    inline const RangeLocks *system_locks() const { return &system_locks_; }

    void add_system_lock(const RangeLock &lock);
    void remove_system_lock(const RangeLock &lock);

    inline void clear_system_locks() { system_locks_.clear(); }

    inline const RangeLocks *page_locks() const { return &page_locks_; }

    void add_page_lock(const RangeLock &lock);
    void remove_page_lock(const RangeLock &lock);

    void rebuild_fret_box();

    inline const auto &system_dividers() const { return system_dividers_; }

    SystemDivider *system_divider(loia::usize system_idx, SystemDividerType type);
    const SystemDivider *system_divider(loia::usize system_idx, SystemDividerType type) const;
    void add_system_divider(loia::usize system_idx, OwnedPtr<SystemDivider> divider);

    AutomationDataConstPtr automation_data() const;

    friend struct Chord;

    BracketType bracket_type(staff_idx_t staff_idx, loia::usize idx) const;
    loia::usize bracket_span(staff_idx_t staff_idx, loia::usize idx) const;
    DomHandleRange<BracketItem> brackets(staff_idx_t staff_idx);
    DomHandleRange<const BracketItem> brackets(staff_idx_t staff_idx) const;
    loia::Vec<BracketItemId> &mut_bracket_ids(staff_idx_t staff_idx);
    loia::usize bracket_levels(staff_idx_t staff_idx) const;

protected:
    void on_time_inserted(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    friend struct MasterScore;
    explicit Score(const EngravingServices &services, bool is_master = false, MasterScore *master = nullptr);

    int file_division_ = 0; // division of current loading *.msc file
    SynthesizerState synthesizer_state_;

private:

    friend struct StringData;
    bool fretting_ = false;

    friend struct TxAccess;
    friend struct rw::Reader;
    friend struct write::Writer;

    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                     voice_idx_t voice);
    const ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                           voice_idx_t voice) const;

    void check_score();

    loia::Vec<Fraction> split_gap_to_measure_boundaries(ChordRest *, Fraction);

    void rebuild_time_sig_map(Measure *m);

    void remove_stale_tie_jump_point(Tie *tie, bool undo = true);
    void reset_partial_slur(Slur *slur, bool undo);

    engrave::base::ID new_staff_id() const;
    engrave::base::ID new_part_id() const;

    void assign_id_if_need(Staff &staff) const;
    void assign_id_if_need(Part &part) const;

    void update_staves_number_for_systems();

    FBox *find_fret_box();
    const FBox *find_fret_box() const;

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
    loia::u64 chord_list_revision_ = next_content_revision();

    bool show_invisible_ = true;
    bool show_unprintable_ = true;
    bool show_frames_ = true;
    bool show_pageborders_ = false;
    bool show_sound_flags_ = true;
    bool mark_irregular_measures_ = true;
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
};

struct ScopedLayoutAllocation {
    using Store = rendering::score::LayoutDataStore;
    explicit ScopedLayoutAllocation(const Score *score) noexcept;
    explicit ScopedLayoutAllocation(Score *score) noexcept;

    inline explicit ScopedLayoutAllocation(const Score &score) noexcept : ScopedLayoutAllocation(&score) {}

    inline explicit ScopedLayoutAllocation(Score &score) noexcept : ScopedLayoutAllocation(&score) {}

    explicit ScopedLayoutAllocation(Store &store) noexcept;
    ~ScopedLayoutAllocation() noexcept;

private:
    const Store *previous_;
    Store *previous_mut_;
    ScopedLayoutAllocation(const ScopedLayoutAllocation &) = delete;
    ScopedLayoutAllocation &operator=(const ScopedLayoutAllocation &) = delete;
};

inline Score *to_score(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<Score *>(e);
}

inline const Score *to_score(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<const Score *>(e);
}

DECLARE_OPERATORS_FOR_FLAGS(LayoutFlags)
} // namespace engrave::score

export namespace engrave::score {
struct Revisions;

struct MidiMapping {
    Part *part() noexcept;

    const Part *part() const noexcept;

    inline PartId part_id() const noexcept { return part_; }

    inline const auto &bound() const noexcept { return bound_; }

    InstrChannel *bound_channel() noexcept;
    const InstrChannel *bound_channel() const noexcept;

    inline InstrChannel *articulation() { return articulation_ ? articulation_->get() : nullptr; }

    inline const InstrChannel *articulation() const { return articulation_ ? articulation_->get() : nullptr; }

    inline signed char port() const { return port_; }

    inline signed char channel() const { return channel_; }

private:

    MidiMapping() = default; // should be created only within MasterScore
    friend struct TxAccess;
    friend struct MasterScore;

    MasterScore *master_score_ = nullptr;
    PartId part_{};
    loia::Optional<loia::Box<InstrChannel>> articulation_;
    signed char port_ = 0;
    signed char channel_ = 0;
    loia::Optional<ChannelRef> bound_;
    loia::u64 binding_id_ = 0;
};

static_assert(sizeof(Score) < 2000 && sizeof(MStyle) <= 24);

struct MasterScore : Score {

public:

    explicit MasterScore(const EngravingServices &services);
    MasterScore(const EngravingServices &services, const MStyle &);
    ~MasterScore();

    loia::Box<Score> create_score();
    loia::Box<Score> create_score(const MStyle &s);

    inline bool is_corrupted_upon_loading() const noexcept { return corrupted_upon_loading_; }

    void finish_load();

    inline EIDRegister *eid_register() { return &eid_register_; }

    inline const EIDRegister *eid_register() const { return &eid_register_; }

    inline loia::u64 document_id() const noexcept { return eid_register_.document_id(); }

    inline void set_read_only(bool ro) { read_only_ = ro; }

#ifndef NDEBUG
    loia::Vec<loia::u64> transaction_state_for_test();
#endif
    void begin_transaction();
    void finish_transaction(bool commit) noexcept;
    void before_midi_write();

    inline MutationSession *mutation_session() { return mutation_session_ ? mutation_session_->get() : nullptr; }

    inline const MutationSession *mutation_session() const { return mutation_session_ ? mutation_session_->get() : nullptr; }

    inline loia::u64 source_revision() const { return source_revision_; }

    inline loia::u64 projection_epoch() const noexcept { return projection_epoch_; }

    inline loia::u64 saved_revision() const { return saved_revision_; }

    inline void mark_saved() { saved_revision_ = source_revision_; }

    inline void advance_source_revision() noexcept {
        ++source_revision_;
        ++projection_epoch_;
    }

    inline void restore_source_revisions(loia::u64 current, loia::u64 saved) noexcept {
        ++document_epoch;
        source_revision_ = current;
        saved_revision_ = saved;
        ++projection_epoch_;
    }

    void set_automation_data(AutomationDataPtr data);
    // Source setup outside an edit batch; the host exposes no point-edit operation.
    void apply_automation_points(const AutomationCurveKey &key, AutomationPointEdits &edits);

    /// Always call this before calling `repeatList()`
    /// No need to set it back after use, because everyone always calls it before using `repeatList()`
    void set_expand_repeats(bool expand_repeats);

    inline bool expand_repeats() const { return expand_repeats_; }

    void update_repeat_list_tempo();
    // Rebuild both lists before optionally recording stale tie-jump repairs.
    void update_repeat_list(bool update_ties = true);

    const RepeatList &repeat_list() const;
    const RepeatList &repeat_list(bool expand_repeats) const;

    void invalidate_repeat_list();
    // Something invalidated a list since its last update().
    bool repeat_list_stale() const;

    inline bool repeat_ties_pending() const noexcept { return repeat_ties_dirty_; }

    const TempoTimeline &tempo_timeline() const;
    const TempoTimeline &tempo_timeline(bool expand_repeats) const;
    bool set_tempo_multiplier(BeatsPerSecond val);
    void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);
    RuntimeTempoState runtime_tempo_state() const;
    const TempoTimeline *tempo_timeline_override() const;
    void restore_runtime_tempo_state(RuntimeTempoState state);

    inline const loia::Vec<Excerpt *> &excerpts() const { return excerpts_; }

    NormalizeTracking normalize_tracking;
    RhythmBaseline rhythm_baseline;
    loia::u64 document_epoch = 1;

    void set_layout_all(staff_idx_t staff = engrave::base::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);

    inline void set_excerpts_changed(bool val) { cmd_state_.excerpts_changed = val; }

    inline bool excerpts_changed() const { return cmd_state_.excerpts_changed; }

    inline bool instruments_changed() const { return cmd_state_.instruments_changed; }

    inline loia::Vec<MidiMapping> &midi_mapping() { return midi_mapping_; }

    inline const loia::Vec<MidiMapping> &midi_mapping() const { return midi_mapping_; }

    inline const MidiMapping *midi_mapping(int channel) const { return &midi_mapping_[channel]; }

    inline MidiMapping *midi_mapping(int channel) { return &midi_mapping_[channel]; }

    void add_midi_mapping(ChannelRef ref, Part *part, int midi_port, int midi_channel);
    void update_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel);

    inline int midi_port(int idx) const { return midi_mapping_[idx].port(); }

    inline int midi_channel(int idx) const { return midi_mapping_[idx].channel(); }

    void rebuild_midi_mapping();
    void check_midi_mapping();

    inline bool export_midi_mapping() const { return !is_simple_midi_mapping_; }

    int get_next_free_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, int p = -1,
                                   int ch = -1);
    int get_next_free_drum_midi_mapping(loia::HashSet<int> &occupied_midi_channels);

    using Score::loop_boundary_tick;
    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void add_excerpt(loia::Box<Excerpt>, loia::usize index = engrave::base::nidx);
    loia::Box<Excerpt> remove_excerpt(Excerpt *);

    void init_and_add_excerpt(loia::Box<Excerpt>);
    void init_excerpt(Excerpt *);

    void init_automation(); // TODO: Placeholder?

    void set_playback_score(Score *);

    inline Score *playback_score() { return playback_score_; }

    inline const Score *playback_score() const { return playback_score_; }

    inline InstrChannel *playback_channel(const InstrChannel *c) { return midi_mapping_[c->channel()].articulation(); }

    inline const InstrChannel *playback_channel(const InstrChannel *c) const { return midi_mapping_[c->channel()].articulation(); }

    engrave::Result<MeasureBase *> insert_measure(MeasureBase *before_measure = nullptr,
                                                  const InsertMeasureOptions &options = InsertMeasureOptions());

    const loia::String &file_path() const;
    void set_file_path(loia::StrView path);

    EngravingResult<void> sanity_check();

private:

    void update_automation(const ScoreChanges &changes);

    AutomationDataConstPtr automation_data_master() const;
    void add_layout_flags_master(LayoutFlags val);
    loia::String name_master() const;
    void on_time_inserted_master(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    void before_midi_remap();
    void append_midi_mapping(ChannelRef ref, Part *part, int midi_port, int midi_channel);
    void reorder_midi_mapping();
    void rebuild_excerpts_midi_mapping();
    void remove_deleted_midi_mapping();

    void update_midi_mapping();
    void do_update_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, Part *part,
                                ChannelRef ref, bool use_drumset);

    friend struct TxAccess;
    friend struct Score;
    friend struct MutationSession;

    void init_parts(Excerpt *);

    EIDRegister eid_register_;
    loia::Optional<loia::Box<MutationSession>> mutation_session_;
    loia::u64 source_revision_ = 0;
    loia::u64 projection_epoch_ = 0;
    loia::u64 saved_revision_ = 0;
    loia::Box<TimeSigMap> sigmap_;
    loia::Box<RepeatList> expanded_repeat_list_;
    loia::Box<RepeatList> non_expanded_repeat_list_;
    bool repeat_ties_dirty_ = false;
    loia::Box<ScoreAutomationController> automation_controller_;
    bool expand_repeats_ = true;

    // Owns released Box<Excerpt> pointers in score order for score_list() and rollback identity.
    loia::Vec<Excerpt *> excerpts_;

    struct Binding {
        loia::u64 id;
        loia::Box<PartChannelSettingsLink> link;
    };

    // The reverse index owns the live listeners. Neither moves of the mapping
    // vector nor journal copies can transfer a subscription by accident.
    loia::FlatMap<ChannelRef, loia::Vec<Binding>> channel_bindings_;
    loia::Vec<loia::Pair<ChannelRef, loia::u64>> playback_settings_links_;
    loia::FlatMap<loia::u64, loia::usize> mapping_positions_;
    friend struct Instrument;
    void suspend_channel(ChannelRef ref, InstrChannel *next);
    void resume_channel(ChannelRef ref, InstrChannel *next);
    loia::u64 bind_channel(ChannelRef ref, InstrChannel *main, bool excerpt, loia::u64 id = 0);
    void unbind_channel(ChannelRef ref, loia::u64 id);
    Score *playback_score_ = nullptr;

    bool read_only_ = false;

    CmdState cmd_state_; // modified during cmd processing

    loia::Array<Fraction, 2> loop_boundaries_; ///< 0 - LoopIn, 1 - LoopOut

    loia::Vec<MidiMapping> midi_mapping_;
    bool is_simple_midi_mapping_ = false; // midi mapping is simple if all ports and channels
    // don't decrease and don't have gaps

    loia::String file_path_;
    bool corrupted_upon_loading_ = false;
};
} // namespace engrave::score

namespace engrave::score::detail {
// Internal normalization phase entry points shared across normalize.cpp,
// derive.cpp, and repair.cpp (module-private to engrave.score.dom).
void prepare_timeline(Score &score);
void derive_measure_anchors(Score &score, Measure *measure, const NormalizeOptions &options);
void derive_spanner_anchor(Spanner &spanner);
void derive_anchors(Score &score, bool include_hidden_staves);
void derive_measure_content(Score &score, Measure *measure, const NormalizeOptions &options);

void repair_measure_anchors(Score &score, Measure *measure, const NormalizeOptions &options);
void repair_fret_boxes(Score &score, NormalizeStats &stats);
bool repair_measure_content(Score &score, Measure *measure, const NormalizeOptions &options);
void repair_tie_jumps(MasterScore &master, const NormalizeOptions &options);
} // namespace engrave::score::detail
