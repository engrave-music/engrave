module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
import engrave.score.editing;
import engrave.io.mscx;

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

/**
 \file
 Implementation of EngravingItem, ElementList
*/

#define LOG_PROP() \
    if (0) LOGD()

using namespace engrave::base::io;
using namespace engrave::base::draw;
using namespace engrave::score;
using namespace engrave::score::rendering::score;

namespace engrave::score {
static thread_local unsigned layout_read_barriers = 0;

LayoutReadBarrier::LayoutReadBarrier() { ++layout_read_barriers; }

LayoutReadBarrier::~LayoutReadBarrier() { --layout_read_barriers; }

bool LayoutReadBarrier::active() noexcept { return layout_read_barriers != 0; }

static_assert(!__is_polymorphic(EngravingItem));
static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) == 112, "EngravingItem size must not grow");

namespace {
thread_local LayoutParentObserver g_layout_parent_observer = nullptr;
thread_local const EngravingItem *g_layout_parent_observer_target = nullptr;

// ElementType -> its ordinal at ea2b00ee48, in current enumerator order. A deleted
// enumerator loses its row; a new one needs a fresh value that no saved default uses.
struct LegacyZ {
    ElementType type;
    int ordinal;
};

constexpr LegacyZ legacy_z[] = {
    {ElementType::INVALID, 0},
    {ElementType::BRACKET_ITEM, 1},
    {ElementType::PART, 2},
    {ElementType::SHARED_PART, 3},
    {ElementType::STAFF, 4},
    {ElementType::SCORE, 5},
    {ElementType::TEXT, 6},
    {ElementType::LAYOUT_BREAK, 7},
    {ElementType::MEASURE_NUMBER, 8},
    {ElementType::MMREST_RANGE, 9},
    {ElementType::INSTRUMENT_NAME, 10},
    {ElementType::BAR_LINE, 11},
    {ElementType::STAFF_LINES, 12},
    {ElementType::SYSTEM_DIVIDER, 13},
    {ElementType::SLUR, 14},
    {ElementType::SLUR_SEGMENT, 15},
    {ElementType::TIE, 16},
    {ElementType::TIE_SEGMENT, 17},
    {ElementType::LAISSEZ_VIB, 18},
    {ElementType::LAISSEZ_VIB_SEGMENT, 19},
    {ElementType::PARTIAL_TIE, 20},
    {ElementType::PARTIAL_TIE_SEGMENT, 21},
    {ElementType::STEM_SLASH, 22},
    {ElementType::ARPEGGIO, 23},
    {ElementType::CHORD_BRACKET, 24},
    {ElementType::ACCIDENTAL, 25},
    {ElementType::LEDGER_LINE, 26},
    {ElementType::STEM, 27},
    {ElementType::HOOK, 28},
    {ElementType::NOTE, 29},
    {ElementType::CLEF, 30},
    {ElementType::KEYSIG, 31},
    {ElementType::AMBITUS, 32},
    {ElementType::TIMESIG, 33},
    {ElementType::REST, 34},
    {ElementType::MMREST, 35},
    {ElementType::DEAD_SLAPPED, 36},
    {ElementType::SYMBOL, 37},
    {ElementType::BREATH, 38},
    {ElementType::MEASURE_REPEAT, 39},
    {ElementType::ARTICULATION, 40},
    {ElementType::ORNAMENT, 41},
    {ElementType::FERMATA, 42},
    {ElementType::CHORDLINE, 43},
    {ElementType::DYNAMIC, 44},
    {ElementType::EXPRESSION, 45},
    {ElementType::BEAM, 46},
    {ElementType::LYRICS, 47},
    {ElementType::FIGURED_BASS, 48},
    {ElementType::FIGURED_BASS_ITEM, 49},
    {ElementType::MARKER, 50},
    {ElementType::JUMP, 51},
    {ElementType::FINGERING, 52},
    {ElementType::TUPLET, 53},
    {ElementType::TEMPO_TEXT, 54},
    {ElementType::STAFF_TEXT, 55},
    {ElementType::SYSTEM_TEXT, 56},
    {ElementType::STAVE_SHARING_LABEL, 57},
    {ElementType::SOUND_FLAG, 58},
    {ElementType::PLAY_COUNT_TEXT, 59},
    {ElementType::PLAYTECH_ANNOTATION, 60},
    {ElementType::CAPO, 61},
    {ElementType::STRING_TUNINGS, 62},
    {ElementType::TRIPLET_FEEL, 63},
    {ElementType::REHEARSAL_MARK, 64},
    {ElementType::INSTRUMENT_CHANGE, 65},
    {ElementType::STAFFTYPE_CHANGE, 66},
    {ElementType::FRET_DIAGRAM, 67},
    {ElementType::HARMONY, 68},
    {ElementType::HARP_DIAGRAM, 69},
    {ElementType::BEND, 70},
    {ElementType::TREMOLOBAR, 71},
    {ElementType::VOLTA, 72},
    {ElementType::VOLTA_SEGMENT, 73},
    {ElementType::HAIRPIN, 74},
    {ElementType::HAIRPIN_SEGMENT, 75},
    {ElementType::OTTAVA, 76},
    {ElementType::OTTAVA_SEGMENT, 77},
    {ElementType::TRILL, 78},
    {ElementType::TRILL_SEGMENT, 79},
    {ElementType::LET_RING, 80},
    {ElementType::LET_RING_SEGMENT, 81},
    {ElementType::GRADUAL_TEMPO_CHANGE, 82},
    {ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT, 83},
    {ElementType::VIBRATO, 84},
    {ElementType::VIBRATO_SEGMENT, 85},
    {ElementType::PALM_MUTE, 86},
    {ElementType::PALM_MUTE_SEGMENT, 87},
    {ElementType::WHAMMY_BAR, 88},
    {ElementType::WHAMMY_BAR_SEGMENT, 89},
    {ElementType::RASGUEADO, 90},
    {ElementType::RASGUEADO_SEGMENT, 91},
    {ElementType::HARMONIC_MARK, 92},
    {ElementType::HARMONIC_MARK_SEGMENT, 93},
    {ElementType::PICK_SCRAPE, 94},
    {ElementType::PICK_SCRAPE_SEGMENT, 95},
    {ElementType::TEXTLINE, 96},
    {ElementType::TEXTLINE_SEGMENT, 97},
    {ElementType::PEDAL, 98},
    {ElementType::PEDAL_SEGMENT, 99},
    {ElementType::LYRICSLINE, 100},
    {ElementType::LYRICSLINE_SEGMENT, 101},
    {ElementType::PARTIAL_LYRICSLINE, 102},
    {ElementType::PARTIAL_LYRICSLINE_SEGMENT, 103},
    {ElementType::GLISSANDO, 104},
    {ElementType::GLISSANDO_SEGMENT, 105},
    {ElementType::NOTELINE, 106},
    {ElementType::NOTELINE_SEGMENT, 107},
    {ElementType::SPACER, 110},
    {ElementType::STAFF_STATE, 111},
    {ElementType::NOTEHEAD, 112},
    {ElementType::NOTEDOT, 113},
    {ElementType::IMAGE, 114},
    {ElementType::MEASURE, 115},
    {ElementType::TAB_DURATION_SYMBOL, 119},
    {ElementType::FSYMBOL, 120},
    {ElementType::PAGE, 121},
    {ElementType::TEXTLINE_BASE, 123},
    {ElementType::BRACKET, 124},
    {ElementType::SEGMENT, 125},
    {ElementType::SYSTEM, 126},
    {ElementType::CHORD, 127},
    {ElementType::HBOX, 128},
    {ElementType::VBOX, 129},
    {ElementType::TBOX, 130},
    {ElementType::FBOX, 131},
    {ElementType::BAGPIPE_EMBELLISHMENT, 133},
    {ElementType::STICKING, 134},
    {ElementType::GRACE_NOTES_GROUP, 135},
    {ElementType::GUITAR_BEND, 136},
    {ElementType::GUITAR_BEND_SEGMENT, 137},
    {ElementType::GUITAR_BEND_HOLD, 138},
    {ElementType::GUITAR_BEND_HOLD_SEGMENT, 139},
    {ElementType::GUITAR_BEND_TEXT, 140},
    {ElementType::TREMOLO_TWOCHORD, 141},
    {ElementType::TREMOLO_SINGLECHORD, 142},
    {ElementType::TIME_TICK_ANCHOR, 143},
    {ElementType::PARENTHESIS, 144},
    {ElementType::HAMMER_ON_PULL_OFF, 145},
    {ElementType::HAMMER_ON_PULL_OFF_SEGMENT, 146},
    {ElementType::HAMMER_ON_PULL_OFF_TEXT, 147},
    {ElementType::TAPPING, 148},
    {ElementType::TAPPING_HALF_SLUR, 149},
    {ElementType::TAPPING_HALF_SLUR_SEGMENT, 150},
    {ElementType::TAPPING_TEXT, 151},
    {ElementType::JIANPU_OCTAVE_DOT, 152},
    {ElementType::JIANPU_DURATION_LINE, 153},
    {ElementType::ROOT_ITEM, 155},
    {ElementType::DUMMY, 156},
};

constexpr loia::usize kLegacyZCount = sizeof(legacy_z) / sizeof(legacy_z[0]);

constexpr bool legacy_z_matches_enum() {
    for (loia::usize i = 0; i < kLegacyZCount; ++i) {
        if (legacy_z[i].type != static_cast<ElementType>(i)) return false;
    }
    return true;
}

static_assert(kLegacyZCount == static_cast<loia::usize>(ElementType::MAXTYPE), "every ElementType needs a pinned z order");
static_assert(legacy_z_matches_enum(), "legacy_z rows must follow ElementType order");
} // namespace

int default_z(ElementType type) { return legacy_z[static_cast<loia::usize>(type)].ordinal * 100; }

EngravingItem::EngravingItem(const ElementType &type, EngravingObject *parent, ElementFlags f) : EngravingObject(type, parent) {
    flags_ = f;
    color_ = configuration()->default_color();
    z_ = -1;
    min_distance_ = 0.0_sp;
}

EngravingItem::EngravingItem(const EngravingItem &e, bool link) : EngravingItem(e.type(), e, link) {}

EngravingItem::EngravingItem(ElementType type, const EngravingItem &e, bool link) : EngravingObject(type, e) {
    offset_ = e.offset_;
    track_ = e.track_;
    flags_ = e.flags_;
    color_ = e.color_;
    min_distance_ = e.min_distance_;
    exclude_vertical_align_ = e.exclude_vertical_align_;

    if (is_tx_snapshot_active()) {
        is_position_linked_to_master_value = e.is_position_linked_to_master_value;
        is_appearance_linked_to_master_value = e.is_appearance_linked_to_master_value;
        exclude_from_other_parts_value = e.exclude_from_other_parts_value;
        z_ = e.z_;
        left_parenthesis_ = e.left_parenthesis_;
        right_parenthesis_ = e.right_parenthesis_;
        return;
    }

    z_ = e.z();

    if (Parenthesis *lp = e.authored_left_paren()) {
        Parenthesis *cloned = lp->clone();
        cloned->set_ownership_parent(this);
        cloned->set_track(track());
        cloned->set_eid(master_score()->eid_register()->new_eid(false));
        left_parenthesis_ = EngravingObject::dom_handle(cloned);
        if (link) {
            mutate_link_objects(cloned, lp);
        }
    }
    if (Parenthesis *rp = e.authored_right_paren()) {
        Parenthesis *cloned = rp->clone();
        cloned->set_ownership_parent(this);
        cloned->set_track(track());
        cloned->set_eid(master_score()->eid_register()->new_eid(false));
        right_parenthesis_ = EngravingObject::dom_handle(cloned);
        if (link) {
            mutate_link_objects(cloned, rp);
        }
    }
}

Staff *EngravingItem::staff() noexcept {
    if (!has_staff() || score_->no_staves()) {
        return nullptr;
    }
    return score_->staff(staff_idx());
}

const Staff *EngravingItem::staff() const noexcept {
    if (!has_staff() || score_->no_staves()) {
        return nullptr;
    }
    return score_->staff(staff_idx());
}

void EngravingItem::clear_dom_links_for_tx() noexcept {
    left_parenthesis_ = {};
    right_parenthesis_ = {};
    EngravingObject::clear_dom_links_for_tx();
}

void EngravingItem::release_layout_data() {
    if (auto *store = bound_layout_store()) {
        store->erase(*this);
    }
}

EngravingItem::~EngravingItem() {
    if (is_tx_snapshot_active()) {
        return;
    }
    Parenthesis *lp = resolve(left_parenthesis_);
    left_parenthesis_ = {};
    delete lp;
    Parenthesis *rp = resolve(right_parenthesis_);
    right_parenthesis_ = {};
    delete rp;
    if (score() && Score::is_alive(score()) && master_score() && Score::is_alive(master_score()))
        master_score()->eid_register()->touch_destroying(*this);
    // Snapping links are reciprocal non-owning display pointers. Detach while
    // both objects are still alive, including deletion between layout runs.
    if (auto *store = bound_layout_store()) {
        auto *data = store->mut_data(*this);
        data->disconnect_snapped_items();
        if (auto *shared = data->sharing_links.shared_item) disconnect_shared_item(shared, this);
        disconnect_all_origin_items(this);
    }
    Score::on_element_destruction(this);
    if (auto *store = bound_layout_store()) {
        // Spanner's destructor already retired borrowers while its segments were live.
        store->erase_payload(*this, is_spanner());
    } else if (!is_spanner() && score() && Score::is_alive(score())) {
        if (auto *store = score()->layout_data_store()) store->retire_destroyed_item(*this);
    }
}

ScopedLayoutParentObserver::ScopedLayoutParentObserver(LayoutParentObserver observer, const EngravingItem *target) noexcept
    : previous_observer_(g_layout_parent_observer), previous_target_(g_layout_parent_observer_target) {
    g_layout_parent_observer = observer;
    g_layout_parent_observer_target = target;
}

ScopedLayoutParentObserver::~ScopedLayoutParentObserver() noexcept {
    g_layout_parent_observer = previous_observer_;
    g_layout_parent_observer_target = previous_target_;
}

void EngravingItem::notify_layout_parent_observer(const EngravingItem *item) noexcept {
    if (g_layout_parent_observer && (!g_layout_parent_observer_target || g_layout_parent_observer_target == item)) [[unlikely]] {
        g_layout_parent_observer(item);
    }
}

EngravingItem *EngravingItem::layout_parent() const {
    notify_layout_parent_observer(this);
    return GeometryDispatch::layout_parent(*this);
}

EngravingItem *EngravingItem::layout_parent_impl() const {
    auto *parent = ownership_parent();
    return parent && parent->is_engraving_item() ? to_engraving_item(parent) : nullptr;
}

const EngravingItem *EngravingItem::element_base() const { return GeometryDispatch::element_base(*this); }

EngravingConfiguration *EngravingItem::configuration() const { return score()->configuration(); }

rendering::score::ScoreRenderer *EngravingItem::renderer() const { return score()->renderer(); }

void EngravingItem::spatium_changed(double old_value, double new_value) { MutationDispatch::spatium_changed(*this, old_value, new_value); }

void EngravingItem::spatium_changed_impl(double old_value, double new_value) {
    before_write();
    if (offset_is_spatium_dependent()) {
        offset_ *= (new_value / old_value);
    }
}

//    the scale of a staff changed

void EngravingItem::local_spatium_changed(double old_value, double new_value) {
    MutationDispatch::local_spatium_changed(*this, old_value, new_value);
}

void EngravingItem::local_spatium_changed_impl(double old_value, double new_value) {
    before_write();
    if (offset_is_spatium_dependent()) {
        offset_ *= (new_value / old_value);
    }
}

double EngravingItem::spatium() const {
    EngravingItem *p = layout_parent();
    if (system_flag() || (p && p->system_flag())) {
        return style().spatium();
    }
    const Staff *s = staff();
    return s ? s->spatium(this) : style().spatium();
}

double EngravingItem::default_spatium() const { return style().default_spatium(); }

bool EngravingItem::offset_is_spatium_dependent_impl() const { return size_is_spatium_dependent() || (flags_ & ElementFlag::ON_STAFF); }

Sid EngravingItem::default_pos_sid() const {
    const ElementType t = type();
    if (t == ElementType::HAIRPIN && static_cast<const Hairpin *>(this)->is_line_type()) {
        return place_above() ? Sid::HAIRPIN_LINE_POS_ABOVE : Sid::HAIRPIN_LINE_POS_BELOW;
    }
    if (t == ElementType::TEXTLINE && system_flag()) {
        return place_above() ? Sid::SYSTEM_TEXT_LINE_POS_ABOVE : Sid::SYSTEM_TEXT_LINE_POS_BELOW;
    }
    const ElementTypeTraits &traits = element_type_traits(t);
    if (traits.is_text_base) {
        const OffsetSids offsets = text_style(static_cast<const TextBase *>(this)->text_style_type())->offset_sids;
        return place_above() ? offsets.above : offsets.below;
    }
    if (traits.default_pos_above == traits.default_pos_below) {
        return traits.default_pos_above;
    }
    return place_above() ? traits.default_pos_above : traits.default_pos_below;
}

bool EngravingItem::allow_time_anchor() const {
    const ElementTypeTraits &traits = element_type_traits(type());
    if (!traits.allow_time_anchor) {
        return false;
    }
    if (traits.is_text_base || is_fret_diagram()) {
        return ownership_parent() && parent()->is_segment();
    }
    return true;
}

bool EngravingItem::can_be_excluded_from_other_parts() const {
    if (is_clef()) {
        return !to_clef(this)->is_header();
    }
    return element_type_traits(type()).can_be_excluded_from_other_parts;
}

bool EngravingItem::has_voice_assignment_properties() const {
    if (is_text()) {
        return to_text(this)->has_voice_assignment_properties_impl();
    }
    return element_type_traits(type()).has_voice_assignment_properties;
}

PointF EngravingItem::default_pos() const {
    if (element_type_traits(type()).is_text_base) {
        return static_cast<const TextBase *>(this)->default_pos_impl();
    }
    return default_pos_impl();
}

PointF EngravingItem::default_pos_impl() const {
    Sid style_id = default_pos_sid();

    if (style_id == Sid::NOSTYLE) {
        return PointF();
    }

    PointF offset_pos = style().value(style_id).value<PointF>();
    if (offset_is_spatium_dependent()) {
        offset_pos *= spatium();
    } else {
        offset_pos *= ::engrave::score::dpmm;
    }

    return offset_pos;
}

bool EngravingItem::place_multiple() const {
    if (is_instrument_change()) {
        return to_instrument_change(this)->place_multiple_impl();
    }
    if (is_measure_repeat()) {
        return to_measure_repeat(this)->place_multiple_impl();
    }
    return true;
}

void EngravingItem::set_offset(const PointF &o) {
    before_write();
    if (is_rest_family()) {
        static_cast<Rest *>(this)->set_offset_impl(o);
        return;
    }
    set_offset_impl(o);
}

double EngravingItem::absolute_from_spatium(const Spatium &sp) const {
    if (is_box()) {
        return static_cast<const Box *>(this)->absolute_from_spatium_impl(sp);
    }
    return absolute_from_spatium_impl(sp);
}

bool EngravingItem::system_flag() const {
    if (is_time_sig()) {
        return to_time_sig(this)->system_flag_impl();
    }
    if (is_measure_number()) {
        return style().style_v(Sid::MEASURE_NUMBER_PLACEMENT_MODE).value<MeasureNumberPlacement>() != MeasureNumberPlacement::ON_ALL_STAVES;
    }
    return system_flag_impl();
}

void EngravingItem::set_autoplace(bool v) {
    before_write();
    if (is_spanner()) {
        static_cast<Spanner *>(this)->set_autoplace_impl(v);
        return;
    }
    set_autoplace_impl(v);
}

void EngravingItem::move(const PointF &s) {
    if (is_beam()) {
        to_beam(this)->move_impl(s);
        return;
    }
    move_impl(s);
}

PlacementV EngravingItem::placement() const { return GeometryDispatch::placement(*this); }

PlacementV EngravingItem::placement_impl() const {
    return flag(ElementFlag::PLACE_ABOVE) && !is_system_object_below_bottom_staff() ? PlacementV::ABOVE : PlacementV::BELOW;
}

double EngravingItem::mag_s() const { return mag() * (style().spatium() / default_spatium()); }

EngravingItem *EngravingItem::clone_item() const { return CloneDispatch::clone(score_, *this); }

EngravingItem *EngravingItem::clone_layout_item() const {
    ScopedLayoutAllocation layout_alloc(score_);
    return CloneDispatch::clone(score_, *this);
}

EngravingItem *EngravingItem::linked_clone() { return MutationDispatch::linked_clone(*this); }

EngravingItem *EngravingItem::linked_clone_impl() {
    EngravingItem *e = clone();
    mutate_link_objects(e, this);
    return e;
}

void EngravingItem::delete_later() {
    auto *ms = master_score();
    if (pool_kind() == DomPoolKind::AuthoredPool) {
        ms->mutation_session()->retire_source(*this);
    } else {
        ms->mutation_session()->retire_layout(this);
    }
}

/// If leaf node, apply `func` on this element (after checking if it is visible).
/// Otherwise, recurse over all children (see ScoreElement::scanElements).
/// Note: This function is overridden in some classes to skip certain children,
/// or to apply `func` even to non-leaf nodes.

void EngravingItem::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    if (Parenthesis *lp = left_paren()) {
        lp->scan_elements(func);
    }

    if (Parenthesis *rp = right_paren()) {
        rp->scan_elements(func);
    }

    func(this);
}

bool EngravingItem::collect_for_drawing() const { return GeometryDispatch::collect_for_drawing(*this); }

bool EngravingItem::collect_for_drawing_impl() const { return visible(); }

void EngravingItem::reset_impl() {
    before_write();
    reset_property_linked(Pid::AUTOPLACE);
    reset_property_linked(Pid::PLACEMENT);
    reset_property_linked(Pid::MIN_DISTANCE);
    reset_property_linked(Pid::OFFSET);
    reset_property_linked(Pid::LEADING_SPACE);
    EngravingObject::reset_impl();
}

void EngravingItem::change(EngravingItem *o, EngravingItem *n) {
    if (is_measure()) {
        to_measure(this)->change_impl(o, n);
        return;
    }
    if (is_system()) {
        to_system(this)->change_impl(o, n);
        return;
    }
    change_impl(o, n);
}

void EngravingItem::change_impl(EngravingItem *o, EngravingItem *n) {
    before_write();
    remove(o);
    add(n);
}

const StaffType *EngravingItem::staff_type() const {
    const Staff *s = staff();
    return s ? s->staff_type_for_element(this) : nullptr;
}

bool EngravingItem::on_tab_staff() const {
    const StaffType *stt = staff_type();
    return stt ? stt->is_tab_staff() : false;
}

bool EngravingItem::on_jianpu_staff() const {
    const Staff *st = staff();
    return st ? st->is_jianpu_staff(tick()) : false;
}

void EngravingItem::set_track(track_idx_t val) {
    before_write();
    TreeDispatch::set_track(*this, val);
}

void EngravingItem::set_track_impl(track_idx_t val) {
    before_write();
    IF_ASSERT_FAILED(val < score_->ntracks() || val == 0 || val == engrave::base::nidx) {
        // Zero and muse::nidx have special use cases.
        // In all other cases the track can't be larger than the total track count.
        return;
    }

    if (track() != val && score() && Score::is_alive(score()) && master_score() && Score::is_alive(master_score()))
        master_score()->eid_register()->touch(*this);
    if (track() != val && is_duration_element()) record_rhythm_write(*this);
    if (track() != val && (is_clef() || is_key_sig() || is_time_sig())) record_timeline_write(*this);
    const bool regroup = track() != val && is_spanner() && dom_id() && score_;
    track_ = static_cast<loia::u32>(val);
    if (regroup) score_->spanner_map().change_group_or_links(SpannerId{dom_id()});

    if (Parenthesis *lp = authored_left_paren()) {
        lp->set_track(val);
    }
    if (Parenthesis *rp = authored_right_paren()) {
        rp->set_track(val);
    }
}

int EngravingItem::z() const { return z_ == -1 ? default_z(type()) : z_; }

void EngravingItem::set_z(int val) {
    before_write();
    if (is_spanner()) {
        static_cast<Spanner *>(this)->set_z_impl(val);
        return;
    }
    set_z_impl(val);
}

staff_idx_t EngravingItem::staff_idx() const { return track2staff(track()); }

void EngravingItem::set_staff_idx(staff_idx_t val) {
    before_write();
    voice_idx_t voice_idx = voice();
    set_track(staff2track(val, voice_idx == engrave::base::nidx ? 0 : voice_idx));
}

staff_idx_t EngravingItem::effective_staff_idx() const {
    if (is_instrument_name()) {
        return to_instrument_name(this)->effective_staff_idx_impl();
    }
    return effective_staff_idx_impl();
}

staff_idx_t EngravingItem::effective_staff_idx_impl() const {
    return effective_staff_idx_on_system(to_system(find_ancestor(ElementType::SYSTEM)));
}

staff_idx_t EngravingItem::effective_staff_idx_on_system(const System *system) const {
    if (!system_flag()) {
        return v_staff_idx();
    }

    if (!system || system->vbox()) {
        return v_staff_idx();
    }

    if (is_system_object_below_bottom_staff()) {
        return system->last_visible_staff();
    }

    staff_idx_t original_staff_idx = staff_idx();
    if (original_staff_idx == engrave::base::nidx) {
        return engrave::base::nidx;
    }

    const Measure *m = find_measure();

    // TODO - make more system markings ignore empty cutaway measures
    auto cutaway_measure_no = [&](staff_idx_t staff_idx) {
        if (!m) {
            return false;
        }
        bool measure_no = is_measure_number();
        bool staff_visible = m->mstaves()[staff_idx].visible();
        bool cutaway = score()->staff(staff_idx)->cutaway() && m->is_empty(staff_idx);
        return (cutaway || !staff_visible) && measure_no;
    };

    const loia::Vec<Staff *> system_object_staves = score_->system_object_staves(); // CAUTION: may not be ordered
    if (original_staff_idx > 0) {
        staff_idx_t prev_sys_obj_staff_idx = 0;
        for (Staff *sys_obj_staff : system_object_staves) {
            staff_idx_t sys_obj_staff_idx = sys_obj_staff->idx();
            if (sys_obj_staff_idx > prev_sys_obj_staff_idx && sys_obj_staff_idx < original_staff_idx) {
                prev_sys_obj_staff_idx = sys_obj_staff_idx;
            }
        }

        bool omit_object = true;
        for (staff_idx_t stf_idx = prev_sys_obj_staff_idx; stf_idx < original_staff_idx; ++stf_idx) {
            if (score_->staff(stf_idx)->layout_show() && system->staff(stf_idx)->show() && !cutaway_measure_no(stf_idx)) {
                omit_object = false;
                break;
            }
        }

        if (omit_object) {
            // If all staves between this and the previous system object are hidden
            // we omit this object because it will be replaced by the upper one
            return engrave::base::nidx;
        }
    }

    if (score_->staff(original_staff_idx)->layout_show() && system->staff(original_staff_idx)->show() &&
        !cutaway_measure_no(original_staff_idx)) {
        return original_staff_idx;
    }

    return system->next_visible_staff(original_staff_idx);
}

bool EngravingItem::is_top_system_object() const { return system_flag() && track() == 0; }

staff_idx_t EngravingItem::v_staff_idx() const { return GeometryDispatch::v_staff_idx(*this); }

staff_idx_t EngravingItem::v_staff_idx_impl() const { return staff_idx(); }

voice_idx_t EngravingItem::voice() const { return track2voice(track()); }

void EngravingItem::set_voice(voice_idx_t v) {
    before_write();
    set_track((track() / ::engrave::score::voices) * ::engrave::score::voices + v);
}

Fraction EngravingItem::tick() const { return GeometryDispatch::tick(*this); }

Fraction EngravingItem::tick_impl() const {
    // walks EngravingObject, because the chain leaves EngravingItem at the score
    for (const EngravingObject *e = ownership_parent(); e; e = e->ownership_parent()) {
        if (e->is_segment()) {
            return to_segment(e)->tick();
        } else if (e->is_measure_base()) {
            return to_measure_base(e)->tick();
        }
    }
    return Fraction(0, 1);
}

Fraction EngravingItem::rtick() const { return GeometryDispatch::rtick(*this); }

Fraction EngravingItem::rtick_impl() const {
    for (const EngravingObject *e = ownership_parent(); e; e = e->ownership_parent()) {
        if (e->is_segment()) {
            return to_segment(e)->rtick();
        }
    }
    return Fraction(0, 1);
}

Fraction EngravingItem::beat() const {
    // Returns an appropriate fraction of ticks for use as a "Beat" reference
    // in the Select All Similar filter.
    int bar, beat, ticks;
    const TimeSigMap *tsm = score()->sigmap();
    tsm->tick_values(tick().ticks(), &bar, &beat, &ticks);
    int ticks_b = ticks_beat(tsm->timesig(tick().ticks()).timesig().denominator());

    Fraction complex_fraction((++beat * ticks_b) + ticks, ticks_b);
    return complex_fraction.reduced();
}

Part *EngravingItem::part() const {
    const Staff *s = staff();
    return s ? s->part() : 0;
}

Part *EngravingItem::origin_part() const {
    Part *p = part();
    return p ? p->origin_part(track(), tick()) : nullptr;
}

void EngravingItem::set_color(const Color &c) {
    before_write();
    MutationDispatch::set_color(*this, c);
}

void EngravingItem::set_color_impl(const Color &c) {
    before_write();
    color_ = c;
}

Color EngravingItem::color() const { return GeometryDispatch::color(*this); }

Color EngravingItem::color_impl() const { return color_; }

Color EngravingItem::cur_color() const { return GeometryDispatch::cur_color(*this); }

Color EngravingItem::cur_color_impl() const { return color(); }

PointF EngravingItem::system_pos() const {
    // Returns position in system coordinates. Only applicable to items
    // that have a System ancestor.

    IF_ASSERT_FAILED(find_ancestor(ElementType::SYSTEM)) { return PointF(); }

    PointF result = pos();
    EngravingItem *ancestor = layout_parent();
    while (ancestor && !ancestor->is_system()) {
        result += ancestor->pos();
        ancestor = ancestor->layout_parent();
    }

    return result;
}

//    return position in canvas coordinates

PointF EngravingItem::page_pos() const { return GeometryDispatch::page_pos(*this); }

PointF EngravingItem::page_pos_impl() const {
    PointF p(pos());
    EngravingItem *parent = layout_parent();
    if (parent == nullptr) {
        return p;
    }

    staff_idx_t idx = effective_staff_idx();

    if (idx == engrave::base::nidx) {
        idx = v_staff_idx();
    }

    auto measure_staff_y = [this](const Measure *measure, staff_idx_t idx) -> double {
        if (!measure) {
            return 0.0;
        }
        if (measure->mstaves().size() <= idx) {
            LOGD("staffIdx out of bounds: %s", type_name());
            return 0.0;
        }
        return measure->staff_lines_y(idx);
    };

    auto system_staff_y = [this](const System *system, staff_idx_t idx) -> double {
        if (!system) {
            return 0.0;
        }
        if (system->staves().size() <= idx) {
            LOGD("staffIdx out of bounds: %s", type_name());
            return 0.0;
        }
        return system->staff_ypage(idx);
    };

    if (flags_ & ElementFlag::ON_STAFF) {
        // Segments, measures and systems all contain multiple staves
        // Find the position of the stave that this item is on
        if (parent->is_segment()) {
            Segment *segment = to_segment(parent);
            Measure *measure = segment ? segment->measure() : nullptr;
            System *system = measure ? measure->system() : nullptr;
            p.ry() += measure_staff_y(measure, idx) + system_staff_y(system, idx);
        } else if (parent->is_measure()) {
            Measure *measure = to_measure(parent);
            System *system = measure->system();
            p.ry() += measure_staff_y(measure, idx) + system_staff_y(system, idx);
        } else if (parent->is_system()) {
            System *system = to_system(parent);
            p.ry() += system_staff_y(system, idx);
        } else {
            return p + parent->page_pos();
        }
        p.rx() = page_x();
    } else {
        if (parent->layout_parent()) {
            p += parent->page_pos();
        }
    }
    return p;
}

PointF EngravingItem::canvas_pos() const { return GeometryDispatch::canvas_pos(*this); }

PointF EngravingItem::canvas_pos_impl() const {
    PointF p(pos());
    EngravingItem *parent = layout_parent();
    if (parent == nullptr) {
        return p;
    }

    staff_idx_t idx = effective_staff_idx();

    if (idx == engrave::base::nidx) {
        idx = v_staff_idx();
    }

    auto measure_staff_y = [this](const Measure *measure, staff_idx_t idx) -> double {
        if (!measure) {
            return 0.0;
        }
        if (measure->mstaves().size() <= idx) {
            LOGD("staffIdx out of bounds: %s", type_name());
            return 0.0;
        }
        return measure->staff_lines_y(idx);
    };

    auto system_staff_y = [this](const System *system, staff_idx_t idx) -> double {
        if (!system) {
            return 0.0;
        }
        if (system->staves().size() <= idx) {
            LOGD("staffIdx out of bounds: %s", type_name());
            return 0.0;
        }
        return system->staff_ypage(idx);
    };

    auto page_y = [](const Page *page) -> double {
        if (!page) {
            return 0.0;
        }
        return page->y();
    };

    if (flags_ & ElementFlag::ON_STAFF) {
        // Segments, measures and systems all contain multiple staves
        // Find the position of the stave that this item is on
        if (parent->is_segment()) {
            Segment *segment = to_segment(parent);
            Measure *measure = segment ? segment->measure() : nullptr;
            System *system = measure ? measure->system() : nullptr;
            Page *page = system ? system->page() : nullptr;
            p.ry() += measure_staff_y(measure, idx) + system_staff_y(system, idx) + page_y(page);
        } else if (parent->is_measure()) {
            Measure *measure = to_measure(parent)->covering_mm_rest_or_this();
            System *system = measure->system();
            Page *page = system->page();
            p.ry() += measure_staff_y(measure, idx) + system_staff_y(system, idx) + page_y(page);
        } else if (parent->is_system()) {
            System *system = to_system(parent);
            p.ry() += system_staff_y(system, idx);
        } else {
            return p + parent->canvas_pos();
        }
        p.rx() = canvas_x();
    } else {
        p += parent->canvas_pos();
    }
    return p;
}

double EngravingItem::page_x() const {
    double xp = x();
    for (EngravingItem *e = layout_parent(); e && e->layout_parent(); e = e->layout_parent()) {
        xp += e->x();
    }
    return xp;
}

double EngravingItem::canvas_x() const {
    double xp = x();
    for (EngravingItem *e = layout_parent(); e; e = e->layout_parent()) {
        xp += e->x();
    }
    return xp;
}

//    Return true if \a rr intersects bounding box of object.
//    Note: \a rr is in page coordinates

bool EngravingItem::intersects(const RectF &rr) const { return shape().intersects(rr.translated(-page_pos())); }

///   Remove \a el from the list. Return true on success.

bool ElementList::remove(EngravingItem *el) {
    auto i = loia::find(begin(), end(), el);
    if (i == end()) {
        return false;
    }
    erase(i);
    return true;
}

void ElementList::replace(EngravingItem *o, EngravingItem *n) {
    auto i = loia::find(begin(), end(), o);
    if (i == end()) {
        LOGD("ElementList::replace: element not found");
        return;
    }
    *i = n;
}

void EngravingItem::dump() const {
    if (is_tuplet()) {
        to_tuplet(this)->dump_impl();
        return;
    }
    dump_impl();
}

void EngravingItem::dump_impl() const {
    const LayoutData *ldata = this->ldata();
    LOGD("---EngravingItem: %s, pos(%4.2f,%4.2f)"
         "\n   bbox(%g,%g,%g,%g)"
         "\n   abox(%g,%g,%g,%g)"
         "\n  parent: %p",
         type_name(), ldata->pos().x(), ldata->pos().y(), ldata->bbox().x(), ldata->bbox().y(), ldata->bbox().width(),
         ldata->bbox().height(), page_bounding_rect().x(), page_bounding_rect().y(), page_bounding_rect().width(),
         page_bounding_rect().height(), ownership_parent());
}

void EngravingItem::add(EngravingItem *e) {
    before_write();
    TreeDispatch::add(*this, e);
}

void EngravingItem::add_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::PARENTHESIS: {
            Parenthesis *p = to_parenthesis(e);
            p->set_visible(visible());
            if (p->direction() == DirectionH::LEFT) {
                Parenthesis *old = resolve(left_parenthesis_);
                left_parenthesis_ = EngravingObject::dom_handle(p);
                if (old && old != p) {
                    delete old;
                }
            } else if (p->direction() == DirectionH::RIGHT) {
                Parenthesis *old = resolve(right_parenthesis_);
                right_parenthesis_ = EngravingObject::dom_handle(p);
                if (old && old != p) {
                    delete old;
                }
            }
            break;
        }
        default: LOGD("EngravingItem: cannot add %s to %s", e->type_name(), type_name());
    }
}

void EngravingItem::remove(EngravingItem *e) {
    before_write();
    TreeDispatch::remove(*this, e);
}

void EngravingItem::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::PARENTHESIS: {
            if (e && e->dom_id() == left_parenthesis_.id) {
                left_parenthesis_ = {};
            }
            if (e && e->dom_id() == right_parenthesis_.id) {
                right_parenthesis_ = {};
            }
            break;
        }
        default:
            ASSERT_X(engrave::base::text_ops::arg("EngravingItem: cannot remove %1 from %2",
                                                  engrave::base::text_ops::from_ascii(e->type_name()),
                                                  engrave::base::text_ops::from_ascii(type_name())));
    }
}

void EngravingItem::added() { TreeDispatch::added(*this); }

void EngravingItem::removed() { TreeDispatch::removed(*this); }

bool EngravingItem::display_visible() const { return is_note() ? to_note(this)->display_visible() : get_property(Pid::VISIBLE).to_bool(); }

bool element_less_than(const EngravingItem *const e1, const EngravingItem *const e2) {
    if (e1->z() == e2->z()) {
        const bool visible1 = e1->display_visible();
        const bool visible2 = e2->display_visible();
        if (visible1 && !visible2) {
            return false;
        }
        if (!visible1 && visible2) {
            return true;
        }

        return e1->track() < e2->track();
    }

    return e1->z() < e2->z();
}

bool EngravingItem::autoplace() const {
    if (!score() || !style().style_b(Sid::AUTOPLACE_ENABLED)) {
        return false;
    }
    return !flag(ElementFlag::NO_AUTOPLACE);
}

PropertyValue EngravingItem::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TICK: return tick();
        case Pid::TRACK: return track();
        case Pid::VOICE: return voice();
        case Pid::GENERATED: return generated();
        case Pid::COLOR: return PropertyValue::from_value(color());
        case Pid::VISIBLE: return visible();
        case Pid::OFFSET: return PropertyValue::from_value(offset_);
        case Pid::MIN_DISTANCE: return min_distance_;
        case Pid::PLACEMENT: return has_voice_assignment_properties() ? placement() : EngravingItem::placement_impl();
        case Pid::AUTOPLACE: return autoplace();
        case Pid::Z: return z();
        case Pid::SYSTEM_FLAG: return system_flag();
        case Pid::SIZE_SPATIUM_DEPENDENT: return size_is_spatium_dependent();
        case Pid::POSITION_LINKED_TO_MASTER: return is_position_linked_to_master_value;
        case Pid::APPEARANCE_LINKED_TO_MASTER: return is_appearance_linked_to_master_value;
        case Pid::EXCLUDE_FROM_OTHER_PARTS: return exclude_from_other_parts_value;
        case Pid::EXCLUDE_VERTICAL_ALIGN: return exclude_vertical_align_;
        case Pid::HAS_PARENTHESES: return parentheses_mode();
        default:
            if (ownership_parent()) {
                return ownership_parent()->get_property(property_id);
            }

            return PropertyValue();
    }
}

bool EngravingItem::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::TRACK: set_track(v.value<track_idx_t>()); break;
        case Pid::VOICE: set_voice(v.value<voice_idx_t>()); break;
        case Pid::GENERATED: set_generated(v.to_bool()); break;
        case Pid::COLOR: set_color(v.value<Color>()); break;
        case Pid::VISIBLE: set_visible(v.to_bool()); break;
        case Pid::OFFSET: offset_ = v.value<PointF>(); break;
        case Pid::MIN_DISTANCE: set_min_distance(v.value<Spatium>()); break;
        case Pid::PLACEMENT: set_placement(v.value<PlacementV>()); break;
        case Pid::AUTOPLACE: set_autoplace(v.to_bool()); break;
        case Pid::Z: set_z(v.to_int()); break;
        case Pid::SYSTEM_FLAG: set_system_flag(v.to_bool()); break;
        case Pid::SIZE_SPATIUM_DEPENDENT: set_size_is_spatium_dependent(v.to_bool()); break;
        case Pid::POSITION_LINKED_TO_MASTER:
            if (is_position_linked_to_master_value == v.to_bool()) {
                break;
            }
            if (!is_position_linked_to_master_value) {
                relink_properties_to_master(PropertyGroup::POSITION);
            }
            set_position_linked_to_master(v.to_bool());
            break;
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (is_appearance_linked_to_master_value == v.to_bool()) {
                break;
            }
            if (!is_appearance_linked_to_master_value) {
                relink_properties_to_master(PropertyGroup::APPEARANCE);
            }
            set_appearance_linked_to_master(v.to_bool());
            break;
        case Pid::EXCLUDE_FROM_OTHER_PARTS: set_exclude_from_other_parts(v.to_bool()); break;
        case Pid::EXCLUDE_VERTICAL_ALIGN: set_exclude_vertical_align(v.to_bool()); break;
        case Pid::HAS_PARENTHESES: set_parentheses_mode(v.value<ParenthesesMode>()); break;
        default:
            if (ownership_parent() && (!is_layout_owned() || ownership_parent()->is_layout_owned())) {
                return ownership_parent()->set_property(property_id, v);
            }

            LOG_PROP() << type_name() << " unknown <" << property_name(property_id) << ">(" << int(property_id)
                       << "), data: " << v.value<loia::String>();
            return false;
    }
    trigger_layout();
    return true;
}

void EngravingItem::manage_exclusion_from_parts(bool exclude) {
    if (is_box()) {
        static_cast<Box *>(this)->manage_exclusion_from_parts_impl(exclude);
        return;
    }
    if (is_clef()) {
        to_clef(this)->manage_exclusion_from_parts_impl(exclude);
        return;
    }
    manage_exclusion_from_parts_impl(exclude);
}

void EngravingItem::manage_exclusion_from_parts_impl(bool exclude) {
    if (exclude) {
        const auto links = link_list();
        for (EngravingObject *linked_object : links) {
            if (linked_object->score() == score()) {
                continue;
            }
            EngravingItem *linked_item = to_engraving_item(linked_object);
            linked_item->score()->remove_element_linked(linked_item, false);
            linked_item->unlink_tracked();
        }
    } else {
        score()->add_element_linked(this, /*addToLinkedStaves*/ true, this);
    }
}

EngravingItem::SharingLinks &EngravingItem::mut_sharing_links() { return mutldata()->sharing_links; }

EngravingItem *EngravingItem::shared_item() const { return ldata()->sharing_links.shared_item; }

const loia::Vec<const EngravingItem *> &EngravingItem::origin_items() const { return ldata()->sharing_links.origin_items; }

void EngravingItem::connect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item,
                                        rendering::score::LayoutDataStore &store) {
    if (origin_item->shared_item() == shared_item) return;
    IF_ASSERT_FAILED(shared_item->type() == origin_item->type()) { return; }
    IF_ASSERT_FAILED(!shared_item->is_chord() && !origin_item->is_chord()) { return; }
    IF_ASSERT_FAILED(shared_item->shared_item() == nullptr && origin_item->origin_items().empty()) { return; }
    auto &origin = store.mut_data(*origin_item)->sharing_links;
    auto &destination = store.mut_data(*shared_item)->sharing_links.origin_items;
    const auto it = loia::lower_bound(destination.begin(), destination.end(), origin_item,
                                      [](const auto *first, const auto *second) noexcept { return first->track() < second->track(); });
    // Allocate the new edge before changing the old reciprocal relationship.
    destination.insert(it, origin_item);
    if (auto *previous = origin.shared_item) disconnect_shared_item(previous, origin_item, store);
    origin.shared_item = shared_item;
}

void EngravingItem::connect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item) {
    connect_shared_item(shared_item, origin_item, shared_item->ensure_layout_store());
}

void EngravingItem::disconnect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item,
                                           rendering::score::LayoutDataStore &store) {
    IF_ASSERT_FAILED(origin_item->has_layout_data() && store.mut_data(*origin_item)->sharing_links.shared_item == shared_item) { return; }
    store.mut_data(*origin_item)->sharing_links.shared_item = nullptr;
    DO_ASSERT(engrave::base::remove(store.mut_data(*shared_item)->sharing_links.origin_items, origin_item));
}

void EngravingItem::disconnect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item) {
    disconnect_shared_item(shared_item, origin_item, shared_item->ensure_layout_store());
}

void EngravingItem::disconnect_all_origin_items(EngravingItem *shared_item) {
    if (!shared_item->has_layout_data()) return;
    auto &store = shared_item->ensure_layout_store();
    auto &origins = store.mut_data(*shared_item)->sharing_links.origin_items;
    for (const auto *origin : origins) store.mut_data(*origin)->sharing_links.shared_item = nullptr;
    origins.clear();
}

void EngravingItem::disconnect_shared_tree(EngravingItem *item) {
    // Display scans depend on system visibility and skip hidden staves.
    if (item->has_layout_data()) {
        if (auto *shared = item->mut_sharing_links().shared_item) disconnect_shared_item(shared, item);
        disconnect_all_origin_items(item);
    }
    for_each_owned_item_child(*item, [](EngravingItem *child) {
        if (child) disconnect_shared_tree(child);
    });
}

bool EngravingItem::is_before(const EngravingItem *item) const {
    if (is_chord_rest()) {
        return static_cast<const ChordRest *>(this)->is_before_impl(item);
    }
    if (is_measure_base()) {
        return static_cast<const MeasureBase *>(this)->is_before_impl(item);
    }
    return is_before_impl(item);
}

bool EngravingItem::is_before_impl(const EngravingItem *item) const {
    if (!item) {
        return false;
    }
    if (tick() != item->tick()) {
        return tick() < item->tick();
    }

    const Measure *this_measure = find_measure();
    const Measure *other_measure = item->find_measure();
    if (this_measure != other_measure) {
        return this_measure->is_before(other_measure);
    }

    const EngravingItem *this_seg = find_ancestor(ElementType::SEGMENT);
    const EngravingItem *other_seg = item->find_ancestor(ElementType::SEGMENT);
    if (!this_seg || !other_seg || !this_seg->is_segment() || !other_seg->is_segment()) {
        return false;
    }

    return to_segment(this_seg)->goes_before(to_segment(other_seg));
}

const Staff *EngravingItem::staff_to_center_against(bool above, const System *system) const {
    const Part *this_part = part();
    const Staff *this_staff = staff();
    if (!this_part || !this_staff) {
        return nullptr;
    }

    const Fraction item_tick = tick();
    const Instrument *this_part_instrument = this_part->instrument(item_tick);
    const bool this_instrument_is_vocal = this_part_instrument && this_part_instrument->is_vocal_instrument();
    const bool participates_in_staff_centering = this_part->nstaves() > 1 || this_instrument_is_vocal;
    if (!participates_in_staff_centering) {
        return nullptr;
    }

    if (!system) {
        if (is_spanner()) {
            if (is_layout_copy()) {
                const Segment *start_seg = to_spanner(this)->start_segment();
                system = start_seg ? start_seg->measure()->system() : nullptr;
            } else if (const Measure *measure = score()->tick2measure(tick())) {
                // Looking up a rendered spanner anchor can create a time-tick segment.
                system = measure->system();
            }
        } else {
            system = to_system(find_ancestor(ElementType::SYSTEM));
        }
    }

    const staff_idx_t this_idx = this_staff->idx();
    staff_idx_t other_idx = engrave::base::nidx;
    if (system) {
        other_idx = above ? system->prev_visible_staff(this_idx) : system->next_visible_staff(this_idx);
    } else if (score()) {
        // Before layout creates System/SysStaff visibility (e.g. hide-empty-staves),
        // fall back to score-wide Staff::show(). Layout-backed queries refine this once laid out.
        const auto &staves = score()->staves();
        if (above) {
            for (staff_idx_t i = this_idx; i > 0; --i) {
                if (staves[i - 1] && staves[i - 1]->layout_show()) {
                    other_idx = i - 1;
                    break;
                }
            }
        } else {
            for (staff_idx_t i = this_idx + 1; i < staves.size(); ++i) {
                if (staves[i] && staves[i]->layout_show()) {
                    other_idx = i;
                    break;
                }
            }
        }
    }
    if (other_idx == engrave::base::nidx) {
        return nullptr;
    }

    const Staff *other_staff = score()->staff(other_idx);
    if (!other_staff) {
        return nullptr;
    }

    const Part *other_part = other_staff->part();
    if (other_part == this_part) {
        return other_staff;
    }

    const Instrument *other_part_instrument = other_part->instrument(item_tick);
    const bool other_instrument_is_vocal = other_part_instrument && other_part_instrument->is_vocal_instrument();

    // If the staves are not of the same part, only allow centering if they are both vocal parts:
    return this_instrument_is_vocal && other_instrument_is_vocal ? other_staff : nullptr;
}

bool EngravingItem::applies_to_all_voices_in_instrument() const {
    return has_voice_assignment_properties() &&
           get_property(Pid::VOICE_ASSIGNMENT).value<VoiceAssignment>() == VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
}

void EngravingItem::set_initial_track_and_voice_assignment(track_idx_t track, bool cur_voice_only_override) {
    before_write();
    IF_ASSERT_FAILED(track != engrave::base::nidx) { return; }

    if (configuration()->dynamics_apply_to_all_voices() && !cur_voice_only_override) {
        set_track(track_zero_voice(track));
        set_property(Pid::VOICE_ASSIGNMENT, VoiceAssignment::ALL_VOICE_IN_INSTRUMENT);
    } else {
        set_track(track);
        set_property(Pid::VOICE_ASSIGNMENT, VoiceAssignment::CURRENT_VOICE_ONLY);
    }
}

void EngravingItem::check_voice_assignment_compatible_with_track() {
    voice_idx_t current_voice = voice();
    VoiceAssignment voice_assignment = get_property(Pid::VOICE_ASSIGNMENT).value<VoiceAssignment>();

    if (voice_assignment != VoiceAssignment::CURRENT_VOICE_ONLY && current_voice != 0) {
        set_property(Pid::TRACK, track_zero_voice(track()));
    }
}

bool EngravingItem::element_applies_to_track(const track_idx_t ref_track) const {
    if (is_spanner()) {
        return static_cast<const Spanner *>(this)->element_applies_to_track_impl(ref_track);
    }
    return element_applies_to_track_impl(ref_track);
}

bool EngravingItem::element_applies_to_track_impl(const track_idx_t ref_track) const {
    if (!has_voice_assignment_properties()) {
        return ref_track == track();
    }
    const VoiceAssignment voice_assignment = get_property(Pid::VOICE_ASSIGNMENT).value<VoiceAssignment>();

    return element_applies_to_track(track(), ref_track, voice_assignment, part());
}

PlacementV EngravingItem::directed_placement() const {
    const auto styled_direction =
        score() ? style().style_v(Sid::DYNAMICS_HAIRPIN_VOICE_BASED_PLACEMENT).value<DirectionV>() : DirectionV::AUTO;
    return placement_based_on_voice_assignment(styled_direction);
}

void EngravingItem::set_placement_based_on_voice_assignment(DirectionV styled_direction) {
    before_write();
    set_placement(placement_based_on_voice_assignment(styled_direction));
}

PlacementV EngravingItem::placement_based_on_voice_assignment(DirectionV styled_direction) const {
    const auto direction = get_property(Pid::DIRECTION).value<DirectionV>();
    if (direction != DirectionV::AUTO) return direction == DirectionV::UP ? PlacementV::ABOVE : PlacementV::BELOW;
    if (styled_direction != DirectionV::AUTO) return styled_direction == DirectionV::UP ? PlacementV::ABOVE : PlacementV::BELOW;

    const Part *item_part = score() ? part() : nullptr;
    if (!item_part || (!is_spanner() && !ownership_parent())) return EngravingItem::placement_impl();

    PlacementV new_placement = PlacementV::BELOW;
    const bool center_between_staves = get_property(Pid::CENTER_BETWEEN_STAVES).value<AutoOnOff>() == AutoOnOff::ON;
    const bool gap_above = center_between_staves && staff_to_center_against(true);
    const bool gap_below = center_between_staves && staff_to_center_against(false);

    if (item_part->nstaves() > 1 && (gap_above || gap_below)) {
        bool is_on_last_staff_of_instrument = staff_idx() == item_part->staves().back()->idx();
        new_placement = is_on_last_staff_of_instrument ? PlacementV::ABOVE : PlacementV::BELOW;
    } else {
        VoiceAssignment voice_assignment = get_property(Pid::VOICE_ASSIGNMENT).value<VoiceAssignment>();
        if (voice_assignment == VoiceAssignment::ALL_VOICE_IN_INSTRUMENT || voice_assignment == VoiceAssignment::ALL_VOICE_IN_STAFF) {
            if (style().style_b(Sid::DYNAMICS_HAIRPINS_ABOVE_FOR_VOCAL_STAVES)) {
                const Part *origin = origin_part();
                const Instrument *instrument = origin ? origin->instrument(tick()) : nullptr;
                if (instrument && instrument->is_vocal_instrument()) new_placement = PlacementV::ABOVE;
            }
        } else if (voice() == 0) {
            // Put above the staff only in case of multiple voices at this tick (similar to stem directions)
            const Measure *measure = score()->tick2measure(tick());
            Fraction start_tick = Fraction(-1, 1);
            Fraction length = Fraction(-1, 1);
            if (is_spanner()) {
                start_tick = tick();
                length = to_spanner(this)->ticks();
            } else if (const Segment *segment = to_segment(find_ancestor(ElementType::SEGMENT))) {
                if (segment->is_time_tick_type() && segment->measure() != measure) {
                    // Edge case: this is a TimeTick segment at the end of previous measure. Happens only
                    // when dynamic is anchorToEndOfPrevious. In this case look for preceding segment.
                    segment = segment->prev1(SegmentType::DURATION);
                    if (segment) measure = segment->measure();
                }
                if (segment) {
                    start_tick = segment->tick();
                    length = segment->ticks();
                }
            } else if (measure) {
                start_tick = measure->tick();
                length = measure->ticks();
            }
            if (measure && (is_layout_copy() ? measure->rendered().has_voices(staff_idx(), start_tick, length) :
                                               measure->has_voices(staff_idx(), start_tick, length))) {
                new_placement = PlacementV::ABOVE;
            } else {
                new_placement = PlacementV::BELOW;
            }
        } else {
            new_placement = voice() % 2 ? PlacementV::BELOW : PlacementV::ABOVE;
        }
    }

    if (center_between_staves) {
        /* If the preferred side has no staff to center against but the other side has one, place
         * the item on that side instead. If neither side has one, leave the placement alone: */
        const bool prefer_above = new_placement == PlacementV::ABOVE;
        const bool preferred_gap = prefer_above ? gap_above : gap_below;
        const bool other_gap = prefer_above ? gap_below : gap_above;
        if (!preferred_gap && other_gap) {
            new_placement = prefer_above ? PlacementV::BELOW : PlacementV::ABOVE;
        }
    }

    return new_placement;
}

void EngravingItem::relink_properties_to_master(PropertyGroup prop_group) {
    LOIA_DEBUG_ASSERT(!score()->is_master());

    const auto linked_elements = link_list_for_property_propagation();
    EngravingObject *master_element = nullptr;
    for (EngravingObject *element : linked_elements) {
        if (element->score()->is_master()) {
            master_element = element;
            break;
        }
    }

    if (!master_element) {
        return;
    }

    for (int i = 0; i < static_cast<int>(Pid::END); ++i) {
        const Pid property_id = static_cast<Pid>(i);
        if (property_group(property_id) != prop_group) {
            continue;
        }
        const PropertyValue master_value = master_element->get_property(property_id);
        const PropertyFlags master_flags = master_element->property_flags(property_id);
        if (get_property(property_id) != master_value) {
            set_property(property_id, master_value);
        }
        if (property_flags(property_id) != master_flags) {
            set_property_flags(property_id, master_flags);
        }
    }
}

void EngravingItem::relink_property_to_master(Pid property_id) {
    LOIA_DEBUG_ASSERT(!score()->is_master());

    const auto linked_elements = link_list_for_property_propagation();
    EngravingObject *master_element = nullptr;
    for (EngravingObject *element : linked_elements) {
        if (element->score()->is_master()) {
            master_element = element;
            break;
        }
    }

    if (!master_element) {
        return;
    }

    set_property(property_id, master_element->get_property(property_id));
    set_property_flags(property_id, master_element->property_flags(property_id));
}

PropertyPropagation EngravingItem::property_propagation(const EngravingItem *destination_item, Pid property_id) const {
    LOIA_DEBUG_ASSERT(destination_item != this);

    if (property_link(property_id)) {
        return PropertyPropagation::PROPAGATE; // These properties are always linked, no matter what
    }

    if (property_group(property_id) == PropertyGroup::NONE) {
        return PropertyPropagation::NONE;
    }

    const Score *source_score = score();
    const Score *destination_score = destination_item->score();
    const Staff *source_staff = staff();
    const Staff *destination_staff = destination_item->staff();

    if (source_score == destination_score) {
        const bool diff_staff = source_staff != destination_staff;
        const bool visible_position_or_color =
            property_id == Pid::VISIBLE || property_id == Pid::COLOR || property_group(property_id) == PropertyGroup::POSITION;
        const bool has_parens =
            property_id == Pid::HAS_PARENTHESES && is_note() && to_note(this)->ghost() && !to_note(this)->hide_generated_parens();
        const bool link_same_score = property_link_same_score(property_id);
        if ((diff_staff && (visible_position_or_color || has_parens)) || !link_same_score) {
            // Allow visibility and position to stay independent
            return PropertyPropagation::NONE;
        }
        // Maintain every other property synced
        return PropertyPropagation::PROPAGATE;
    }

    const bool is_text_property = property_group(property_id) == PropertyGroup::TEXT;
    if (is_text_property) {
        if (source_score->is_master() && destination_item->is_property_linked_to_master(property_id)) {
            // From master score - check if destination part follows master
            return PropertyPropagation::PROPAGATE;
        }

        if (!source_score->is_master() && is_property_linked_to_master(property_id)) {
            // From part - check if source part follows master
            return PropertyPropagation::PROPAGATE;
        }
    }

    if (!source_score->is_master()) {
        // Properties are only propagated when being edited from master. If this is being edited
        // from a part score, we mark it as unlinked so it becomes independent in the part.
        return PropertyPropagation::UNLINK;
    }

    if (system_flag() && !is_top_system_object()) {
        // Let only the top system object propagate
        return PropertyPropagation::NONE;
    }

    if (destination_item->is_property_linked_to_master(property_id)) {
        return PropertyPropagation::PROPAGATE;
    }

    return PropertyPropagation::NONE;
}

void EngravingItem::change_property_impl(Pid pid, const PropertyValue &val, PropertyFlags ps) {
    before_write();
    if (pid == Pid::PLACEMENT && has_voice_assignment_properties()) {
        // Layout places these items from DIRECTION, and the writer stores only
        // DIRECTION for them; TRead maps a <placement> onto it the same way.
        const PropertyFlags flags = property_flags(Pid::DIRECTION);
        change_property(Pid::DIRECTION, val.value<PlacementV>() == PlacementV::ABOVE ? DirectionV::UP : DirectionV::DOWN,
                        flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
        return;
    }
    if (pid == Pid::AUTOPLACE && (val.to_bool() == true && !autoplace())) {
        // Switching autoplacement on. Save user-defined
        // placement properties to undo stack.
        notify_property_change(Pid::PLACEMENT);
        notify_property_change(Pid::OFFSET);
    }
    EngravingObject::change_property_impl(pid, val, ps);
}

namespace {
template <typename ResolveStyle>
PropertyValue engraving_item_property_default(const EngravingItem &self, Pid pid, ResolveStyle &&resolve_style) {
    switch (pid) {
        case Pid::GENERATED: return false;
        case Pid::VISIBLE: return true;
        case Pid::COLOR: return PropertyValue::from_value(self.configuration()->default_color());
        case Pid::PLACEMENT: {
            const Sid sid = resolve_style(pid);
            if (sid != Sid::NOSTYLE) {
                return self.style_value(pid, sid);
            }
            return PlacementV::BELOW;
        }
        case Pid::OFFSET: return PropertyValue::from_value(PointF());
        case Pid::MIN_DISTANCE: {
            const Sid sid = resolve_style(pid);
            if (sid != Sid::NOSTYLE) {
                return self.style_value(pid, sid);
            }
            return 0.0_sp;
        }
        case Pid::AUTOPLACE: return true;
        case Pid::Z: return default_z(self.type());
        case Pid::POSITION_LINKED_TO_MASTER: return true;
        case Pid::APPEARANCE_LINKED_TO_MASTER: return true;
        case Pid::EXCLUDE_FROM_OTHER_PARTS: return false;
        case Pid::EXCLUDE_VERTICAL_ALIGN: return false;
        case Pid::HAS_PARENTHESES: return ParenthesesMode::NONE;
        default: {
            const Sid sid = resolve_style(pid);
            if (sid != Sid::NOSTYLE) {
                return self.style_value(pid, sid);
            }

            if (self.ownership_parent()) {
                return self.ownership_parent()->property_default(pid);
            }

            return PropertyValue();
        }
    }
}
} // namespace

PropertyValue EngravingItem::property_default_impl(Pid pid) const {
    return engraving_item_property_default(*this, pid, [this](Pid id) { return get_property_style(id); });
}

PropertyValue EngravingItem::property_default_with_style(Pid pid, Sid sid) const {
    return engraving_item_property_default(*this, pid, [sid](Pid) { return sid; });
}

//    check if property is != default

bool EngravingItem::custom(Pid id) const { return property_default(id) != get_property(id); }

bool EngravingItem::is_printable() const {
    switch (type()) {
        case ElementType::PAGE:
        case ElementType::SYSTEM:
        case ElementType::MEASURE:
        case ElementType::SEGMENT:
        case ElementType::VBOX:
        case ElementType::HBOX:
        case ElementType::TBOX:
        case ElementType::FBOX:
        case ElementType::SPACER: return false;
        default: return true;
    }
}

bool EngravingItem::is_playable() const {
    if (is_harmony()) {
        return to_harmony(this)->is_playable_impl();
    }
    return is_playable_impl();
}

bool EngravingItem::is_playable_impl() const {
    switch (type()) {
        case ElementType::NOTE:
        case ElementType::CHORD: return true;
        case ElementType::HARMONY: return ownership_parent() && ownership_parent()->is_segment();
        default: return false;
    }
}

bool EngravingItem::is_system_object_below_bottom_staff() const {
    if (is_measure_number()) {
        return to_measure_number(this)->is_system_object_below_bottom_staff_impl();
    }
    return is_system_object_below_bottom_staff_impl();
}

bool EngravingItem::is_system_object_below_bottom_staff_impl() const {
    return system_flag() && staff() && staff()->has_system_objects_below_bottom_staff();
}

EngravingItem *EngravingItem::find_ancestor(ElementType t) {
    EngravingItem *e = this;
    while (e && e->type() != t) {
        e = e->layout_parent();
    }
    return e;
}

const EngravingItem *EngravingItem::find_ancestor(ElementType t) const {
    const EngravingItem *e = this;
    while (e && e->type() != t) {
        e = e->layout_parent();
    }
    return e;
}

template <typename Item>
static Item *enclosing_measure_base(Item *item) {
    while (item && !item->is_measure_base()) item = item->layout_parent();
    return item;
}

Measure *EngravingItem::find_measure() {
    auto *base = find_measure_base();
    return base && base->is_measure() ? to_measure(base) : nullptr;
}

const Measure *EngravingItem::find_measure() const {
    const auto *base = find_measure_base();
    return base && base->is_measure() ? to_measure(base) : nullptr;
}

MeasureBase *EngravingItem::find_measure_base() { return to_measure_base(enclosing_measure_base(this)); }

const MeasureBase *EngravingItem::find_measure_base() const { return to_measure_base(enclosing_measure_base(this)); }

void EngravingItem::add_element_linked(EngravingItem *element, bool add_to_linked_staves) {
    before_write();
    score()->add_element_linked(element, add_to_linked_staves);
}

void EngravingItem::draw_symbol(SymId id, Painter *p, const PointF &o, double scale) const {
    score()->engraving_font()->draw(id, p, mag_s() * scale, o);
}

void EngravingItem::draw_symbols(const SymIdList &symbols, Painter *p, const PointF &o, double scale) const {
    score()->engraving_font()->draw(symbols, p, mag_s() * scale, o);
}

void EngravingItem::draw_symbols(const SymIdList &symbols, Painter *p, const PointF &o, const SizeF &scale) const {
    score()->engraving_font()->draw(symbols, p, SizeF(mag_s() * scale), o);
}

double EngravingItem::sym_height(SymId id) const { return score()->engraving_font()->height(id, mag_s()); }

double EngravingItem::sym_width(SymId id) const { return score()->engraving_font()->width(id, mag_s()); }

double EngravingItem::sym_width(const SymIdList &symbols) const { return score()->engraving_font()->width(symbols, mag_s()); }

double EngravingItem::sym_advance(SymId id) const { return score()->engraving_font()->advance(id, mag_s()); }

RectF EngravingItem::sym_bbox(SymId id) const { return score()->engraving_font()->bbox(id, mag_s()); }

RectF EngravingItem::sym_bbox(const SymIdList &symbols) const { return score()->engraving_font()->bbox(symbols, mag_s()); }

Shape EngravingItem::sym_shape_with_cutouts(SymId id) const {
    if (is_dynamic()) {
        return to_dynamic(this)->sym_shape_with_cutouts_impl(id);
    }
    return sym_shape_with_cutouts_impl(id);
}

Shape EngravingItem::sym_shape_with_cutouts_impl(SymId id) const {
    Shape shape = score()->engraving_font()->shape_with_cutouts(id, mag_s());
    for (ShapeElement &element : shape.elements()) {
        element.set_item(this);
    }

    return shape;
}

PointF EngravingItem::sym_smufl_anchor(SymId sym_id, SmuflAnchorId anchor_id) const {
    return score()->engraving_font()->smufl_anchor(sym_id, anchor_id, mag_s());
}

bool EngravingItem::sym_is_valid(SymId id) const { return score()->engraving_font()->is_valid(id); }

bool EngravingItem::concert_pitch() const { return style().style_b(Sid::CONCERT_PITCH); }

void EngravingItem::trigger_layout() { GeometryDispatch::trigger_layout(*this); }

void EngravingItem::trigger_layout_impl() {
    if (ownership_parent()) {
        score()->set_layout(tick(), staff_idx(), this);
    }
}

//
//   *************************** CAUTION *******************************
//   This causes a layout of the entire score: extremely expensive and
//   likely unnecessary! Consider overriding triggerLayout() instead.

void EngravingItem::trigger_layout_all() {
    if (ownership_parent()) {
        score()->set_layout_all(staff_idx(), this);
    }
}

void EngravingItem::trigger_layout_to_end() {
    if (ownership_parent()) {
        score()->set_layout(tick(), score()->end_tick(), staff_idx(), staff_idx(), this);
    }
}

double EngravingItem::style_p(Sid idx) const { return style().style_absolute(idx); }

void EngravingItem::set_parentheses_mode(const ParenthesesMode &v, bool add_to_linked, bool generated) {
    before_write();
    if (is_note()) {
        to_note(this)->set_parentheses_mode_impl(v, add_to_linked, generated);
        return;
    }
    set_parentheses_mode_impl(v, add_to_linked, generated);
}

void EngravingItem::set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked, bool generated) {
    before_write();
    set_has_left_parenthesis(v & ParenthesesMode::LEFT, add_to_linked, generated);
    set_has_right_parenthesis(v & ParenthesesMode::RIGHT, add_to_linked, generated);
}

Parenthesis *EngravingItem::paren(const DirectionH &dir) const { return dir == DirectionH::LEFT ? left_paren() : right_paren(); }

Parenthesis *EngravingItem::layout_left_paren() const noexcept {
    if (LayoutReadBarrier::active()) return nullptr;
    if (const auto *store = score_ && Score::is_alive(score_) ? score_->layout_data_store() : nullptr) {
        return store->layout_left_paren(*this);
    }
    return nullptr;
}

Parenthesis *EngravingItem::layout_right_paren() const noexcept {
    if (LayoutReadBarrier::active()) return nullptr;
    if (const auto *store = score_ && Score::is_alive(score_) ? score_->layout_data_store() : nullptr) {
        return store->layout_right_paren(*this);
    }
    return nullptr;
}

bool EngravingItem::header() const {
    if (is_measure()) return to_measure(this)->header();
    if (is_segment()) return to_segment(this)->header();
    return flag(ElementFlag::HEADER);
}

bool EngravingItem::trailer() const {
    if (is_measure()) return to_measure(this)->trailer();
    if (is_segment()) return to_segment(this)->trailer();
    return flag(ElementFlag::TRAILER);
}

void EngravingItem::set_left_paren(Parenthesis *paren) {
    before_write();
    left_parenthesis_ = EngravingObject::dom_handle(paren);
}

void EngravingItem::set_right_paren(Parenthesis *paren) {
    before_write();
    right_parenthesis_ = EngravingObject::dom_handle(paren);
}

ParenthesesMode EngravingItem::parentheses_mode() const {
    ParenthesesMode p = ParenthesesMode::NONE;
    if (authored_left_paren()) {
        p |= ParenthesesMode::LEFT;
    }
    if (authored_right_paren()) {
        p |= ParenthesesMode::RIGHT;
    }

    return p;
}

void EngravingItem::set_has_left_parenthesis(bool v, bool add_to_linked, bool generated) {
    before_write();
    Parenthesis *lp = authored_left_paren();
    const bool has_generated_paren = lp && lp->generated();
    const bool has_user_paren = lp && !lp->generated();

    if (generated && v == has_generated_paren) {
        return;
    }

    if (!generated && v == has_user_paren) {
        return;
    }

    if (v) {
        if (!lp) {
            Parenthesis *paren = Factory::create_parenthesis(this);
            paren->set_track(track());
            paren->set_direction(DirectionH::LEFT);
            paren->set_generated(generated);
            if (!generated) paren->assign_new_eid();

            score()->add_element_linked(paren, add_to_linked);
        }
    } else {
        score()->remove_element_linked(lp, add_to_linked);
        LOIA_DEBUG_ASSERT(!authored_left_paren());
    }
}

void EngravingItem::set_has_right_parenthesis(bool v, bool add_to_linked, bool generated) {
    before_write();
    Parenthesis *rp = authored_right_paren();
    const bool has_generated_paren = rp && rp->generated();
    const bool has_user_paren = rp && !rp->generated();

    if (generated && v == has_generated_paren) {
        return;
    }

    if (!generated && v == has_user_paren) {
        return;
    }

    if (v) {
        if (!rp) {
            Parenthesis *paren = Factory::create_parenthesis(this);
            paren->set_track(track());
            paren->set_direction(DirectionH::RIGHT);
            paren->set_generated(generated);
            if (!generated) paren->assign_new_eid();

            score()->add_element_linked(paren, add_to_linked);
        }
    } else {
        score()->remove_element_linked(rp, add_to_linked);
        LOIA_DEBUG_ASSERT(!authored_right_paren());
    }
}

EngravingItem::BarBeat EngravingItem::barbeat() const {
    EngravingItem::BarBeat bar_beat = {0, 0, 0.0F};
    const EngravingItem *parent = this;
    while (parent && !parent->is_segment() && !parent->is_measure()) {
        parent = parent->layout_parent();
    }

    if (!parent) {
        return bar_beat;
    }

    int bar = 0;
    int displayed_bar = 0;
    int beat = 0;
    int ticks = 0;
    const Measure *measure = nullptr;

    const TimeSigMap *time_sig_map = score()->sigmap();
    int ticks_b = ticks_beat(time_sig_map->timesig(0).timesig().denominator());

    if (parent->is_segment()) {
        const Segment *segment = to_segment(parent);
        time_sig_map->tick_values(segment->tick().ticks(), &bar, &beat, &ticks);
        ticks_b = ticks_beat(time_sig_map->timesig(segment->tick().ticks()).timesig().denominator());
        measure = segment->find_measure();
        if (measure) {
            displayed_bar = measure->measure_number();
        }
    } else if (parent->is_measure()) {
        measure = to_measure(parent);
        bar = measure->measure_number();
        displayed_bar = bar;
        beat = -1;
        ticks = 0;
    }

    bar_beat = {bar + 1, displayed_bar + 1, beat + 1 + ticks / static_cast<float>(ticks_b)};
    return bar_beat;
}

template <typename Item>
static Item *linked_in_staff(Item *item, const Staff *staff) {
    if (!item->has_links()) return nullptr;
    for (auto *linked : item->link_list()) {
        if (to_engraving_item(linked)->staff() == staff) return to_engraving_item(linked);
    }
    return nullptr;
}

template <typename Item>
static Item *linked_in_score(Item *item, const Score *score) {
    if (item->is_staff()) return to_staff(item)->find_linked_in_score_impl(score);
    if (!score || !item->staff() || !item->has_links()) return nullptr;

    // System elements may be on different staves in linked scores.
    if (item->system_flag() && item->track() == 0) {
        for (auto *linked : item->link_list()) {
            if (linked != item && linked->score() == score) return to_engraving_item(linked);
        }
        return nullptr;
    }

    const Staff *staff = item->staff()->find_linked_in_score_impl(score);
    return staff ? linked_in_staff(item, staff) : nullptr;
}

EngravingItem *EngravingItem::find_linked_in_score(const Score *score) { return linked_in_score(this, score); }

const EngravingItem *EngravingItem::find_linked_in_score(const Score *score) const { return linked_in_score(this, score); }

EngravingItem *EngravingItem::find_linked_in_staff(const Staff *staff) { return linked_in_staff(this, staff); }

const EngravingItem *EngravingItem::find_linked_in_staff(const Staff *staff) const { return linked_in_staff(this, staff); }

void EngravingItem::set_visible(bool f) {
    before_write();
    MutationDispatch::set_visible(*this, f);
}

void EngravingItem::set_visible_impl(bool f) {
    before_write();
    set_flag(ElementFlag::INVISIBLE, !f);
    if (Parenthesis *lp = authored_left_paren()) {
        lp->set_visible(f);
    }
    if (Parenthesis *rp = authored_right_paren()) {
        rp->set_visible(f);
    }
}

bool EngravingItem::is_property_linked_to_master(Pid id) const {
    if (element_type_traits(type()).is_text_base) {
        return static_cast<const TextBase *>(this)->is_property_linked_to_master_impl(id);
    }
    return is_property_linked_to_master_impl(id);
}

bool EngravingItem::is_property_linked_to_master_impl(Pid id) const {
    if (property_group(id) == PropertyGroup::POSITION) {
        return is_position_linked_to_master();
    }

    if (property_group(id) == PropertyGroup::APPEARANCE) {
        return is_appearance_linked_to_master();
    }

    return true;
}

bool EngravingItem::is_unlinked_from_master() const {
    if (element_type_traits(type()).is_text_base) {
        return static_cast<const TextBase *>(this)->is_unlinked_from_master_impl();
    }
    return is_unlinked_from_master_impl();
}

bool EngravingItem::is_unlinked_from_master_impl() const {
    return !(get_property(Pid::POSITION_LINKED_TO_MASTER).to_bool() && get_property(Pid::APPEARANCE_LINKED_TO_MASTER).to_bool());
}

void EngravingItem::unlink_property_from_master(Pid id) {
    before_write();
    if (property_group(id) == PropertyGroup::POSITION) {
        mutate_property(this, Pid::POSITION_LINKED_TO_MASTER, false);
    } else if (property_group(id) == PropertyGroup::APPEARANCE) {
        mutate_property(this, Pid::APPEARANCE_LINKED_TO_MASTER, false);
    }
}

rendering::score::LayoutDataStore *EngravingItem::bound_layout_store() const noexcept {
    auto *store = score_ ? score_->layout_data_store() : nullptr;
    return store && store->find(*this) ? store : nullptr;
}

bool EngravingItem::has_layout_data() const { return bound_layout_store() != nullptr; }

bool EngravingItem::is_layout_data_current() const {
    const auto *store = bound_layout_store();
    return store && (!store->layout_state.dirty || store->is_layout_locked());
}

const EngravingItem::LayoutData *EngravingItem::ldata() const {
    LOIA_DEBUG_ASSERT(layout_read_barriers == 0 && "computed layout accessed from source editing or native export");
    if (const auto *store = score_ ? score_->layout_data_store() : nullptr) {
        if (const auto *data = store->find(*this)) return data;
    }
    return &rendering::score::empty_layout_data(type());
}

rendering::score::LayoutDataStore &EngravingItem::ensure_layout_store() const {
    LOIA_DEBUG_ASSERT(!is_tx_snapshot_active() && "tx snapshot copy must never allocate LayoutData");
    auto *store = score_->layout_data_store();
    if (!store) store = &score_->renderer()->layout_data_store(*score_);
    return *store;
}

EngravingItem::LayoutData *EngravingItem::mutldata() { return ensure_layout_store().mut_data(*this); }

EngravingItem *SnapNode::resolve_for_edit(Score &score) const {
    if (!item || item->score() != &score) return nullptr;
    return score.resolve(item->dom_handle<EngravingItem>());
}

ItemLayoutData *SnapNode::mut_layout_data() const { return item->ensure_layout_store().mut_data(*item); }

void EngravingItem::transfer_layout_data(Score *destination) {
    if (!score_ || score_ == destination || !Score::is_alive(score_)) return;
    if (auto *store = bound_layout_store()) {
        if (is_spanner()) store->retire_spanner_refs(*to_spanner(this));
        store->erase_payload(*this, is_spanner());
    } else if (auto *store = score_->layout_data_store()) {
        store->retire_destroyed_item(*this);
    }
}

bool EngravingItem::element_applies_to_track(const track_idx_t element_track, const track_idx_t ref_track,
                                             const VoiceAssignment voice_assignment, const Part *part) {
    if (voice_assignment == VoiceAssignment::CURRENT_VOICE_ONLY && element_track == ref_track) {
        return true;
    }

    if (voice_assignment == VoiceAssignment::ALL_VOICE_IN_STAFF && track2staff(element_track) == track2staff(ref_track)) {
        return true;
    }

    if (!part) {
        return false;
    }

    if (voice_assignment == VoiceAssignment::ALL_VOICE_IN_INSTRUMENT) {
        const TrackRange range = part->track_range();
        if (range.start_track <= ref_track && range.end_track - 1 >= ref_track) {
            return true;
        }
    }
    return false;
}

void ItemLayoutData::note_shape_written() noexcept {
    if (item_) {
        if (auto *store = item_->bound_layout_store()) store->note_shape_written();
    }
}

Shape &ItemLayoutData::mut_shape() {
    has_shape_ = true;
    note_shape_written();
    return shape_;
}

Shape &ItemLayoutData::reset_composite_shape() {
    auto &shape = mut_shape();
    shape.clear(Shape::Type::COMPOSITE);
    return shape;
}

void ItemLayoutData::set_shape(const Shape &sh) {
    shape_ = sh;
    has_shape_ = true;
    note_shape_written();
}

void ItemLayoutData::set_bbox(const RectF &r) {
    DO_ASSERT(!loia::is_nan(r.x()) && !loia::is_inf(r.x()));
    DO_ASSERT(!loia::is_nan(r.y()) && !loia::is_inf(r.y()));
    DO_ASSERT(!loia::is_nan(r.width()) && !loia::is_inf(r.width()));
    DO_ASSERT(!loia::is_nan(r.height()) && !loia::is_inf(r.height()));

    //DO_ASSERT(!isShapeComposite());
    shape_ = Shape(r, item_, Shape::Type::FIXED);
    has_shape_ = true;
    note_shape_written();
}

static TextLineBaseSegmentData *mutable_snap_segment(const SnapNode &node) noexcept {
    if (!node.item || !node.is_segment() || !node.item->is_text_line_base() || !node.item->has_layout_data()) {
        return nullptr;
    }
    auto &segs = static_cast<TextLineBase::LayoutData *>(node.mut_layout_data())->segments;
    return node.seg_idx < segs.size() ? &segs[node.seg_idx] : nullptr;
}

static const TextLineBaseSegmentData *const_snap_segment(const SnapNode &node) noexcept {
    if (!node.item || !node.is_segment() || !node.item->is_text_line_base() || !node.item->has_layout_data()) {
        return nullptr;
    }
    const auto &segs = static_cast<const TextLineBase *>(node.item)->ldata()->segments;
    return node.seg_idx < segs.size() ? &segs[node.seg_idx] : nullptr;
}

SnapNode snap_node_before(const SnapNode &node) {
    if (!node.item) {
        return {};
    }
    if (node.is_segment()) {
        const TextLineBaseSegmentData *seg = const_snap_segment(node);
        return seg ? seg->snapped_before : SnapNode{};
    }
    return node.item->has_layout_data() ? node.item->ldata()->snapped_before() : SnapNode{};
}

SnapNode snap_node_after(const SnapNode &node) {
    if (!node.item) {
        return {};
    }
    if (node.is_segment()) {
        const TextLineBaseSegmentData *seg = const_snap_segment(node);
        return seg ? seg->snapped_after : SnapNode{};
    }
    return node.item->has_layout_data() ? node.item->ldata()->snapped_after() : SnapNode{};
}

const System *snap_node_system(const SnapNode &node) {
    if (!node.item) {
        return nullptr;
    }
    if (node.is_segment()) {
        const TextLineBaseSegmentData *seg = const_snap_segment(node);
        return seg ? seg->system : nullptr;
    }
    return to_system(node.item->find_ancestor(ElementType::SYSTEM));
}

void set_snap_before_raw(SnapNode node, SnapNode value) {
    if (!node.item) {
        return;
    }
    if (node.is_segment()) {
        if (TextLineBaseSegmentData *seg = mutable_snap_segment(node)) {
            seg->snapped_before = value;
        }
        return;
    }
    if (value || node.item->has_layout_data()) {
        node.mut_layout_data()->set_snapped_before_raw(value);
    }
}

void set_snap_after_raw(SnapNode node, SnapNode value) {
    if (!node.item) {
        return;
    }
    if (node.is_segment()) {
        if (TextLineBaseSegmentData *seg = mutable_snap_segment(node)) {
            seg->snapped_after = value;
        }
        return;
    }
    if (value || node.item->has_layout_data()) {
        node.mut_layout_data()->set_snapped_after_raw(value);
    }
}

void clear_snap_peer_links(SnapNode self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept {
    if (SnapNode before = snapped_before) {
        snapped_before = {};
        if (before.item != self.item && before.item->has_layout_data()) {
            if (before.is_segment()) {
                if (TextLineBaseSegmentData *seg = mutable_snap_segment(before); seg && seg->snapped_after == self) {
                    seg->snapped_after = {};
                }
            } else if (before.mut_layout_data()->snapped_after() == self) {
                before.mut_layout_data()->set_snapped_after_raw({});
            }
        }
    }
    if (SnapNode after = snapped_after) {
        snapped_after = {};
        if (after.item != self.item && after.item->has_layout_data()) {
            if (after.is_segment()) {
                if (TextLineBaseSegmentData *seg = mutable_snap_segment(after); seg && seg->snapped_before == self) {
                    seg->snapped_before = {};
                }
            } else if (after.mut_layout_data()->snapped_before() == self) {
                after.mut_layout_data()->set_snapped_before_raw({});
            }
        }
    }
}

void remap_snap_peer_links(SnapNode old_self, SnapNode new_self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept {
    if (SnapNode before = snapped_before) {
        if (before.item != old_self.item && before.item->has_layout_data()) {
            if (before.is_segment()) {
                if (TextLineBaseSegmentData *seg = mutable_snap_segment(before); seg && seg->snapped_after == old_self) {
                    seg->snapped_after = new_self;
                }
            } else if (before.mut_layout_data()->snapped_after() == old_self) {
                before.mut_layout_data()->set_snapped_after_raw(new_self);
            }
        }
    }
    if (SnapNode after = snapped_after) {
        if (after.item != old_self.item && after.item->has_layout_data()) {
            if (after.is_segment()) {
                if (TextLineBaseSegmentData *seg = mutable_snap_segment(after); seg && seg->snapped_before == old_self) {
                    seg->snapped_before = new_self;
                }
            } else if (after.mut_layout_data()->snapped_before() == old_self) {
                after.mut_layout_data()->set_snapped_before_raw(new_self);
            }
        }
    }
}

void disconnect_snap_before(SnapNode node) {
    SnapNode before = snap_node_before(node);
    if (!before) {
        return;
    }
    set_snap_before_raw(node, {});
    if (snap_node_after(before) == node) {
        set_snap_after_raw(before, {});
    }
}

void disconnect_snap_after(SnapNode node) {
    SnapNode after = snap_node_after(node);
    if (!after) {
        return;
    }
    set_snap_after_raw(node, {});
    if (snap_node_before(after) == node) {
        set_snap_before_raw(after, {});
    }
}

void disconnect_snap_node(SnapNode node) {
    disconnect_snap_before(node);
    disconnect_snap_after(node);
}

void connect_snap_nodes(SnapNode before, SnapNode after) {
    IF_ASSERT_FAILED(before && after && before != after && snap_node_after(after) != before && snap_node_before(before) != after) {
        return;
    }
    disconnect_snap_after(before);
    disconnect_snap_before(after);
    set_snap_after_raw(before, after);
    set_snap_before_raw(after, before);
}

void ItemLayoutData::connect_snapped_before(SnapNode before) { connect_snap_nodes(before, SnapNode{item_}); }

void ItemLayoutData::disconnect_snapped_before() {
    SnapNode before = snapped_before();
    if (!before) {
        return;
    }
    SnapNode self{item_};
    set_snapped_before_raw({});
    if (snap_node_after(before) == self) {
        set_snap_after_raw(before, {});
    }
}

void ItemLayoutData::connect_snapped_after(SnapNode after) { connect_snap_nodes(SnapNode{item_}, after); }

void ItemLayoutData::disconnect_snapped_after() {
    SnapNode after = snapped_after();
    if (!after) {
        return;
    }
    SnapNode self{item_};
    set_snapped_after_raw({});
    if (snap_node_before(after) == self) {
        set_snap_before_raw(after, {});
    }
}

void scan_connected_snap_chain(SnapNode start, const System *system, loia::FnRef<void(SnapNode)> func) {
    func(start);

    loia::Vec<SnapNode> visited = loia::Vec<SnapNode>::of(start); // To break out of circular snap chains

    SnapNode cur = snap_node_before(start);
    while (cur && snap_node_system(cur) == system) {
        IF_ASSERT_FAILED(!engrave::base::contains(visited, cur)) { break; }
        visited.push_back(cur);
        func(cur);
        cur = snap_node_before(cur);
    }

    cur = snap_node_after(start);
    while (cur && snap_node_system(cur) == system) {
        IF_ASSERT_FAILED(!engrave::base::contains(visited, cur)) { break; }
        visited.push_back(cur);
        func(cur);
        cur = snap_node_after(cur);
    }
}

void EngravingItem::scan_connected_items_in_snapping_chain(const System *system, loia::FnRef<void(SnapNode)> func) const {
    scan_connected_snap_chain(SnapNode{this}, system, func);
}

RectF ItemLayoutData::bbox([[maybe_unused]] LdAccess mode) const {
    const Shape &sh = shape_;

    //! NOTE Temporary
    {
        static const RectF dummy_value;

        switch (item_ ? item_->type() : ElementType::INVALID) {
            case ElementType::NOTE:
            case ElementType::ORNAMENT: return !sh.elements().empty() ? sh.elements()[0] : dummy_value;
            default: break;
        }
    }

    return sh.bbox();
}

LdAccess ItemLayoutData::shape_access() const {
    if (item_) {
        switch (item_->type()) {
            // Composite producers already include their parentheses and children.
            case ElementType::CHORD:
            case ElementType::REST:
            case ElementType::MEASURE_REPEAT:
            case ElementType::MMREST:
            case ElementType::TUPLET: return LdAccess::CHECK;
            default: break;
        }
    }
    return LdAccess::MAYBE_NOTINITED;
}

Shape ItemLayoutData::shape([[maybe_unused]] LdAccess mode) const {
    const auto access = shape_access();
    if (access == LdAccess::CHECK) return shape_;

    Shape result = shape_;
    if (item_) {
        for (const auto *paren : loia::Array{item_->left_paren(), item_->right_paren()}) {
            if (paren && paren->add_to_skyline()) paren->append_shape(result, paren->pos());
        }
    }
    return result;
}

void ItemLayoutData::append_shape(Shape &dst, const PointF &offset) const { append_shape(dst, ShapeOffset{offset}); }

void ItemLayoutData::append_shape(Shape &dst, const ShapeOffset &offset) const {
    const auto access = shape_access();
    if (!offset.outer) {
        dst.add_translated(shape_, offset.position);
    } else {
        // Translate inner rectangles before outer ones to keep rounding identical to nested shapes.
        for (auto element : shape_.elements()) {
            for (auto step = &offset; step; step = step->outer) element.translate(step->position);
            dst.add(element);
        }
    }

    if (access != LdAccess::CHECK && item_) {
        for (const auto *paren : loia::Array{item_->left_paren(), item_->right_paren()}) {
            if (paren && paren->add_to_skyline()) paren->ldata()->append_shape(dst, ShapeOffset{paren->pos(), &offset});
        }
    }
}

bool ItemLayoutData::has_shape_parentheses() const { return item_ && (item_->left_paren() || item_->right_paren()); }

bool ItemLayoutData::intersects_shape_translated(const PointF &offset, const ItemLayoutData &other, const PointF &other_offset) const {
    if (has_shape_parentheses() || other.has_shape_parentheses()) {
        return shape().intersects_translated(offset, other.shape(), other_offset);
    }
    return shape_.intersects_translated(offset, other.shape_, other_offset);
}

#ifndef NDEBUG
void ItemLayoutData::do_set_pos_debug_hook([[maybe_unused]] double x, [[maybe_unused]] double y) {}

void ItemLayoutData::set_width_debug_hook([[maybe_unused]] double w) {}

#endif

void ItemLayoutData::dump(loia::String &out) const {
    out += "\n";
    if (!item_) {
        out += "unlaid layout data\n";
        return;
    }
    out += item_->type_name();
    out += " id: ";
    char eid_buf[EID::max_str_size];
    char *eid_end = item_->eid().to_chars(eid_buf, eid_buf + sizeof(eid_buf));
    out.append(eid_buf, static_cast<loia::usize>(eid_end - eid_buf));
    out += "\n";

    out += "skip: ";
    out += is_skip_draw_ ? "yes" : "no";
    out += "\n";
    out += "mag: ";
    engrave::base::detail::append_dump_number(out, mag_);
    out += "\n";

    out += "pos: ";
    if (has_pos_) {
        engrave::base::dump(pos_, out);
    } else {
        out += "no value";
    }
    out += "\n";

    out += "shape: ";
    if (has_shape_) {
        engrave::score::dump(shape_, out);
    } else {
        out += "no value";
    }
    out += "\n";

    sup_dump(out);
}

double EngravingItem::mag() const { return GeometryDispatch::mag(*this); }

double EngravingItem::mag_impl() const {
    if (!ldata()) {
        //LOGD() << "no layout data, will be returned default (1.0)";
        return 1.0;
    }
    return ldata()->mag();
}

double EngravingItem::base_line() const { return GeometryDispatch::base_line(*this); }

PointF EngravingItem::staff_offset() const {
    if (is_key_sig()) {
        return to_key_sig(this)->staff_offset_impl();
    }
    if (is_time_sig()) {
        return to_time_sig(this)->staff_offset_impl();
    }
    return staff_offset_impl();
}

PointF EngravingItem::staff_offset_impl() const {
    const StaffType *st = staff_type();
    const double y_offset = st ? st->yoffset().val() * spatium() : 0.0;
    return PointF(0.0, y_offset);
}
} // namespace engrave::score
