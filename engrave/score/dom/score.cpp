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
 Implementation of class Score (partial).
*/

using namespace engrave::base;
using namespace engrave::score;

namespace engrave::score {
namespace {
// Trivial flag outlives non-local static destruction so global Documents torn
// down at process exit never touch a destroyed registry set.
bool s_valid_scores_alive = false;

loia::HashSet<const Score *> &valid_scores_registry() {
    struct Guard {
        loia::HashSet<const Score *> scores;

        Guard() { s_valid_scores_alive = true; }

        ~Guard() { s_valid_scores_alive = false; }
    };

    static Guard registry;
    return registry.scores;
}
} // namespace

bool Score::is_alive(const Score *score) {
    if (!s_valid_scores_alive) {
        return false;
    }
    const auto &scores = valid_scores_registry();
    return scores.find(score) != scores.end();
}

template <typename PartsRange>
static void mark_instruments_as_primary(const PartsRange &parts) {

    loia::HashMap<loia::String /*instrumentId*/, int /*count*/> instrument_count;

    for (Part *part : parts) {
        Instrument *instrument = part->instrument();
        if (!instrument) {
            continue;
        }

        auto it = instrument_count.find(instrument->id());
        if (it == instrument_count.cend()) {
            it = instrument_count.insert(instrument_count.begin(), {instrument->id(), 0});
        }

        it->second++;

        bool is_primary = (it->second % 2 != 0);
        if (instrument->is_primary() == is_primary) continue;
        part->before_write();
        instrument->set_is_primary(is_primary);
    }
}

Score::Score(const EngravingServices &services, bool is_master, MasterScore *master)
    : EngravingObject(ElementType::SCORE, nullptr),
      owned_score_slots_(is_master ? loia::Optional<loia::Box<ScoreSlotTable>>(loia::make_box<ScoreSlotTable>()) : loia::nullopt),
      score_slots_(owned_score_slots_ ? owned_score_slots_->get() : (master ? master->score_slots_ : nullptr)),
      owned_dom_pool_(is_master ? loia::Optional<loia::Box<DomPoolStore>>(loia::make_box<DomPoolStore>(DomPoolKind::AuthoredPool)) :
                                  loia::nullopt),
      dom_pool_(owned_dom_pool_ ? owned_dom_pool_->get() : (master ? master->dom_pool() : nullptr)),
      owned_link_pool_(is_master ? loia::Optional<loia::Box<LinkGroupPool>>(loia::make_box<LinkGroupPool>(dom_pool_)) : loia::nullopt),
      link_pool_(owned_link_pool_ ? owned_link_pool_->get() : (master ? master->link_pool() : nullptr)), services_(services),
      is_master_(is_master), master_score_(master) {
    score_ = this;
    if (dom_pool_ && dom_pool_->recorder) dom_pool_->recorder->new_shells.insert(this);
    if (score_slots_) {
        score_slots_->store = dom_pool();
        dom_id_ = score_slots_->register_score(this);
    }
    valid_scores_registry().insert(this);

    engraving_font_ = engraving_fonts()->font_by_name("Leland");

    file_division_ = Constants::division;
    style_ = DefaultStyle::default_style();

    if (!dom_pool_) loia::panic("score requires an authored DOM pool");
    dummy_ = EngravingObject::dom_handle(dom_pool_->alloc<DummyParent>(this));

    update_padding_tables();
    renderer()->create_layout_data_store(*this);
}

void Score::bind_layout_data_store(rendering::score::LayoutDataStore *store) {
    layout_data_store_ = store;
    layout_dom_pool_ = store ? &store->dom_pool() : nullptr;
}

const loia::Vec<Page *> &Score::pages() const {
    static const loia::Vec<Page *> empty;
    return layout_data_store_ ? layout_data_store_->score_output().pages : empty;
}

loia::Vec<Page *> &Score::pages() {
    LOIA_DEBUG_ASSERT(layout_data_store_);
    return layout_data_store_->score_output().pages;
}

const loia::Vec<System *> &Score::systems() const {
    static const loia::Vec<System *> empty;
    return layout_data_store_ ? layout_data_store_->score_output().systems : empty;
}

loia::Vec<System *> &Score::systems() {
    LOIA_DEBUG_ASSERT(layout_data_store_);
    return layout_data_store_->score_output().systems;
}

Score::Score(MasterScore *parent, bool force_part_style /* = true */) : Score{parent->services(), false, parent} {
    valid_scores_registry().insert(this);

    if (DefaultStyle::default_style_for_parts()) {
        style_ = *DefaultStyle::default_style_for_parts();
    } else {
        // inherit most style settings from parent
        style_ = parent->style();

        static const Sid styles[] = {Sid::PAGE_WIDTH,
                                     Sid::PAGE_HEIGHT,
                                     Sid::PAGE_PRINTABLE_WIDTH,
                                     Sid::PAGE_EVEN_LEFT_MARGIN,
                                     Sid::PAGE_ODD_LEFT_MARGIN,
                                     Sid::PAGE_EVEN_TOP_MARGIN,
                                     Sid::PAGE_EVEN_BOTTOM_MARGIN,
                                     Sid::PAGE_ODD_TOP_MARGIN,
                                     Sid::PAGE_ODD_BOTTOM_MARGIN,
                                     Sid::PAGE_TWOSIDED,
                                     Sid::SPATIUM};
        // but borrow defaultStyle page layout settings
        for (auto i : styles) {
            style_.set(i, DefaultStyle::default_style().value(i));
        }
        // and force some style settings that just make sense for parts
        if (force_part_style) {
            mut_style().set(Sid::CONCERT_PITCH, false);
            mut_style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
            mut_style().set(Sid::DIVIDER_LEFT, false);
            mut_style().set(Sid::DIVIDER_RIGHT, false);
        }
    }
    // update style values
    style_.precompute_values();
    check_chord_list();
    synthesizer_state_ = parent->synthesizer_state_;
    msc_version_ = parent->msc_version_;
    update_padding_tables();
}

Score::Score(MasterScore *parent, const MStyle &s) : Score{parent} {
    valid_scores_registry().insert(this);
    style_ = s;
    update_padding_tables();
}

//   ~Score

Score::~Score() {
    // The register lives on the master score, which outlives an excerpt unless the
    // whole document is going away. An excerpt removed from the document must not
    // leave its id behind: a later allocation at the same address would inherit it.
    if (master_score_ && master_score_ != this && Score::is_alive(master_score_)) {
        master_score_->eid_register()->on_item_destroyed(this);
    }

    if (s_valid_scores_alive) {
        valid_scores_registry().erase(this);
    }

    if (layout_data_store_) renderer()->release_layout_data_store(*this);
    auto owned = measures_.take_all();
    engrave::base::delete_all(owned);

    spanner_.clear();

    system_locks_.clear();
    page_locks_.clear();

    loia::Vec<StaffId> owned_staves = loia::move(staves_);
    staves_.clear();
    for (StaffId id : owned_staves) {
        delete resolve(id);
    }

    loia::Vec<PartId> owned_parts = loia::move(parts_);
    parts_.clear();
    for (PartId id : owned_parts) {
        delete resolve(id);
    }

    loia::Vec<loia::Vec<BracketItemId>> owned_brackets = loia::move(brackets_);
    brackets_.clear();
    for (auto &bracket_list : owned_brackets) {
        for (BracketItemId id : bracket_list) {
            delete resolve(id);
        }
    }

    image_store().clear_unused();

    // last: everything that is deleted above may park children on it on its way out
    auto owned_dividers = loia::move(system_dividers_);
    system_dividers_.clear();
    for (const auto &[_, pair] : owned_dividers) {
        for (SystemDividerId id : pair) {
            delete resolve(id);
        }
    }

    DummyParent *d = resolve(dummy_);
    dummy_ = {};
    delete d;

    // Delete remaining objects directly owned by Score (e.g. spanners, beams) while
    // master_score_ is still valid so their destructors retire EIDs cleanly.
    while (!owned_children_.empty()) {
        const ObjectId child_id = owned_children_.back();
        owned_children_.pop_back();
        EngravingObject *child = resolve(child_id);
        if (!child) continue;
        if (master_score_ && Score::is_alive(master_score_)) {
            master_score_->eid_register()->on_item_destroyed(child);
        }
        delete child;
    }

    if (score_slots_) {
        score_slots_->unregister_score(dom_id_);
    }
    master_score_ = nullptr;
}

void Score::add_owned_child(EngravingObject *o) {
    IF_ASSERT_FAILED(o != this) { return; }
    LOIA_DEBUG_ASSERT(!o->is_layout_owned());
    LOIA_DEBUG_ASSERT(!o->dom_id().is_null());
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return owned_children_; }, owned_children_.size(), 0, 1);
    owned_children_.push_back(o->dom_handle());
}

void Score::remove_owned_child(ObjectId id) {
    for (loia::usize i = owned_children_.size(); i-- > 0;) {
        if (owned_children_[i] == id) {
            if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return owned_children_; }, i, 1, 0);
            owned_children_.erase(owned_children_.begin() + i);
            return;
        }
    }
}

//! A bracket is a rendering of its bracket item, rebuilt from it on every layout, so
//! one whose item is gone has nothing left to represent.
static void on_bracket_item_destruction(Score *score, const BracketItem *item) {
    for (System *system : score->systems()) {
        loia::Vec<System::BracketData> &brackets = system->brackets();
        for (auto it = brackets.begin(); it != brackets.end();) {
            if (it->bi == item) {
                it = brackets.erase(it);
            } else {
                ++it;
            }
        }
    }
}

//   Score::onElementDestruction
//    Ensure correct state of the score after destruction
//    of the element (e.g. remove invalid pointers etc.).

void Score::register_layout_copy(const EngravingItem &source, EngravingItem &display) {
    renderer()->layout_data_store(*this).register_layout_copy(source, display);
}

EngravingItem *Score::layout_copy(const EngravingItem &source) {
    return layout_data_store_ ? layout_data_store_->layout_copy(source) : nullptr;
}

const EngravingItem *Score::layout_copy(const EngravingItem &source) const {
    return layout_data_store_ ? layout_data_store_->layout_copy(source) : nullptr;
}

void Score::clear_layout_copies(const Measure &display) {
    if (layout_data_store_) layout_data_store_->clear_layout_copies(display);
}

void Score::on_element_destruction(EngravingItem *e) {
    Score *score = e->EngravingObject::score();

    if (!score) {
        return;
    }

    // The EID register lives on the master score, so unregister the item even when
    // its own score is being deleted (e.g. when an excerpt is removed), as long as
    // the master score, and with it the register, is still alive
    MasterScore *master_score = score->master_score();
    if (master_score && Score::is_alive(master_score)) {
        master_score->eid_register()->on_item_destroyed(e);
    }

    if (!Score::is_alive(score)) {
        // The score is already deleted
        return;
    }

    // Keys are only compared, never dereferenced. A removed source can outlive
    // its display copy until the next layout; neither may leave a stale mapping.
    if (auto *store = score->layout_data_store()) store->retire_layout_copy(*e);

    if (e->is_bracket_item()) {
        on_bracket_item_destruction(score, to_bracket_item(e));
    }

    if (!e->is_layout_owned()) score->cmd_state().changes.changed_objects.erase(e);
}

void Score::add_measure(MeasureBase *m, MeasureBase *pos) { measures_.insert_before(pos, m); }

//    update:
//      - measure ticks
//      - time signature map

/**
 This is needed after
      - inserting or removing a measure
      - changing the sigmap
      - after inserting/deleting time (changes the sigmap)
*/

void Score::update_ticks_and_time_sig_map(bool sync_mm_rests) {
    capture_hot_header();
    if (auto *tx = dom_pool_->recorder) {
        tx->field(*sigmap());
    }

    Fraction tick = Fraction(0, 1);
    Measure *fm = first_measure();
    if (!fm) {
        for (Staff *staff : staves()) staff->clear_time_sig();
        if (is_master()) sigmap()->clear();
        measures_.update_tick_index();
        need_update_ticks_and_time_sig_map_ = false;
        return;
    }

    for (Staff *staff : staves()) {
        staff->clear_time_sig();
    }

    if (is_master()) {
        sigmap()->clear();
        sigmap()->add(0, SigEvent(fm->ticks(), fm->timesig(), 0));
    }

    for (auto *mb : measure_bases_view()) {
        if (!mb->is_measure()) {
            mb->set_tick(tick);
            continue;
        }
        Measure *m = to_measure(mb);
        Fraction mtick = m->tick();
        Fraction diff = tick - mtick;
        Fraction measure_ticks = m->ticks();
        m->move_ticks(diff);
        if (sync_mm_rests && m->mm_rest()) {
            m->mm_rest()->move_ticks(diff);
        }

        rebuild_time_sig_map(m);

        tick += measure_ticks;
    }

    measures_.update_tick_index();
    need_update_ticks_and_time_sig_map_ = false;
}

///    updates the time signature map for a measure

void Score::rebuild_time_sig_map(Measure *measure) {
    if (auto *tx = dom_pool_->recorder) {
        tx->field(*sigmap());
    }
    for (Segment &segment : measure->segments()) {
        if (!segment.is_time_sig_type()) {
            continue;
        }
        for (loia::usize staff_idx = 0; staff_idx < staves_.size(); ++staff_idx) {
            TimeSig *ts = to_time_sig(segment.element(staff_idx * ::engrave::score::voices));
            if (ts) {
                staff(staff_idx)->add_time_sig(ts);
            }
        }
    }

    if (!is_master()) {
        return;
    }

    // create event if measure len and time signature are different
    // even if they are equivalent 4/4 vs 2/2
    // also check if nominal time signature has changed

    const Fraction m_ticks = measure->is_mm_rest() ?
                                 measure->mm_rest_first()->ticks() :
                                 measure->ticks(); // for time signature the underlying measure length matters for MM rests

    const Measure *pm = measure->prev_measure();
    // prevMeasure() doesn't return MM rest so we don't handle it here

    if (pm && (!m_ticks.identical(pm->ticks()) || !measure->timesig().identical(pm->timesig()))) {
        sigmap()->add(measure->tick().ticks(), SigEvent(m_ticks, measure->timesig(), measure->measure_number()));
    }
}

bool Score::read_only() const { return master_score_->read_only_; }

bool Score::dirty() const { return master_score()->source_revision() != master_score()->saved_revision(); }

void Score::invalidate_repeat_list() { master_score()->invalidate_repeat_list(); }

bool Score::is_open() const { return is_open_; }

void Score::set_is_open(bool open) {
    capture_header();
    is_open_ = open;
}

bool Score::check_has_measures() const {
    Page *page = pages().empty() ? 0 : pages().front();
    const loia::Vec<System *> *sl = page ? &page->systems() : 0;
    if (sl == 0 || sl->empty() || sl->front()->measures().empty()) {
        LOGD("first create measure, then repeat operation");
        return false;
    }
    return true;
}

// Style and edit operations must reach hidden source items even before first layout.
void Score::scan_source_items(loia::FnRef<void(EngravingItem *)> func) {
    loia::HashSet<EngravingItem *> seen;
    const auto visit = [&](auto &&self, EngravingItem *item) -> void {
        if (!item || !seen.insert(item).second) return;
        func(item);
        if (item->is_chord_rest()) self(self, to_chord_rest(item)->authored_beam());
        if (item->is_note()) for_each_note_owned_spanner(*to_note(item), [&](Spanner &span) { self(self, &span); });
        for_each_owned_item_child(*item, [&](EngravingItem *child) { self(self, child); });
    };
    for (auto *base : measure_bases_view()) visit(visit, base);
    for (auto *span : spanner_list()) visit(visit, span);
}

void Score::spatium_changed(double old_value, double new_value) {
    scan_source_items([&](EngravingItem *e) { e->spatium_changed(old_value, new_value); });
    for (Staff *staff : staves()) {
        staff->spatium_changed(old_value, new_value);
    }
    set_note_head_width(engraving_font()->width(SymId::NOTEHEAD_BLACK, new_value / style().default_spatium()));
    update_padding_tables();
}

//    must be called after every style change

void Score::style_changed_impl() {
    scan_source_items([](EngravingItem *item) {
        const bool generated = item->generated();
        item->style_changed();
        item->set_generated(generated);
    });
    for (Staff *staff : staves()) {
        for (int tick = 0; tick != -1; tick = staff->staff_type_range(Fraction::from_ticks(tick + 1)).second) {
            StaffType *st = staff->staff_type(Fraction::from_ticks(tick));
            if (!st) {
                continue;
            }
            st->style_changed();
        }
    }
    update_padding_tables();
    set_layout_all();
}

/**
 Add \a element to its parent.

 Several elements (clef, keysig, timesig) need special handling, as they may cause
 changes throughout the score.
*/

void Score::add_element(EngravingItem *element) {
    EngravingItem *parent = element->ownership_parent_item();
    element->trigger_layout();

    //      LOGD("Score(%p) EngravingItem(%p)(%s) parent %p(%s)",
    //         this, element, element->typeName(), parent, parent ? parent->typeName() : "");

    ElementType et = element->type();
    if (et == ElementType::MEASURE || (et == ElementType::HBOX && !(parent && parent->is_v_box())) || et == ElementType::VBOX ||
        et == ElementType::TBOX || et == ElementType::FBOX) {
        measures()->append(to_measure_base(element));
        element->trigger_layout();
        return;
    }

    if (et == ElementType::BEAM) { // a beam is not attached to its system
        parent = nullptr;
    }

    if (parent) {
        parent->add(element);
    }

    switch (et) {
        case ElementType::BEAM: {
            Beam *b = to_beam(element);
            for (ChordRest *cr : b->elements()) {
                cr->set_beam(b);
            }
            source_child_added(*this, b);
        } break;

        case ElementType::SLUR:
        case ElementType::HAMMER_ON_PULL_OFF:
            add_layout_flags(LayoutFlag::PLAY_EVENTS);
            // fall through

        case ElementType::VOLTA:
        case ElementType::TRILL:
        case ElementType::VIBRATO:
        case ElementType::PEDAL:
        case ElementType::TEXTLINE:
        case ElementType::HAIRPIN:
        case ElementType::LET_RING:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::PALM_MUTE:
        case ElementType::WHAMMY_BAR:
        case ElementType::RASGUEADO:
        case ElementType::HARMONIC_MARK:
        case ElementType::PICK_SCRAPE:
        case ElementType::PARTIAL_LYRICSLINE: {
            Spanner *spanner = to_spanner(element);
            add_spanner(spanner);
        } break;

        case ElementType::OTTAVA: {
            Ottava *o = to_ottava(element);
            add_spanner(o);
            o->staff()->update_ottava();
        } break;

        case ElementType::INSTRUMENT_CHANGE: {
            add_layout_flags(LayoutFlag::REBUILD_MIDI_MAPPING);
            cmd_state().instruments_changed = true;
        } break;

        case ElementType::CHORD: {
            // May need to reconnect slur when inserting new chord
            SpannerMap &smap = spanner_map();
            Fraction tick = element->tick();
            auto spanners = smap.find_overlapping(tick.ticks(), tick.ticks());
            for (auto interval : spanners) {
                Spanner *s = interval.value;
                if (s->track() != element->track() || !s->is_slur()) {
                    continue;
                }
                if (!s->start_element() && s->tick() == tick) {
                    s->set_start_element(element);
                }
                if (!s->end_element() && s->tick2() == tick) {
                    s->set_end_element(element);
                }
            }
            break;
        }
        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM:
            if (element->part()) {
                element->part()->update_harmony_channels(true);
            }
            break;
        case ElementType::GUITAR_BEND: {
            GuitarBend *bend = to_guitar_bend(element);
            if (bend->bend_type() == GuitarBendType::GRACE_NOTE_BEND || bend->bend_type() == GuitarBendType::PRE_BEND ||
                bend->bend_type() == GuitarBendType::PRE_DIVE) {
                Note *start_note = bend->start_note();
                Chord *start_chord = start_note ? start_note->chord() : nullptr;
                if (start_chord) {
                    start_chord->set_no_stem(true);
                    start_chord->set_beam_mode(BeamMode::NONE);
                }
            }
        }

        default: break;
    }

    if (element->is_text_base() && to_text_base(element)->has_parent_segment() &&
        to_segment(element->parent())->is_type(SegmentType::DURATION)) {
        MoveElementAnchors::check_measure_boundaries_and_move_if_need(element);
    }

    element->trigger_layout();
}

void Score::add_element_tracked(EngravingItem *element) {
    if (element->generated()) {
        add_element(element);
    } else {
        mutate_add_element(element);
    }
}

///   Remove \a element from its parent.
///   Several elements (clef, keysig, timesig) need special handling, as they may cause
///   changes throughout the score.

void Score::remove_element(EngravingItem *element) {
    EngravingItem *parent = element->ownership_parent_item();
    element->trigger_layout();

    // special for MEASURE, HBOX, VBOX
    // their parent is not static

    ElementType et = element->type();
    bool parent_is_v_box = parent && parent->is_v_box();

    if (et == ElementType::MEASURE || (et == ElementType::HBOX && !parent_is_v_box) || et == ElementType::VBOX || et == ElementType::TBOX ||
        et == ElementType::FBOX) {
        MeasureBase *mb = to_measure_base(element);
        measures()->remove(mb);

        System *system = mb->has_layout_data() ? mb->mutldata()->system : nullptr;
        if (!system) {
#ifndef NDEBUG
            // vertical boxes are not shown in continuous view so no system
            const bool no_system_mode = line_mode() && element->is_v_box_base();
            LOIA_DEBUG_ASSERT(no_system_mode || !is_open());
#endif
            return;
        }

        system->remove_measure(mb);

        // See also InsertRemoveMeasures::removeMeasures()
        if (element->is_box() && system->measures().empty()) {
            Page *page = system->page();
            if (page) {
                engrave::base::remove(page->systems(), system);
                system->set_page(nullptr);
            }

            engrave::base::remove(systems(), system);
            system->delete_later();

            if (page && page->systems().empty()) {
                // Remove this page, since it is now empty.
                // This involves renumbering and repositioning all subsequent pages.
                PointF pos = page->pos();
                auto ii = loia::find(pages().begin(), pages().end(), page);
                pages().erase(ii);
                page->delete_later();

                while (ii != pages().end()) {
                    page = *ii;
                    page->set_page_number(page->page_number() - 1);
                    PointF p = page->pos();
                    page->set_pos(pos);
                    pos = p;
                    ii++;
                }
            }
        }
        return;
    }

    if (et == ElementType::BEAM) { // a beam is not attached to its system
        parent = nullptr;
    }

    if (parent) {
        parent->remove(element);
    }

    switch (et) {
        case ElementType::BEAM:
            source_child_removed(*this, element);
            for (ChordRest *cr : to_beam(element)->elements()) {
                cr->set_beam(0);
            }
            break;

        case ElementType::SLUR:
        case ElementType::HAMMER_ON_PULL_OFF:
            add_layout_flags(LayoutFlag::PLAY_EVENTS);
            // fall through

        case ElementType::VOLTA:
        case ElementType::TRILL:
        case ElementType::VIBRATO:
        case ElementType::PEDAL:
        case ElementType::LET_RING:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::PALM_MUTE:
        case ElementType::PARTIAL_LYRICSLINE:
        case ElementType::WHAMMY_BAR:
        case ElementType::RASGUEADO:
        case ElementType::HARMONIC_MARK:
        case ElementType::PICK_SCRAPE:
        case ElementType::TEXTLINE:
        case ElementType::HAIRPIN: {
            Spanner *spanner = to_spanner(element);
            spanner->trigger_layout();
            remove_spanner(spanner);
        } break;

        case ElementType::OTTAVA: {
            Ottava *o = to_ottava(element);
            o->trigger_layout();
            remove_spanner(o);
            o->staff()->update_ottava();
        } break;

        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::MMREST: {
            ChordRest *cr = to_chord_rest(element);
            cr->detach_rendered_beam();
            if (cr->authored_beam()) cr->authored_beam()->remove(cr);
            for (Lyrics *lyr : cr->lyrics()) {
                lyr->remove_from_score();
            }
            // TODO: check for tuplet?
        } break;
        case ElementType::INSTRUMENT_CHANGE: {
            add_layout_flags(LayoutFlag::REBUILD_MIDI_MAPPING);
            cmd_state().instruments_changed = true;
        } break;

        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM:
            if (element->part()) {
                element->part()->update_harmony_channels(true, true);
            }
            break;

        default: break;
    }
}

void Score::remove_element_tracked(EngravingItem *element) {
    if (element->generated()) {
        remove_element(element);
        element->delete_later();
    } else {
        mutate_remove_element(element);
    }
}

Measure *Score::first_measure() { return measures_.view<Measure>().first(); }

const Measure *Score::first_measure() const { return measures_.view<const Measure>().first(); }

Measure *Score::first_measure_mm() {
    Measure *m = first_measure();
    if (m && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && m->has_mm_rest()) {
        return m->mm_rest();
    }
    return m;
}

const Measure *Score::first_measure_mm() const {
    const Measure *m = first_measure();
    if (m && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && m->has_mm_rest()) {
        return m->mm_rest();
    }
    return m;
}

MeasureBase *Score::measure(int idx) {
    if (idx < 0) return nullptr;
    return measures_.at(static_cast<loia::usize>(idx));
}

const MeasureBase *Score::measure(int idx) const {
    if (idx < 0) return nullptr;
    return measures_.at(static_cast<loia::usize>(idx));
}

//    Returns a measure containing chords and/or rests
//    by its index, skipping other MeasureBase descendants

Measure *Score::cr_measure(int idx) {
    if (idx < 0) return nullptr;
    for (auto *m : measures_.view<Measure>())
        if (idx-- == 0) return m;
    return nullptr;
}

const Measure *Score::cr_measure(int idx) const {
    if (idx < 0) return nullptr;
    for (const auto *m : measures_.view<const Measure>())
        if (idx-- == 0) return m;
    return nullptr;
}

Measure *Score::last_measure() { return measures_.view<Measure>().last(); }

const Measure *Score::last_measure() const { return measures_.view<const Measure>().last(); }

Measure *Score::last_measure_mm() {
    Measure *m = last_measure();
    return m ? m->covering_mm_rest_or_this() : nullptr;
}

const Measure *Score::last_measure_mm() const {
    const Measure *m = last_measure();
    return m ? m->covering_mm_rest_or_this() : nullptr;
}

Fraction Score::end_tick() const {
    const Measure *m = last_measure();
    return m ? m->end_tick() : Fraction(0, 1);
}

Segment *Score::first_segment(SegmentType seg_type) {
    Segment *seg;
    Measure *m = first_measure();
    if (!m) {
        seg = nullptr;
    } else {
        seg = m->first();
        if (seg && !(seg->segment_type() & seg_type)) {
            seg = seg->next1(seg_type);
        }
    }
    return seg;
}

const Segment *Score::first_segment(SegmentType seg_type) const {
    const Segment *seg;
    const Measure *m = first_measure();
    if (!m) {
        seg = nullptr;
    } else {
        seg = m->first();
        if (seg && !(seg->segment_type() & seg_type)) {
            seg = seg->next1(seg_type);
        }
    }
    return seg;
}

Segment *Score::last_segment() {
    Measure *m = last_measure();
    return m ? m->last() : nullptr;
}

const Segment *Score::last_segment() const {
    const Measure *m = last_measure();
    return m ? m->last() : nullptr;
}

double Score::utick2utime(int tick) const { return tempo_timeline(/*expandRepeats*/ true).utick2utime(tick); }

int Score::utime2utick(double utime) const { return tempo_timeline(/*expandRepeats*/ true).utime2utick(utime); }

const TempoTimeline &Score::tempo_timeline() const { return master_score()->tempo_timeline(); }

const TempoTimeline &Score::tempo_timeline(bool expand_repeats) const { return master_score()->tempo_timeline(expand_repeats); }

void Score::set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline) {
    master_score()->set_tempo_timeline_override(loia::move(timeline));
}

Text *Score::get_text(TextStyleType tid) {
    MeasureBase *m = first();
    if (m && m->is_v_box()) {
        for (EngravingItem *e : m->el()) {
            if (e->is_text() && to_text(e)->text_style_type() == tid) {
                return to_text(e);
            }
        }
    }
    return nullptr;
}

const Text *Score::get_text(TextStyleType tid) const {
    const MeasureBase *m = first();
    if (m && m->is_v_box()) {
        for (const EngravingItem *e : m->el()) {
            if (e->is_text() && to_text(e)->text_style_type() == tid) {
                return to_text(e);
            }
        }
    }
    return nullptr;
}

loia::String Score::meta_tag(const loia::String &s) const {
    if (engrave::base::contains(*meta_tags_, s)) {
        return meta_tags_->at(s);
    }

    return engrave::base::value(*master_score_->meta_tags_, s);
}

void Score::notify_meta_tags_changed() {
    record_layout_effect(layout_effect::unknown);
    if (is_master() && master_score_ && Score::is_alive(master_score_)) {
        for (Excerpt *excerpt : master_score_->excerpts()) {
            if (auto *ex_score = excerpt ? excerpt->excerpt_score() : nullptr) {
                ex_score->record_layout_effect(layout_effect::unknown);
            }
        }
    }
}

void Score::set_meta_tag(const loia::String &tag, const loia::String &val) {
    meta_tags().insert_or_assign(tag, val);
    notify_meta_tags_changed();
}

void Score::cmd_remove_part(Part *part) {
    if (!part) {
        return;
    }

    EditStaveSharing::handle_remove_part(part);

    staff_idx_t sidx = staff_idx(part);
    loia::usize n = part->nstaves();

    for (staff_idx_t i = 0; i < n; ++i) {
        cmd_remove_staff(sidx);
    }

    remove_part_tracked(part, engrave::base::index_of(parts_, EngravingObject::dom_handle(part)));

    if (!has_shared_parts()) {
        change_style_val(Sid::ENABLE_STAVE_SHARING, false);
    }
}

void Score::insert_part(Part *part, loia::usize target_part_idx) {
    if (!part) {
        return;
    }

    LOIA_DEBUG_ASSERT(!part->dom_id().is_null());
    part->set_score(this);
    assign_id_if_need(*part);

    const PartId part_id = EngravingObject::dom_handle(part);
    if (target_part_idx < parts_.size()) {
        if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return parts_; }, target_part_idx, 0, 1);
        parts_.insert(parts_.begin() + target_part_idx, part_id);
    } else {
        if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return parts_; }, parts_.size(), 0, 1);
        parts_.push_back(part_id);
    }

    source_child_added(*this, part);
    master_score()->rebuild_midi_mapping();
    set_instruments_changed(true);
    mark_instruments_as_primary(parts());
}

void Score::append_part(Part *part) {
    if (!part) {
        return;
    }

    LOIA_DEBUG_ASSERT(!part->dom_id().is_null());
    part->set_score(this);
    assign_id_if_need(*part);
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return parts_; }, parts_.size(), 0, 1);
    parts_.push_back(EngravingObject::dom_handle(part));
    source_child_added(*this, part);
    mark_instruments_as_primary(parts());
}

void Score::remove_part(Part *part) {
    part_idx_t index = engrave::base::index_of(parts_, EngravingObject::dom_handle(part));

    if (index == engrave::base::nidx) {
        for (loia::usize i = 0; i < parts_.size(); ++i) {
            if (resolve(parts_[i])->id() == part->id()) {
                index = i;
                break;
            }
        }
    }

    source_child_removed(*this, resolve(parts_[index]));
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return parts_; }, index, 1, 0);
    parts_.erase(parts_.begin() + index);
    mark_instruments_as_primary(parts());

    if (excerpt_) {
        for (Part *excerpt_part : excerpt_->parts()) {
            if (excerpt_part->id() != part->id()) {
                continue;
            }

            excerpt_->remove_part(excerpt_part);
            mark_instruments_as_primary(excerpt_->parts());
            break;
        }
    }

    master_score()->rebuild_midi_mapping();
    set_instruments_changed(true);
}

static void rebase_stave_sharing_tracks(Score &score, loia::usize old_staff_count, auto new_staff_index) {
    bool changed = false;
    const auto remap = [&](track_idx_t track) {
        const auto old_staff = track2staff(track);
        const auto new_staff = old_staff < old_staff_count ? new_staff_index(old_staff) : engrave::base::nidx;
        return new_staff == engrave::base::nidx ? engrave::base::nidx : staff2track(new_staff, track2voice(track));
    };
    for (auto *part : score.shared_parts()) {
        for (const auto &[tick, state] : part->authored_states()) {
            SharedTrackMap map;
            for (const auto &[origin, shared] : state.user_track_map) {
                const auto new_origin = remap(origin);
                const auto new_shared = remap(shared);
                if (new_origin != engrave::base::nidx && new_shared != engrave::base::nidx) map.emplace(new_origin, new_shared);
            }
            if (map == state.user_track_map) continue;

            // Keep the boundary so a deleted assignment cannot extend the preceding map.
            note_change(part);
            part->set_authored_state(tick, {loia::move(map), state.is_reset});
            changed = true;
        }
    }
    if (changed) score.set_layout_all();
}

void Score::insert_staff(Staff *staff, staff_idx_t ridx) {
    record_rhythm_write(*this);
    if (!staff || !staff->part()) {
        return;
    }

    LOIA_DEBUG_ASSERT(!staff->dom_id().is_null());
    assign_id_if_need(*staff);
    staff->part()->insert_staff(staff, ridx);

    staff_idx_t idx = staff_idx(staff->part()) + ridx;
    rebase_stave_sharing_tracks(*this, staves_.size(), [idx](staff_idx_t old) { return old + (old >= idx); });
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return staves_; }, idx, 0, 1);
    staves_.insert(staves_.begin() + idx, EngravingObject::dom_handle(staff));
    spanner_.change_staff_parts(idx, nstaves());
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return brackets_; }, idx, 0, 1);
    brackets_.insert(brackets_.begin() + idx, loia::Vec<BracketItemId>());
    for (staff_idx_t i = idx + 1; i < static_cast<staff_idx_t>(brackets_.size()); ++i) {
        for (BracketItemId bi_id : brackets_[i]) {
            if (BracketItem *bi = resolve(bi_id)) {
                bi->set_start_staff_idx(i);
            }
        }
    }

    for (auto i = staff->score()->spanner().begin(); i != staff->score()->spanner().end(); ++i) {
        Spanner *s = i->second;
        if (!move_down_when_adding_staves(s, idx)) {
            continue;
        }
        if (s->staff_idx() >= idx) {
            track_idx_t t = s->track() + ::engrave::score::voices;
            if (t >= ntracks()) {
                t = ntracks() - 1;
            }
            s->set_track(t);
            if (s->is_slur_tie()) {
                if (s->is_layout_data_current()) {
                    for (SlurTieSegmentData &ss : static_cast<SlurTie *>(s)->mutldata()->slur_segments) {
                        ss.track = t;
                    }
                }
            } else if (s->is_s_line()) {
                auto *line = static_cast<SLine *>(s);
                const loia::usize n = line->value_line_segment_count();
                for (loia::usize seg_i = 0; seg_i < n; ++seg_i) {
                    line->value_line_segment_at(seg_i)->track = t;
                }
            }
            if (s->track2() != engrave::base::nidx) {
                t = s->track2() + ::engrave::score::voices;
                s->set_track2(t < ntracks() ? t : s->track());
            }
        }
    }

    update_staves_number_for_systems();
}

void Score::append_staff(Staff *staff) {
    if (!staff || !staff->part()) {
        return;
    }

    LOIA_DEBUG_ASSERT(!staff->dom_id().is_null());
    assign_id_if_need(*staff);
    staff->part()->append_staff(staff);
    record_rhythm_write(*this);
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return staves_; }, staves_.size(), 0, 1);
    staves_.push_back(EngravingObject::dom_handle(staff));
    spanner_.change_staff_parts(nstaves() - 1, nstaves() - 1);
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return brackets_; }, brackets_.size(), 0, 1);
    brackets_.emplace_back();

    update_staves_number_for_systems();
}

void Score::assign_id_if_need(Staff &staff) const {
    if (staff.id() == ::engrave::score::invalid_id) {
        staff.set_id(new_staff_id());
    }
}

void Score::assign_id_if_need(Part &part) const {
    if (part.id() == ::engrave::score::invalid_id) {
        part.set_id(new_part_id());
    }
}

void Score::update_staves_number_for_systems() {
    for (System *system : systems()) {
        if (!system->first_measure()) {
            continue;
        }

        system->adjust_staves_number(nstaves());
    }
}

ID Score::new_staff_id() const {
    ID max_id = 0;

    for (const Staff *staff : score()->staves()) {
        max_id = loia::max(max_id, staff->id());
    }

    return max_id + 1;
}

ID Score::new_part_id() const {
    ID max_id = 0;

    for (const Part *part : score()->parts()) {
        max_id = loia::max(max_id, part->id());
    }

    return max_id + 1;
}

void Score::remove_staff(Staff *staff) {
    record_rhythm_write(*this);
    staff_idx_t idx = staff->idx();
    rebase_stave_sharing_tracks(*this, staves_.size(),
                                [idx](staff_idx_t old) { return old == idx ? engrave::base::nidx : old - (old > idx); });
    for (auto i = staff->score()->spanner().begin(); i != staff->score()->spanner().end(); ++i) {
        Spanner *s = i->second;
        if (s->staff_idx() > idx) {
            track_idx_t t = s->track() >= ::engrave::score::voices ? s->track() - ::engrave::score::voices : 0;
            s->set_track(t);
            if (s->is_slur_tie()) {
                if (s->is_layout_data_current()) {
                    for (SlurTieSegmentData &ss : static_cast<SlurTie *>(s)->mutldata()->slur_segments) {
                        ss.track = t;
                    }
                }
            } else if (s->is_s_line()) {
                auto *line = static_cast<SLine *>(s);
                const loia::usize n = line->value_line_segment_count();
                for (loia::usize seg_i = 0; seg_i < n; ++seg_i) {
                    line->value_line_segment_at(seg_i)->track = t;
                }
            }
            if (s->track2() != engrave::base::nidx) {
                t = s->track2() - ::engrave::score::voices;
                s->set_track2((t != engrave::base::nidx) ? t : s->track());
            }
        }
    }

    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return staves_; }, idx, 1, 0);
    engrave::base::remove(staves_, EngravingObject::dom_handle(staff));
    spanner_.change_staff_parts(idx, nstaves());

    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return brackets_; }, idx, 1, 0);
    loia::Vec<BracketItemId> removed_brackets = loia::move(brackets_[idx]);
    brackets_.erase(brackets_.begin() + idx);
    for (BracketItemId bi_id : removed_brackets) {
        delete resolve(bi_id);
    }
    for (staff_idx_t i = idx; i < static_cast<staff_idx_t>(brackets_.size()); ++i) {
        for (BracketItemId bi_id : brackets_[i]) {
            if (BracketItem *bi = resolve(bi_id)) {
                bi->set_start_staff_idx(i);
            }
        }
    }
    staff->part()->remove_staff(staff);

    if (staff->is_system_object_staff()) remove_system_object_staff(staff);

    update_staves_number_for_systems();
}

void Score::adjust_key_sigs(track_idx_t sidx, track_idx_t eidx, KeyList km) {
    for (track_idx_t staff_idx = sidx; staff_idx < eidx; ++staff_idx) {
        Staff *staff = resolve(staves_[staff_idx]);
        for (auto i = km.begin(); i != km.end(); ++i) {
            Fraction tick = Fraction::from_ticks(i->first);
            Measure *measure = tick2measure(tick);
            if (!measure) {
                continue;
            }
            if (staff->is_drum_staff(tick)) {
                continue;
            }
            KeySigEvent key = i->second;
            Interval v = staff->part()->instrument(tick)->transpose();
            if (!v.is_zero() && !style().style_b(Sid::CONCERT_PITCH) && !key.is_atonal()) {
                v.flip();
                key.set_key(Transpose::transpose_key(key.concert_key(), v, staff->part()->prefer_sharp_flat()));
            }
            staff->set_key(tick, key);

            Segment *s = measure->get_segment(SegmentType::KEY_SIG, tick);
            KeySig *keysig = Factory::create_key_sig(s);
            keysig->set_track(staff_idx * ::engrave::score::voices);
            keysig->set_key_sig_event(key);
            add_element_tracked(keysig);
        }
    }
}

//      This is taken from MuseScore::editInstrList()

KeyList Score::key_list() const {
    // find the keylist of the first pitched staff
    KeyList tmp_keymap;
    const Staff *first_staff = nullptr;
    bool is_first_staff = true;
    for (const Staff *s : master_score()->staves()) {
        if (!s->is_drum_staff(Fraction(0, 1))) {
            const KeyList *km = s->key_list();
            if (is_first_staff) {
                is_first_staff = false;
                tmp_keymap.insert(km->begin(), km->end());
                first_staff = s;
                continue;
            }

            // in terms of ticks, tmpKeymap = intersection(tmpKeymap, km)
            // note that if every single staff has a custom local keysig on this tick,
            // we will just copy the one from the top staff.
            auto curr_key = km->begin();
            KeyList kl;
            for (auto key : tmp_keymap) {
                if (key.first < (*curr_key).first) {
                    continue;
                }
                while ((*curr_key).first < key.first && curr_key != km->end()) {
                    curr_key++;
                }
                if (curr_key == km->end()) {
                    break;
                }
                if (key.first == (*curr_key).first) {
                    // there is a matching key sig on this staff
                    ++curr_key;
                    kl.insert(key);
                    if (curr_key == km->end()) {
                        break;
                    }
                }
            }
            tmp_keymap.clear();
            tmp_keymap.insert(kl.begin(), kl.end());
        }
    }
    Key normalized_c = Key::C;
    bool need_normalize = first_staff && !master_score()->style().style_b(Sid::CONCERT_PITCH) &&
                          (first_staff->part()->instrument()->transpose().chromatic || first_staff->part()->instruments().size() > 1);
    // normalize the keyevents to concert pitch if necessary
    KeyList nkl;
    for (auto key : tmp_keymap) {
        if (first_staff && !key.second.for_instrument_change()) {
            if (need_normalize) {
                Key c_key = key.second.concert_key();
                key.second.set_key(c_key);
            }
            nkl.insert(key);
        }
    }
    if (first_staff && !master_score()->style().style_b(Sid::CONCERT_PITCH) &&
        (first_staff->part()->instrument()->transpose().chromatic || first_staff->part()->instruments().size() > 1)) {
        int interval = first_staff->part()->instrument()->transpose().chromatic;
        normalized_c = Transpose::transpose_key(normalized_c, interval);
    }

    // create initial keyevent for transposing instrument if necessary
    auto i = nkl.begin();
    if (i == nkl.end() || i->first != 0) {
        nkl[0].set_concert_key(normalized_c);
    }

    return nkl;
}

void Score::cmd_remove_staff(staff_idx_t staff_idx) {
    Staff *s = staff(staff_idx);
    EditStaffBrackets::adjust_brackets_del(this, staff_idx, staff_idx + 1);

    remove_staff_tracked(s);
}

void Score::sort_system_objects(loia::Vec<staff_idx_t> &dst) {
    {
        for (auto i = system_object_staves_.size(); i-- > 0;) {
            if (resolve(system_object_staves_[i])) continue;
            if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return system_object_staves_; }, i, 1, 0);
            system_object_staves_.erase(system_object_staves_.begin() + i);
        }
    }

    loia::Vec<staff_idx_t> move_to;
    for (const StaffId staff_id : system_object_staves_) {
        const Staff *staff = resolve(staff_id);
        staff_idx_t old_staff_idx = staff->idx();
        staff_idx_t new_staff_ifx = old_staff_idx < dst.size() ? dst[old_staff_idx] : engrave::base::nidx;

        if (engrave::base::contains(move_to, new_staff_ifx)) {
            new_staff_ifx = engrave::base::nidx;
        }

        move_to.push_back(new_staff_ifx);
    }

    for (staff_idx_t i = 0; i < system_object_staves_.size(); i++) {
        const Staff *sys_staff = resolve(system_object_staves_[i]);
        const staff_idx_t sys_staff_idx = sys_staff->idx();
        if (move_to[i] == sys_staff_idx) {
            // this sysobj staff doesn't move
            continue;
        } else {
            // move all system objects from systemObjectStaves[i] to _staves[moveTo[i]]
            for (auto *mb : measure_bases_view()) {
                if (!mb->is_measure()) {
                    continue;
                }

                Measure *m = to_measure(mb);
                for (EngravingItem *e : m->el().to_vec()) {
                    if ((e->is_jump() || e->is_marker()) && e->is_linked() && e->track() == staff2track(sys_staff_idx)) {
                        if (move_to[i] == engrave::base::nidx) {
                            // delete this clone
                            m->remove(e);
                            e->unlink();
                            delete e;
                        } else {
                            e->set_track(staff2track(staff(move_to[i])->idx()));
                        }
                    }
                }

                for (auto *s : m->segments_view()) {
                    if (s->is_chord_rest() || !s->annotations().empty()) {
                        const auto annotations = s->annotations().to_vec(); // make a copy since we alter the list
                        for (EngravingItem *e : annotations) {
                            if (e->is_rehearsal_mark() || e->is_system_text() || e->is_triplet_feel() || e->is_tempo_text() ||
                                is_system_text_line(e)) {
                                if (e->track() == staff2track(sys_staff_idx) && e->is_linked()) {
                                    if (move_to[i] == engrave::base::nidx) {
                                        s->remove_annotation(e);
                                        e->unlink();
                                        delete e;
                                    } else {
                                        e->set_track(staff2track(staff(move_to[i])->idx()));
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // update systemObjectStaves with the correct staff
            if (move_to[i] == engrave::base::nidx) {
                if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return system_object_staves_; }, i, 1, 0);
                system_object_staves_.erase(system_object_staves_.begin() + i);
                move_to.erase(move_to.begin() + i);
            } else {
                if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return system_object_staves_; }, i, 1, 1);
                system_object_staves_[i] = staves_[move_to[i]];
            }
        }
    }
}

void Score::sort_staves(loia::Vec<staff_idx_t> &dst) {
    if (auto *tx = dom_pool_->recorder) {
        tx->before_splice([this]() -> auto & { return staves_; }, 0, staves_.size(), dst.size());
        tx->before_splice([this]() -> auto & { return parts_; }, 0, parts_.size(), 0);
    }
    record_rhythm_write(*this);
    touch_source_subtree(*this);
    sort_system_objects(dst);
    layout_data_store_->clear();
    loia::Vec<staff_idx_t> new_staff_indices = loia::Vec<staff_idx_t>::filled(staves_.size(), engrave::base::nidx);
    for (staff_idx_t idx = 0; idx < dst.size(); ++idx) new_staff_indices[dst[idx]] = idx;
    rebase_stave_sharing_tracks(*this, staves_.size(), [&](staff_idx_t old) { return new_staff_indices[old]; });
    parts_.clear();
    Part *cur_part = nullptr;
    loia::Vec<StaffId> dl;
    for (staff_idx_t idx : dst) {
        StaffId staff_id = staves_[idx];
        Staff *st = resolve(staff_id);
        if (st->part() != cur_part) {
            cur_part = st->part();
            cur_part->clear_staves();
            if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return parts_; }, parts_.size(), 0, 1);
            parts_.push_back(EngravingObject::dom_handle(cur_part));
        }
        cur_part->append_staff(st);
        dl.push_back(staff_id);
    }
    staves_.clear();
    for (auto id : dl) staves_.push_back(id);

    for (auto *m : measures_view()) {
        m->sort_staves(dst);
        if (m->has_mm_rest()) {
            m->mm_rest()->sort_staves(dst);
        }
    }
    for (auto i : spanner_.map()) {
        Spanner *sp = i.second;
        voice_idx_t voice = sp->voice();
        staff_idx_t staff_idx = sp->staff_idx();
        staff_idx_t idx = engrave::base::index_of(dst, staff_idx);
        if (idx != engrave::base::nidx && !sp->is_top_system_object()) {
            sp->set_track(idx * ::engrave::score::voices + voice);
            if (sp->track2() != engrave::base::nidx) {
                sp->set_track2(idx * ::engrave::score::voices + (sp->track2() % ::engrave::score::voices)); // at least keep the voice...
            }
        }
    }
    spanner_.change_staff_parts(0, nstaves());
    set_layout_all();
    mark_instruments_as_primary(parts());
}

void Score::cmd_concert_pitch_changed(bool flag) {
    if (flag == style().style_b(Sid::CONCERT_PITCH)) {
        return;
    }

    change_style_val(Sid::CONCERT_PITCH, flag); // change style flag

    for (Staff *staff : staves()) {
        if (staff->staff_type(Fraction(0, 1))->group() == StaffGroup::PERCUSSION) { // TODO
            continue;
        }
        // if this staff has no transposition, and no instrument changes, we can skip it
        Interval interval = staff->part()->instrument()->transpose(); //tick?
        if (interval.is_zero() && staff->part()->instruments().size() == 1) {
            continue;
        }
        if (!flag) {
            interval.flip();
        }

        staff_idx_t staff_idx = staff->idx();
        track_idx_t start_track = staff_idx * ::engrave::score::voices;
        track_idx_t end_track = start_track + ::engrave::score::voices;

        Transpose::transpose_keys(this, staff_idx, staff_idx + 1, Fraction(0, 1), last_segment()->tick(), !flag);

        for (Segment *segment = first_segment(SegmentType::CHORD_REST); segment; segment = segment->next1(SegmentType::CHORD_REST)) {
            interval = staff->transpose(segment->tick());
            if (!flag) {
                interval.flip();
            }
            for (EngravingItem *e : segment->annotations()) {
                if (!e->is_harmony() || (e->track() < start_track) || (e->track() >= end_track)) {
                    continue;
                }
                Harmony *h = to_harmony(e);
                for (EngravingObject *se : h->link_list()) {
                    // don't transpose all links
                    // just ones resulting from mmrests
                    Harmony *he = to_harmony(se); // toHarmony() does not work as e is an ScoreElement
                    if (he->staff() == h->staff()) {
                        Transpose::transpose_harmony(he, interval);
                    }
                }
                //realized harmony should be invalid after a transpose command
                LOIA_DEBUG_ASSERT(!h->realized_harmony().valid());
            }
        }
    }
}

ScoreOrder Score::score_order() const {
    ScoreOrder order = score_order_ ? **score_order_ : ScoreOrder{};
    order.customized = !order.is_score_order(this);
    return order;
}

void Score::set_score_order(ScoreOrder order) {
    if (auto *tx = dom_pool_->recorder) {
        struct OrderBefore {
            Score &score;
            decltype(score_order_) old;

            explicit OrderBefore(Score &s) : score(s), old(loia::move(s.score_order_)) {}

            void restore() noexcept { score.score_order_ = loia::move(old); }
        };

        tx->save<OrderBefore>({TxTable::HEADER, &score_order_}, *this);
    }
    score_order_ = loia::make_box<ScoreOrder>(loia::move(order));
}

void Score::update_braces_and_barlines(Part *part, loia::usize new_index) {
    bool no_braces_found = true;
    for (loia::usize index_in_part = 0; index_in_part < part->nstaves(); ++index_in_part) {
        loia::usize index_in_score = part->staves()[index_in_part]->idx();
        for (BracketItem *bi : brackets(index_in_score)) {
            no_braces_found = false;
            if (bi->bracket_type() == BracketType::BRACE) {
                if ((index_in_part <= new_index) && (new_index <= (bi->bracket_span()))) {
                    bi->change_property(Pid::BRACKET_SPAN, static_cast<int>(bi->bracket_span() + 1));
                }
            }
        }
    }

    auto update_bracket_span = [this, part](loia::usize mod_index, loia::usize ref_index) {
        Staff *mod_staff = staff(part->staves()[mod_index]->idx());
        Staff *ref_staff = staff(part->staves()[ref_index]->idx());
        mod_staff->change_property(Pid::STAFF_BARLINE_SPAN, ref_staff->get_property(Pid::STAFF_BARLINE_SPAN));
    };

    if (new_index >= 2) {
        update_bracket_span(new_index - 1, new_index - 2);
    }

    if (part->nstaves() == 2) {
        const InstrumentTemplate *tp = search_template(part->instrument_id());
        if (tp) {
            const bool first_staff_bar_line_span = tp->barline_span[0];
            if (first_staff_bar_line_span) {
                staff(part->staff(0)->idx())->change_property(Pid::STAFF_BARLINE_SPAN, first_staff_bar_line_span);
            }
            if (no_braces_found && (tp->bracket[0] != BracketType::NO_BRACKET)) {
                EditStaffBrackets::add_bracket_tracked(this, part->staves()[0], 0, tp->bracket[0], part->nstaves());
            }
        }
    } else {
        update_bracket_span(new_index, new_index - 1);
    }
}

void Score::set_brackets_and_barlines() { score_order().set_brackets_and_barlines(this); }

///  Reconstructs brackets and barlines based on how they
///  are in the masterScore. Must be called after creating
///  an excerpt or adding new parts to it.

void Score::remap_brackets_and_barlines() {
    if (is_master()) {
        return;
    }

    // Remove all brackets
    for (Staff *staff : staves()) {
        for (BracketItem *bracket : brackets(staff->idx())) {
            bracket->set_bracket_type(BracketType::NO_BRACKET);
        }
    }
    // Remap all brackets from masterScore
    Score *master = master_score();
    for (staff_idx_t master_staff_idx = 0; master_staff_idx < master->nstaves(); ++master_staff_idx) {
        Staff *master_staff = master->staff(master_staff_idx);
        const auto staff_brackets = master->brackets(master_staff_idx);

        for (loia::usize bracket_idx = 0; bracket_idx < staff_brackets.size(); ++bracket_idx) {
            BracketItem *bracket = staff_brackets[bracket_idx];
            Staff *first_bracketed = nullptr;
            int span = 0;

            // There is no guarantee that bracket->bracketSpan() is correctly bounded,
            // so masterStaffIdx + bracket->bracketSpan() might be > master->nstaves(),
            // in which case masterStaff below will become null.
            loia::usize end_spanned_master_staff_idx = loia::min(master_staff_idx + bracket->bracket_span(), master->nstaves());

            for (staff_idx_t spanned_master_st_idx = master_staff_idx; spanned_master_st_idx < end_spanned_master_staff_idx;
                 ++spanned_master_st_idx) {
                master_staff = master->staff(spanned_master_st_idx);
                IF_ASSERT_FAILED(master_staff) { continue; }

                Staff *linked_staff = to_staff(master_staff->find_linked_in_score(this));
                if (!linked_staff) {
                    continue;
                }

                if (!first_bracketed) {
                    first_bracketed = linked_staff;
                }

                ++span;
            }

            if (first_bracketed && span > 1) {
                EditStaffBrackets::set_bracket_type(this, first_bracketed->idx(), bracket_idx, bracket->bracket_type());
                EditStaffBrackets::set_bracket_span(this, first_bracketed->idx(), bracket_idx, span);
            }
        }
    }

    // Remap all barline spans from masterScore
    for (Staff *staff : staves()) {
        Staff *master_staff = to_staff(staff->find_linked_in_score(master_score()));
        if (!master_staff || !master_staff->bar_line_span()) {
            continue;
        }
        // Look in the masterScore for all the staves spanned by a common barline.
        // If at least one of them is also in this score, then connect it through.
        bool extend_barline = false;
        bool span = master_staff->bar_line_span();
        while (!extend_barline && span && master_staff->idx() + 1 < master->nstaves()) {
            master_staff = master_score()->staff(master_staff->idx() + 1);
            span = master_staff->bar_line_span();
            if (master_staff->find_linked_in_score(this)) {
                extend_barline = true;
                break;
            }
        }
        if (extend_barline) {
            staff->set_bar_line_span(true);
        }
    }
}

void Score::add_lyrics(const Fraction &tick, staff_idx_t staff_idx, const loia::String &txt) {
    if (engrave::base::text_ops::trim_unicode(txt).empty()) {
        return;
    }
    Measure *measure = tick2measure(tick);
    Segment *seg = measure->find_segment(SegmentType::CHORD_REST, tick);
    if (seg == 0) {
        LOGD("no segment found for lyrics<%s> at tick %d", txt.c_str(), tick.ticks());
        return;
    }

    bool lyrics_added = false;
    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
        track_idx_t track = staff_idx * ::engrave::score::voices + voice;
        ChordRest *cr = to_chord_rest(seg->element(track));
        if (cr) {
            Lyrics *l = Factory::create_lyrics(cr);
            l->set_plain_text(txt);
            l->set_track(track);
            cr->add(l);
            lyrics_added = true;
            break;
        }
    }
    if (!lyrics_added) {
        LOGD("no chord/rest for lyrics<%s> at tick %d, staff %zu", txt.c_str(), tick.ticks(), staff_idx);
    }
}

BeatsPerSecond Score::tempo(const Fraction &tick) const { return tempo_timeline(/*expandRepeats*/ false).tempo(tick.ticks()); }

BeatsPerSecond Score::multiplied_tempo(const Fraction &tick) const {
    const TempoTimeline &timeline = tempo_timeline(/*expandRepeats*/ false);
    return timeline.tempo(tick.ticks()) * timeline.tempo_multiplier();
}

BeatsPerSecond Score::multiplied_tempo_at_utick(int utick) const {
    // utick is only truly expanded when repeats are expanded; otherwise it's a plain tick
    const TempoTimeline &timeline = tempo_timeline();
    return timeline.tempo(utick) * timeline.tempo_multiplier();
}

//    return a list of scores containing the root score
//    and all part scores (if there are any)

ScoreListView Score::score_list_view() {
    auto *root = master_score();
    return {root, {root->excerpts().data(), root->excerpts().size()}};
}

loia::Vec<Score *> Score::score_list() {
    loia::Vec<Score *> scores;
    MasterScore *root = master_score();
    scores.reserve(1 + root->excerpts().size());
    scores.push_back(root);
    for (Excerpt *ex : root->excerpts()) {
        if (ex->excerpt_score()) {
            scores.push_back(ex->excerpt_score());
        }
    }
    return scores;
}

loia::Vec<const Score *> Score::score_list() const {
    loia::Vec<const Score *> scores;
    const MasterScore *root = master_score();
    scores.reserve(1 + root->excerpts().size());
    scores.push_back(root);
    for (const Excerpt *ex : root->excerpts()) {
        if (ex->excerpt_score()) {
            scores.push_back(ex->excerpt_score());
        }
    }
    return scores;
}

void Score::append_part(const InstrumentTemplate *t) {
    Part *part = Factory::create_part(this);
    part->init_from_instr_template(t);
    for (staff_idx_t i = 0; i < t->staff_count; ++i) {
        Staff *staff = Factory::create_staff(part);
        StaffType *stt = staff->staff_type(Fraction(0, 1));
        insert_staff_tracked(staff, i);
        staff->init(t, stt, int(i));
    }
    insert_part_tracked(part, parts_.size());
    master_score()->rebuild_midi_mapping();
}

void Score::append_measures(int n) {
    InsertMeasureOptions options;
    options.create_measure_rests = false;

    for (int i = 0; i < n; ++i) {
        loia::ignore = insert_measure(ElementType::MEASURE, nullptr, options);
    }
}

void Score::add_spanner(Spanner *s, bool compute_start_end) {
    spanner_.add_spanner(s);
    source_child_added(*this, s);
    s->added();
    if (compute_start_end) {
        s->compute_start_element();
        s->compute_end_element();
    }
}

loia::Vec<Spanner *> Score::spanner_list() {
    loia::Vec<Spanner *> result;
    const auto spanner_map = spanner_.map();
    result.reserve(spanner_map.size());
    for (auto it = spanner_map.begin(); it != spanner_map.end(); ++it) {
        result.push_back(it->second);
    }
    return result;
}

loia::Vec<const Spanner *> Score::spanner_list() const {
    loia::Vec<const Spanner *> result;
    const auto spanner_map = spanner_.map();
    result.reserve(spanner_map.size());
    for (auto it = spanner_map.begin(); it != spanner_map.end(); ++it) {
        result.push_back(it->second);
    }
    return result;
}

void Score::remove_spanner(Spanner *s) {
    source_child_removed(*this, s);
    spanner_.remove_spanner(s);
    s->removed();

    EngravingItem *start_element = s->start_element();
    Chord *start_chord = start_element && start_element->is_chord() ? to_chord(start_element) : nullptr;
    if (start_chord) {
        start_chord->remove_starting_spanner(s);
    }

    EngravingItem *end_element = s->end_element();
    Chord *end_chord = end_element && end_element->is_chord() ? to_chord(end_element) : nullptr;
    if (end_chord) {
        end_chord->remove_ending_spanner(s);
    }
}

//    does is spanner start or end at tick position tick
//    for track ?

bool Score::is_spanner_start_end(const Fraction &tick, track_idx_t track) const {
    for (auto i : spanner_.map()) {
        if (i.second->track() != track) {
            continue;
        }
        if (i.second->tick() == tick || i.second->tick2() == tick) {
            return true;
        }
    }
    return false;
}

void Score::insert_time(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments) {
    for (Staff *staff : staves()) {
        staff->insert_time(tick, len);
    }
    for (Part *part : parts()) {
        part->insert_time(tick, len);
        if (part->is_shared_part()) to_shared_part(part)->insert_time_shared(tick, len);
    }

    on_time_inserted(tick, len, old_segments);
}

void Score::on_time_inserted(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments) {
    if (is_master_) {
        static_cast<MasterScore *>(this)->on_time_inserted_master(tick, len, old_segments);
    }
}

loia::Vec<Spanner *> Score::unmanaged_spanners() {
    loia::Vec<Spanner *> result;
    result.reserve(unmanaged_spanner_.size());
    for (SpannerId id : unmanaged_spanner_) {
        if (Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    return result;
}

loia::Vec<const Spanner *> Score::unmanaged_spanners() const {
    loia::Vec<const Spanner *> result;
    result.reserve(unmanaged_spanner_.size());
    for (SpannerId id : unmanaged_spanner_) {
        if (const Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    return result;
}

void Score::add_unmanaged_spanner(Spanner *s) {
    if (!s) return;
    LOIA_DEBUG_ASSERT(!s->dom_id().is_null());
    const SpannerId id{s->dom_id()};
    if (!engrave::base::contains(unmanaged_spanner_, id)) {
        if (auto *tx = dom_pool_->recorder)
            tx->before_splice([this]() -> auto & { return unmanaged_spanner_; }, unmanaged_spanner_.size(), 0, 1);
        unmanaged_spanner_.push_back(id);
    }
}

void Score::remove_unmanaged_spanner(Spanner *s) {
    if (!s || s->dom_id().is_null()) return;
    const auto index = engrave::base::index_of(unmanaged_spanner_, SpannerId{s->dom_id()});
    if (index == engrave::base::nidx) return;
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return unmanaged_spanner_; }, index, 1, 0);
    unmanaged_spanner_.erase(unmanaged_spanner_.begin() + index);
}

loia::Vec<staff_idx_t> Score::unique_staves() const {
    loia::Vec<staff_idx_t> sl;

    for (loia::usize staff_idx = 0; staff_idx < nstaves(); ++staff_idx) {
        const Staff *s = staff(staff_idx);
        if (s->has_links()) {
            bool already_in_list = false;
            for (staff_idx_t idx : sl) {
                if (s->is_linked(staff(idx))) {
                    already_in_list = true;
                    break;
                }
            }
            if (already_in_list) {
                continue;
            }
        }
        sl.push_back(staff_idx);
    }
    return sl;
}

//    find chord/rest <= tick in track

ChordRest *Score::find_cr(Fraction tick, track_idx_t track) {
    Measure *m = tick2measure_mm(tick);
    if (!m) {
        return nullptr;
    }
    // attach to first rest all spanner when mmRest
    if (m->is_mm_rest()) {
        tick = m->tick();
    }
    Segment *s = m->first(SegmentType::CHORD_REST);
    for (Segment *ns = s;; ns = ns->next(SegmentType::CHORD_REST)) {
        if (!ns || ns->tick() > tick) {
            break;
        }
        EngravingItem *el = ns->element(track);
        if (el && el->is_rest() && to_rest(el)->is_gap()) {
            continue;
        } else if (el) {
            s = ns;
        }
    }

    if (!s) {
        return nullptr;
    }
    EngravingItem *el = s->element(track);
    if (el && el->is_rest() && to_rest(el)->is_gap()) {
        return nullptr;
    }

    return to_chord_rest(el);
}

const ChordRest *Score::find_cr(Fraction tick, track_idx_t track) const {
    const Measure *m = tick2measure_mm(tick);
    if (!m) {
        return nullptr;
    }
    if (m->is_mm_rest()) {
        tick = m->tick();
    }
    const Segment *s = m->first(SegmentType::CHORD_REST);
    for (const Segment *ns = s;; ns = ns->next(SegmentType::CHORD_REST)) {
        if (!ns || ns->tick() > tick) {
            break;
        }
        const EngravingItem *el = ns->element(track);
        if (el && el->is_rest() && to_rest(el)->is_gap()) {
            continue;
        } else if (el) {
            s = ns;
        }
    }

    if (!s) {
        return nullptr;
    }
    const EngravingItem *el = s->element(track);
    if (el && el->is_rest() && to_rest(el)->is_gap()) {
        return nullptr;
    }

    return to_chord_rest(el);
}

//    find last chord/rest on staff that ends before tick

ChordRest *Score::find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx) {
    return find_chord_rest_ending_before_tick_in_staff_and_voice(tick, staff_idx, false, 0);
}

const ChordRest *Score::find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx) const {
    return find_chord_rest_ending_before_tick_in_staff_and_voice(tick, staff_idx, false, 0);
}

//    find last chord/rest on staff and voice that ends before tick
ChordRest *Score::find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, voice_idx_t voice) {
    return find_chord_rest_ending_before_tick_in_staff_and_voice(tick, staff_idx, true, voice);
}

const ChordRest *Score::find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx,
                                                                              voice_idx_t voice) const {
    return find_chord_rest_ending_before_tick_in_staff_and_voice(tick, staff_idx, true, voice);
}

//    find last chord/rest on staff and voice that ends before tick
//    allow no specific voice
ChordRest *Score::find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                        voice_idx_t voice) {
    Fraction ptick = tick - Fraction::eps();
    Measure *m = source_anchors_only() ? tick2measure(ptick) : tick2measure_mm(ptick);
    if (!m) {
        LOGD("findCRinStaff: no measure for tick %d", ptick.ticks());
        return nullptr;
    }
    // attach to first rest all spanner when mmRest
    if (m->is_mm_rest()) {
        ptick = m->tick();
    }

    Segment *s = m->first(SegmentType::CHORD_REST);
    track_idx_t strack = force_voice ? staff_idx * ::engrave::score::voices + voice : staff_idx * ::engrave::score::voices;
    track_idx_t etrack = force_voice ? strack + 1 : strack + ::engrave::score::voices;
    track_idx_t actual_track = strack;

    Fraction last_tick = Fraction(-1, 1);
    for (Segment *ns = s;; ns = ns->next(SegmentType::CHORD_REST)) {
        if (!ns || ns->tick() > ptick) {
            break;
        }
        // found a segment; now find longest cr on this staff that does not overlap tick
        for (track_idx_t t = strack; t < etrack; ++t) {
            ChordRest *cr = to_chord_rest(ns->element(t));
            if ((cr) && ((!force_voice) || voice == cr->voice())) {
                Fraction end_tick = cr->end_tick();
                if (end_tick >= last_tick && end_tick <= tick) {
                    s = ns;
                    actual_track = t;
                    last_tick = end_tick;
                }
            }
        }
    }
    if (s) {
        return to_chord_rest(s->element(actual_track));
    }
    return nullptr;
}

const ChordRest *Score::find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                              voice_idx_t voice) const {
    Fraction ptick = tick - Fraction::eps();
    const Measure *m = source_anchors_only() ? tick2measure(ptick) : tick2measure_mm(ptick);
    if (!m) {
        LOGD("findCRinStaff: no measure for tick %d", ptick.ticks());
        return nullptr;
    }
    if (m->is_mm_rest()) {
        ptick = m->tick();
    }

    const Segment *s = m->first(SegmentType::CHORD_REST);
    track_idx_t strack = force_voice ? staff_idx * ::engrave::score::voices + voice : staff_idx * ::engrave::score::voices;
    track_idx_t etrack = force_voice ? strack + 1 : strack + ::engrave::score::voices;
    track_idx_t actual_track = strack;

    Fraction last_tick = Fraction(-1, 1);
    for (const Segment *ns = s;; ns = ns->next(SegmentType::CHORD_REST)) {
        if (!ns || ns->tick() > ptick) {
            break;
        }
        for (track_idx_t t = strack; t < etrack; ++t) {
            const ChordRest *cr = to_chord_rest(ns->element(t));
            if ((cr) && ((!force_voice) || voice == cr->voice())) {
                Fraction end_tick = cr->end_tick();
                if (end_tick >= last_tick && end_tick <= tick) {
                    s = ns;
                    actual_track = t;
                    last_tick = end_tick;
                }
            }
        }
    }
    if (s) {
        return to_chord_rest(s->element(actual_track));
    }
    return nullptr;
}

ChordRest *Score::find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx) {
    Measure *m = source_anchors_only() ? tick2measure(tick - Fraction::eps()) : tick2measure_mm(tick - Fraction::eps());
    if (!m) {
        LOGD("findCRinStaff: no measure for tick %d", tick.ticks());
        return nullptr;
    }

    for (const auto *s : m->segments_view(SegmentType::CHORD_REST).reversed()) {
        if (ChordRest *cr = to_chord_rest(s->element(track_idx))) {
            if (cr->end_tick() <= tick) {
                return cr;
            }
        }
    }

    return nullptr;
}

const ChordRest *Score::find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx) const {
    const Measure *m = source_anchors_only() ? tick2measure(tick - Fraction::eps()) : tick2measure_mm(tick - Fraction::eps());
    if (!m) {
        LOGD("findCRinStaff: no measure for tick %d", tick.ticks());
        return nullptr;
    }

    for (const auto *s : m->segments_view(SegmentType::CHORD_REST).reversed()) {
        if (const ChordRest *cr = to_chord_rest(s->element(track_idx))) {
            if (cr->end_tick() <= tick) {
                return cr;
            }
        }
    }

    return nullptr;
}

//    Condition: MeasureBase* must be valid before call
//    If no previous section break exists selects first
//    MeasureBase within score

MeasureBase *Score::get_next_prev_section_break(MeasureBase *mb, bool dir) {
    auto destination = mb;
    if (destination) {
        if (dir) {
            // Find next section break
            auto end_of_section{false};
            while (!end_of_section) {
                if ((destination = destination->next())) {
                    end_of_section = destination->section_break();
                } else {
                    break;
                }
            }
        } else {
            // Find previous section break
            auto in_current_section{true};
            while (in_current_section && destination) {
                if (destination->index()) {
                    // Safety: SegFaults if invoking prev() when index=0
                    //         even when MeasureBase* is valid!
                    destination = destination->prev();
                    in_current_section = !(destination->section_break());
                } else {
                    destination = nullptr;
                }
            }
            if (in_current_section || !destination) {
                destination = first();
            }
        }
    }
    return destination;
}

const MeasureBase *Score::get_next_prev_section_break(const MeasureBase *mb, bool dir) const {
    const MeasureBase *destination = mb;
    if (destination) {
        if (dir) {
            auto end_of_section{false};
            while (!end_of_section) {
                if ((destination = destination->next())) {
                    end_of_section = destination->section_break();
                } else {
                    break;
                }
            }
        } else {
            auto in_current_section{true};
            while (in_current_section && destination) {
                if (destination->index()) {
                    destination = destination->prev();
                    in_current_section = !(destination->section_break());
                } else {
                    destination = nullptr;
                }
            }
            if (in_current_section || !destination) {
                destination = first();
            }
        }
    }
    return destination;
}

//    Helper function
//    Get an EngravingItem* as Box or ChordRest depending on
EngravingItem *Score::get_score_element_of_measure_base(MeasureBase *mb) {
    EngravingItem *el{nullptr};
    ChordRest *cr{nullptr};
    const Measure *current_measure{nullptr};
    if (mb) {
        if (mb->is_box()) {
            el = to_box(mb);
        } else if ((current_measure = mb->find_measure())) {
            // Accommodate for MMRest
            if (style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && current_measure->has_mm_rest()) {
                current_measure = current_measure->covering_mm_rest_or_this();
            }
            if ((cr = current_measure->first()->next_chord_rest(0, false))) {
                el = cr;
            }
        }
    }
    return el;
}

const EngravingItem *Score::get_score_element_of_measure_base(const MeasureBase *mb) const {
    const EngravingItem *el{nullptr};
    const ChordRest *cr{nullptr};
    const Measure *current_measure{nullptr};
    if (mb) {
        if (mb->is_box()) {
            el = to_box(mb);
        } else if ((current_measure = mb->find_measure())) {
            if (style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && current_measure->has_mm_rest()) {
                current_measure = current_measure->covering_mm_rest_or_this();
            }
            if ((cr = current_measure->first()->next_chord_rest(0, false))) {
                el = cr;
            }
        }
    }
    return el;
}

loia::usize Score::nmeasures() const {
    loia::usize n = 0;
    for (const auto *m : measures_view()) {
        n++;
    }
    return n;
}

bool Score::has_lyrics() const {
    if (!first_measure()) {
        return false;
    }

    SegmentType st = SegmentType::CHORD_REST;
    for (Segment *seg = first_measure()->first(st); seg; seg = seg->next1(st)) {
        for (loia::usize i = 0; i < ntracks(); ++i) {
            ChordRest *cr = to_chord_rest(seg->element(static_cast<int>(i)));
            if (cr && !cr->lyrics().empty()) {
                return true;
            }
        }
    }
    return false;
}

bool Score::has_harmonies() const {
    if (!first_measure()) {
        return false;
    }

    SegmentType st = SegmentType::CHORD_REST;
    for (Segment *seg = first_measure()->first(st); seg; seg = seg->next1(st)) {
        for (EngravingItem *e : seg->annotations()) {
            if (e->is_harmony()) {
                return true;
            }
        }
    }
    return false;
}

int Score::lyric_count() const { return int(lyrics().size()); }

namespace {
template <typename LyricsPtr, typename ScoreRef>
loia::Vec<LyricsPtr> collect_score_lyrics(ScoreRef &score) {
    loia::Vec<LyricsPtr> result;
    SegmentType st = SegmentType::CHORD_REST;
    const loia::usize measure_slots = static_cast<loia::usize>(score.measures()->size());
    loia::Vec<loia::usize> play_counts = loia::Vec<loia::usize>::filled(measure_slots, 0);
    for (loia::usize track = 0; track < score.ntracks(); track++) {
        loia::usize max_lyrics = 1;
        loia::fill(play_counts.begin(), play_counts.end(), loia::usize{0});
        // follow the repeat segments
        const RepeatList &rlist = score.expanded_repeat_list();
        for (const RepeatSegment *rs : rlist) {
            Fraction start_tick = Fraction::from_ticks(rs->tick);
            Fraction end_tick = Fraction::from_ticks(rs->end_tick());
            auto *start_measure = score.tick2measure(start_tick);
            if (!start_measure) continue;
            for (auto *m : score.measures_view().from(start_measure->list_index())) {
                const loia::usize m_idx = m->list_index();
                loia::usize play_count = play_counts[m_idx];
                for (auto *seg : m->segments_view(st)) {
                    ChordRest *cr = to_chord_rest(seg->element(track));
                    if (!cr || cr->lyrics().empty()) {
                        continue;
                    }
                    if (cr->lyrics().size() > max_lyrics) {
                        max_lyrics = cr->lyrics().size();
                    }
                    if (play_count > cr->lyrics().size()) {
                        continue;
                    }
                    LyricsPtr l = cr->lyrics(static_cast<int>(play_count));
                    if (!l) {
                        continue;
                    }
                    result.push_back(l);
                }
                ++play_counts[m_idx];
                if (m->end_tick() >= end_tick) {
                    break;
                }
            }
        }
        // consider remaining lyrics
        for (loia::usize lyrics_number = 0; lyrics_number < max_lyrics; lyrics_number++) {
            for (auto *m : score.measures_view()) {
                loia::usize play_count = play_counts[m->list_index()];
                if (lyrics_number < play_count) {
                    continue;
                }
                for (auto *seg : m->segments_view(st)) {
                    ChordRest *cr = to_chord_rest(seg->element(track));
                    if (!cr || cr->lyrics().empty()) {
                        continue;
                    }
                    if (cr->lyrics().size() > max_lyrics) {
                        max_lyrics = cr->lyrics().size();
                    }
                    if (lyrics_number > cr->lyrics().size()) {
                        continue;
                    }
                    LyricsPtr l = cr->lyrics(static_cast<int>(lyrics_number));
                    if (!l) {
                        continue;
                    }
                    result.push_back(l);
                }
            }
        }
    }
    return result;
}
} // namespace

loia::Vec<Lyrics *> Score::lyrics() { return collect_score_lyrics<Lyrics *>(*this); }

loia::Vec<const Lyrics *> Score::lyrics() const { return collect_score_lyrics<const Lyrics *>(*this); }

loia::String Score::extract_lyrics() const {
    loia::String result;
    loia::Vec<const Lyrics *> list = lyrics();
    for (const Lyrics *l : list) {
        loia::String lyric(engrave::base::text_ops::trim_unicode(l->plain_text()));
        LyricsSyllabic ls = l->syllabic();
        if (ls == LyricsSyllabic::SINGLE || ls == LyricsSyllabic::END) {
            result += lyric + " ";
        } else if (ls == LyricsSyllabic::BEGIN || ls == LyricsSyllabic::MIDDLE) {
            result += lyric;
        }
    }
    return loia::String(engrave::base::text_ops::trim_unicode(result));
}

int Score::harmony_count() const {
    int count = 0;
    SegmentType st = SegmentType::CHORD_REST;
    for (Segment *seg = first_measure()->first(st); seg; seg = seg->next1(st)) {
        for (EngravingItem *e : seg->annotations()) {
            if (e->is_harmony()) {
                count++;
            }
        }
    }
    return count;
}

int Score::keysig() const {
    Key result = Key::C;
    for (loia::usize staff_idx = 0; staff_idx < nstaves(); ++staff_idx) {
        const Staff *st = staff(staff_idx);
        constexpr Fraction t(0, 1);
        Key key = st->concert_key(t);
        if (st->staff_type(t)->group() == StaffGroup::PERCUSSION ||
            st->key_sig_event(t).is_atonal()) { // ignore percussion and custom / atonal key
            continue;
        }
        result = key;
        //TODO keySigs and pitched to unpitched instr changes (Igor Korsukov 2021-02-05) ??? why here?
        break;
    }
    return int(result);
}

int Score::duration() const {
    const RepeatList &rl = master_score()->repeat_list(true);
    if (rl.empty()) {
        return 0;
    }
    const RepeatSegment *rs = rl.back();
    return loia::lrint(utick2utime(rs->utick + rs->len()));
}

int Score::duration_without_repeats() const {
    const RepeatList &rl = master_score()->repeat_list(false);
    if (rl.empty()) {
        return 0;
    }
    const RepeatSegment *rs = rl.back();
    return loia::lrint(utick2utime(rs->utick + rs->len()));
}

loia::FlatSet<staff_idx_t> Score::staff_idx_set_from_range(const track_idx_t track_from, const track_idx_t track_to,
                                                           StaffAccepted staff_accepted) const {
    loia::FlatSet<staff_idx_t> result;

    for (const Part *part : score_->parts()) {
        const TrackRange range = part->track_range();
        if (track_to < range.start_track || track_from >= range.end_track) {
            continue;
        }

        loia::FlatSet<staff_idx_t> staff_idx_list = part->stave_idx_list();
        if (!staff_accepted) {
            result.insert(staff_idx_list.cbegin(), staff_idx_list.cend());
            continue;
        }

        for (staff_idx_t idx : staff_idx_list) {
            const Staff *staff = score_->staff(idx);
            if (!staff) {
                continue;
            }

            if ((*staff_accepted)(*staff)) {
                result.insert(idx);
            }
        }
    }

    return result;
}

PropertyValue Score::get_property_impl(Pid /*id*/) const {
    LOGD("Score::getProperty: unhandled id");
    return PropertyValue();
}

bool Score::set_property_impl(Pid /*id*/, const PropertyValue & /*v*/) {
    LOGD("Score::setProperty: unhandled id");
    set_layout_all();
    return true;
}

PropertyValue Score::property_default_impl(Pid /*id*/) const { return PropertyValue(); }

void Score::reset_style_value(Sid style_to_reset) {
    const MStyle &def_style = DefaultStyle::default_style();
    change_style_val(style_to_reset, def_style.value(style_to_reset));
}

void Score::set_style(const MStyle &s, const bool overlap) {
    if (!overlap) {
        mut_style() = s;
        return;
    }

    MStyle style_copy = s;

    for (int i = static_cast<int>(Sid::NOSTYLE) + 1; i < static_cast<int>(Sid::STYLES); i++) {
        Sid sid = static_cast<Sid>(i);

        if (!style_copy.is_default(sid)) {
            mut_style().set(sid, style_copy.value(sid));
        }
    }
}

loia::String Score::name() const {
    if (is_master_) {
        return static_cast<const MasterScore *>(this)->name_master();
    }
    return excerpt_ ? excerpt_->name() : loia::String();
}

//
//  Return index for the staff in the score.

staff_idx_t Score::staff_idx(const Staff *staff) const {
    const StaffId target = EngravingObject::dom_handle(staff);
    staff_idx_t idx = 0;
    for (StaffId s : staves_) {
        if (s == target) {
            break;
        }
        ++idx;
    }
    return idx;
}

//
///  Return index for the first staff of \a part.

staff_idx_t Score::staff_idx(const Part *part) const {
    const PartId target = EngravingObject::dom_handle(part);
    staff_idx_t idx = 0;
    for (PartId p : parts_) {
        if (p == target) {
            break;
        }
        idx += resolve(p)->nstaves();
    }
    return idx;
}

Staff *Score::staff_by_id(const ID &staff_id) {
    for (Staff *staff : staves()) {
        if (staff->id() == staff_id) {
            return staff;
        }
    }

    return nullptr;
}

const Staff *Score::staff_by_id(const ID &staff_id) const {
    for (const Staff *staff : staves()) {
        if (staff->id() == staff_id) {
            return staff;
        }
    }

    return nullptr;
}

Part *Score::part_by_id(const ID &part_id) {
    for (Part *part : parts()) {
        if (part->id() == part_id) {
            return part;
        }
    }

    return nullptr;
}

const Part *Score::part_by_id(const ID &part_id) const {
    for (const Part *part : parts()) {
        if (part->id() == part_id) {
            return part;
        }
    }

    return nullptr;
}

void Score::clear_system_object_staves() {
    if (auto *tx = dom_pool_->recorder)
        tx->before_splice([this]() -> auto & { return system_object_staves_; }, 0, system_object_staves_.size(), 0);
    system_object_staves_.clear();
}

void Score::add_system_object_staff(Staff *staff, loia::usize position) {
    if (!staff) {
        return;
    }
    position = loia::min(position, system_object_staves_.size());
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return system_object_staves_; }, position, 0, 1);
    system_object_staves_.insert(system_object_staves_.begin() + position, EngravingObject::dom_handle(staff));
}

void Score::remove_system_object_staff(Staff *staff) {
    const auto index = engrave::base::index_of(system_object_staves_, EngravingObject::dom_handle(staff));
    if (index == engrave::base::nidx) return;
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return system_object_staves_; }, index, 1, 0);
    system_object_staves_.erase(system_object_staves_.begin() + index);
}

loia::Vec<Staff *> Score::system_object_staves() {
    loia::Vec<Staff *> result;
    result.reserve(system_object_staves_.size());
    for (StaffId id : system_object_staves_) {
        if (Staff *staff = resolve(id)) {
            result.push_back(staff);
        }
    }
    return result;
}

loia::Vec<const Staff *> Score::system_object_staves() const {
    loia::Vec<const Staff *> result;
    result.reserve(system_object_staves_.size());
    for (StaffId id : system_object_staves_) {
        if (const Staff *staff = resolve(id)) {
            result.push_back(staff);
        }
    }
    return result;
}

loia::Vec<Staff *> Score::system_object_staves_with_top_staff() {
    loia::Vec<Staff *> result;
    if (Staff *top_staff = staff(0)) {
        result.push_back(top_staff);
    }

    engrave::base::join(result, system_object_staves());

    return result;
}

loia::usize Score::visible_part_count() const {
    int count = 0;
    for (const Part *part : parts()) {
        if (part->show()) {
            ++count;
        }
    }
    return count;
}

loia::Vec<Part *> Score::visible_parts() {
    loia::Vec<Part *> result;
    result.reserve(parts_.size());

    for (Part *p : parts()) {
        if (p->show()) {
            result.push_back(p);
        }
    }

    return result;
}

loia::Vec<const Part *> Score::visible_parts() const {
    loia::Vec<const Part *> result;
    result.reserve(parts_.size());

    for (const Part *p : parts()) {
        if (p->show()) {
            result.push_back(p);
        }
    }

    return result;
}

loia::Vec<SharedPart *> Score::shared_parts() {
    loia::Vec<SharedPart *> shared_parts;
    for (Part *part : parts()) {
        if (part->is_shared_part()) {
            shared_parts.push_back(to_shared_part(part));
        }
    }

    return shared_parts;
}

loia::Vec<const SharedPart *> Score::shared_parts() const {
    loia::Vec<const SharedPart *> shared_parts;
    for (const Part *part : parts()) {
        if (part->is_shared_part()) {
            shared_parts.push_back(to_shared_part(part));
        }
    }

    return shared_parts;
}

bool Score::has_shared_parts() const {
    for (const Part *part : parts()) {
        if (part->is_shared_part()) {
            return true;
        }
    }

    return false;
}

loia::usize Score::visible_staves_count() const {
    int count = 0;
    for (const Staff *staff : staves()) {
        if (staff->show()) {
            ++count;
        }
    }
    return count;
}

bool Score::all_staves_invisible() const {
    for (const Staff *staff : staves()) {
        if (staff->show()) {
            return false;
        }
    }

    return true;
}

//    scan all elements

void Score::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    for (auto *mb : measure_bases_view()) {
        mb->scan_elements(func);
        if (mb->is_measure()) {
            const Measure *m = to_measure(mb);
            const Measure *mmr = m->mm_rest();
            if (mmr) {
                mmr->scan_elements(func);
            }
        }
    }
    for (const Page *page : pages()) {
        for (const System *s : page->systems()) {
            s->scan_elements(func);
        }
        func(page);
    }
}

///   Rebuild tie connections.

void Score::connect_ties(bool silent) {
    loia::usize tracks = nstaves() * ::engrave::score::voices;
    Measure *m = first_measure();
    if (!m) {
        return;
    }

    auto connect_ties_for_chord = [silent](Chord *c, Segment *s, track_idx_t track) -> void {
        for (Note *n : c->notes()) {
            if (n->laissez_vib()) {
                continue;
            }
            // connect a tie without end note
            Tie *tie = n->tie_for();
            if (tie) {
                tie->update_possible_jump_points();
            }
            if (tie && !tie->is_partial_tie() && !tie->end_note()) {
                Note *nnote;
                nnote = search_tie_note(n);
                if (nnote == 0) {
                    if (!silent) {
                        LOGD("next note at %d track %zu for tie not found", s->tick().ticks(), track);
                        n->set_tie_for(0);
                        delete tie;
                    }
                } else {
                    tie->set_end_note(nnote);
                    nnote->set_tie_back(tie);
                }
            }
            // connect a glissando without initial note (old glissando format)
            for (Spanner *spanner : n->spanner_back()) {
                if (spanner->is_glissando() && !spanner->start_element()) {
                    Note *initial_note = Glissando::guess_initial_note(n->chord());
                    n->remove_spanner_back(spanner);
                    if (initial_note) {
                        spanner->set_start_element(initial_note);
                        spanner->set_end_element(n);
                        spanner->set_tick(initial_note->chord()->tick());
                        spanner->set_tick2(n->chord()->tick());
                        spanner->set_track(n->track());
                        spanner->set_track2(n->track());
                        spanner->set_ownership_parent(initial_note);
                        initial_note->add(spanner);
                    } else {
                        delete spanner;
                    }
                }
            }
            // spanner with no end element can happen during copy/paste
            for (Spanner *spanner : n->spanner_for()) {
                if (spanner->end_element() == nullptr) {
                    n->remove_spanner_for(spanner);
                    delete spanner;
                }
            }
        }
    };

    SegmentType st = SegmentType::CHORD_REST;
    for (Segment *s = m->first(st); s; s = s->next1(st)) {
        for (track_idx_t track = 0; track < tracks; ++track) {
            EngravingItem *e = s->element(track);
            if (e == 0 || !e->is_chord()) {
                continue;
            }
            Chord *c = to_chord(e);
            connect_ties_for_chord(c, s, track);
            for (Chord *gc : c->grace_notes()) {
                connect_ties_for_chord(gc, s, track);

                for (Note *n : gc->notes()) {
                    // spanner with no end element apparently happens when reading some 206 files
                    // (and possibly in other situations too)
                    for (Spanner *spanner : n->spanner_for()) {
                        if (spanner->end_element() == nullptr) {
                            n->remove_spanner_for(spanner);
                            delete spanner;
                        }
                    }
                }
            }
        }
    }
}

bool Score::auto_layout_enabled() const { return is_open(); }

void AutomationImpact::record(ElementType type, Pid property) {
    switch (property) {
        case Pid::TIMESIG_ACTUAL:
        case Pid::REPEAT_START:
        case Pid::REPEAT_END:
        case Pid::REPEAT_JUMP:
        case Pid::REPEAT_COUNT: dynamics = tempo = true; break;
        case Pid::VOICE_ASSIGNMENT: dynamics = all_staves = true; break;
        default: break;
    }
    switch (type) {
        case ElementType::DYNAMIC:
        case ElementType::HAIRPIN:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::MEASURE_REPEAT: dynamics = true; break;
        case ElementType::BREATH:
        case ElementType::LAYOUT_BREAK:
        case ElementType::FERMATA:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::TEMPO_TEXT: tempo = true; break;
        case ElementType::VOLTA:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::MARKER:
        case ElementType::JUMP: dynamics = tempo = true; break;
        default: break;
    }
}

void Score::record_layout_effect(loia::u32 effects) {
    if (effects & (layout_effect::structure | layout_effect::timeline | layout_effect::locks | layout_effect::mmrest)) capture_hot_header();
    if (effects & layout_effect::structure) ++layout_versions.structure_version;
    if (effects & layout_effect::timeline) ++layout_versions.timeline_version;
    if (effects & layout_effect::locks) ++layout_versions.lock_version;
    if (effects & layout_effect::mmrest) ++layout_versions.mmrest_version;
    auto *master = master_score();
    if (!master || !Score::is_alive(master)) return;
    if (auto *session = master->mutation_session(); session && session->is_active()) {
        session->impact.layouts[dom_id()].effects |= effects;
    }
}

void Score::record_measure_membership() {
    ++measure_membership_version;
    record_layout_effect(layout_effect::structure | layout_effect::mmrest);
}

void Score::invalidate_layout(const Fraction &start, const Fraction &end) {
    if (!layout_data_store_ || is_layout_locked()) return;
    capture_hot_header();
    auto &layout_state = layout_data_store_->layout_state;
    if (!layout_state.dirty) {
        layout_state.start = start;
        layout_state.end = end;
    } else {
        layout_state.start = loia::min(layout_state.start, start);
        layout_state.end = (layout_state.end < Fraction(0, 1) || end < Fraction(0, 1)) ? Fraction(-1, 1) : loia::max(layout_state.end, end);
    }
    layout_state.dirty = true;
}

void Score::invalidate_layouts(const Fraction &start, const Fraction &end) {
    if (is_layout_locked()) return;
    master_score()->invalidate_layout(start, end);
    // score_list() builds a linked list. Invalidation runs for every layout
    // trigger, so walk the existing excerpt storage without allocating.
    for (auto *excerpt : master_score()->excerpts()) {
        if (excerpt->excerpt_score()) excerpt->excerpt_score()->invalidate_layout(start, end);
    }
}

void Score::ensure_layout() const {
    if (master_score()->layout_boundaries && (*master_score()->layout_boundaries)->layout) {
        (*master_score()->layout_boundaries)->layout(*this, *layout_data_store_);
    } else {
        const auto &state = layout_data_store_->layout_state;
        if (state.dirty) renderer()->layout_score(*this, *layout_data_store_, state.start, state.end);
    }
}

void Score::do_layout() {
    // Explicit full layout also supports legacy callers that use direct DOM setters.
    invalidate_normalization(*this);
    do_layout_range(Fraction(0, 1), Fraction(-1, 1));
}

void Score::do_layout_range(const Fraction &st, const Fraction &et) {
    normalize_score(*this);

    renderer()->layout_score(*this, *layout_data_store_, st, et);
}

const PaddingTables &Score::padding_tables() const { return **padding_tables_; }

void Score::update_padding_tables() {
    if (auto *tx = dom_pool_->recorder; tx && padding_tables_) tx->field(**padding_tables_);
    if (!padding_tables_) padding_tables_ = loia::make_box<PaddingTables>();
    (*padding_tables_)->update(style());
}

void Score::add_system_lock(const RangeLock &lock) {
    system_locks_.add(lock);

    lock.start_mb()->trigger_layout();
    lock.end_mb()->trigger_layout();
}

void Score::remove_system_lock(const RangeLock &lock) {
    system_locks_.remove(lock);

    lock.start_mb()->trigger_layout();
    lock.end_mb()->trigger_layout();
}

void Score::add_page_lock(const RangeLock &lock) {
    page_locks_.add(lock);

    lock.start_mb()->trigger_layout();
    lock.end_mb()->trigger_layout();
}

void Score::remove_page_lock(const RangeLock &lock) {
    page_locks_.remove(lock);

    lock.start_mb()->trigger_layout();
    lock.end_mb()->trigger_layout();
}

void Score::update_swing() {
    for (Staff *s : staves()) {
        s->clear_swing_map();
    }
    Measure *fm = first_measure();
    if (!fm) {
        return;
    }
    for (Segment *s = fm->first(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (const EngravingItem *e : s->annotations()) {
            if (!e->is_staff_text_base()) {
                continue;
            }
            const StaffTextBase *st = to_staff_text_base(e);
            if (st->empty()) {
                continue;
            }
            Staff *staff = this->staff(st->staff_idx());
            if (!st->swing()) {
                continue;
            }
            SwingParameters sp;
            sp.swing_ratio = st->swing_parameters().swing_ratio;
            sp.swing_unit = st->swing_parameters().swing_unit;
            if (st->system_flag()) {
                for (Staff *sta : staves()) {
                    sta->insert_into_swing_map(s->tick(), sp);
                }
            } else {
                staff->insert_into_swing_map(s->tick(), sp);
            }
        }
    }
}

void Score::update_capo(bool ignore_notation_update /* = false */) {
    Measure *fm = first_measure();
    if (!fm) {
        return;
    }

    for (Segment *s = fm->first(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        Fraction segment_tick = s->tick();

        for (EngravingItem *e : s->annotations()) {
            if (e->is_harmony()) {
                to_harmony(e)->realized_harmony().set_dirty(true);
            } else if (e->is_fret_diagram()) {
                Harmony *harmony = to_fret_diagram(e)->harmony();
                if (harmony) {
                    harmony->realized_harmony().set_dirty(true);
                }
            }

            if (!e->is_capo()) {
                continue;
            }

            for (Staff *staff : e->staff()->staff_list()) {
                staff->insert_capo_params(segment_tick, to_capo(e)->params(), ignore_notation_update);
            }
        }
    }
}

void Score::update_channel() {
    for (Staff *s : staves()) {
        for (voice_idx_t i = 0; i < ::engrave::score::voices; ++i) {
            s->clear_channel_list(i);
        }
    }
    Measure *fm = first_measure();
    if (!fm) {
        return;
    }
    for (Segment *s = fm->first(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (const EngravingItem *e : s->annotations()) {
            if (e->is_instrument_change()) {
                for (Staff *staff : e->part()->staves()) {
                    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                        staff->insert_into_channel_list(voice, s->tick(), 0);
                    }
                }
                continue;
            }
            if (!e->is_staff_text_base()) {
                continue;
            }
            const StaffTextBase *st = to_staff_text_base(e);
            for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                loia::String an(st->channel_name(voice));
                if (an.empty()) {
                    continue;
                }
                Staff *staff = Score::staff(st->staff_idx());
                int a = staff->part()->instrument(s->tick())->channel_idx(an);
                if (a != -1) {
                    staff->insert_into_channel_list(voice, s->tick(), a);
                }
            }
        }
    }

    for (auto it = spanner().begin(); it != spanner().end(); ++it) {
        Spanner *spanner = (*it).second;
        if (spanner->is_palm_mute()) {
            to_palm_mute(spanner)->set_channel();
        }
        if (spanner->is_volta()) {
            to_volta(spanner)->set_channel();
        }
    }

    for (Segment *s = fm->first(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (Staff *st : staves()) {
            track_idx_t strack = st->idx() * ::engrave::score::voices;
            track_idx_t etrack = strack + ::engrave::score::voices;
            for (track_idx_t track = strack; track < etrack; ++track) {
                if (!s->element(track)) {
                    continue;
                }
                EngravingItem *e = s->element(track);
                if (!e->is_chord()) {
                    continue;
                }
                Chord *c = to_chord(e);
                loia::usize channel = st->channel(c->tick(), c->voice());
                Instrument *instr = c->part()->instrument(c->tick());
                if (channel >= instr->channel().size()) {
                    LOGD() << "Channel " << channel << " too high. Max " << instr->channel().size();
                    channel = 0;
                }
                for (Note *note : c->notes()) {
                    if (note->hidden()) {
                        continue;
                    }
                    note->set_subchannel(static_cast<int>(channel));
                }
            }
        }
    }
}

template <typename ScoreRef>
static auto find_system_divider(ScoreRef &score, const auto &dividers, loia::usize system_idx, SystemDividerType type)
    -> decltype(score.resolve(SystemDividerId{})) {
    if (auto it = dividers.find(system_idx); it != dividers.end()) {
        return score.resolve(it->second[static_cast<loia::usize>(type)]);
    }

    return nullptr;
}

SystemDivider *Score::system_divider(loia::usize system_idx, SystemDividerType type) {
    return find_system_divider(*this, system_dividers_, system_idx, type);
}

const SystemDivider *Score::system_divider(loia::usize system_idx, SystemDividerType type) const {
    return find_system_divider(*this, system_dividers_, system_idx, type);
}

void Score::add_system_divider(loia::usize system_idx, OwnedPtr<SystemDivider> divider) {
    if (auto *tx = dom_pool_->recorder) {
        tx->field(system_dividers_);
    }
    const auto assign_ids = [&](auto &&self, EngravingItem &item) -> void {
        if (!item.eid().is_valid()) item.assign_new_eid();
        for_each_owned_item_child(item, [&](EngravingItem *child) {
            if (child) self(self, *child);
        });
    };
    divider->set_ownership_parent(this);
    assign_ids(assign_ids, *divider);
    const auto side = static_cast<loia::usize>(divider->divider_type());
    SystemDividerId &slot = system_dividers_[system_idx][side];
    if (SystemDivider *old = resolve(slot)) {
        slot = {};
        delete old;
    }
    LOIA_DEBUG_ASSERT(!divider->dom_id().is_null());
    slot = EngravingObject::dom_handle(divider.release());
}

BracketType Score::bracket_type(staff_idx_t staff_idx, loia::usize idx) const {
    const auto staff_brackets = brackets(staff_idx);
    if (idx < staff_brackets.size()) {
        return staff_brackets[idx]->bracket_type();
    }
    return BracketType::NO_BRACKET;
}

loia::usize Score::bracket_span(staff_idx_t staff_idx, loia::usize idx) const {
    const auto staff_brackets = brackets(staff_idx);
    if (idx < staff_brackets.size()) {
        return staff_brackets[idx]->bracket_span();
    }
    return 0;
}

DomHandleRange<BracketItem> Score::brackets(staff_idx_t staff_idx) {
    if (staff_idx >= brackets_.size()) {
        loia::panic("Score::brackets");
    }
    return DomHandleRange<BracketItem>(this, brackets_[staff_idx].as_span());
}

DomHandleRange<const BracketItem> Score::brackets(staff_idx_t staff_idx) const {
    if (staff_idx >= brackets_.size()) {
        loia::panic("Score::brackets");
    }
    return DomHandleRange<const BracketItem>(this, brackets_[staff_idx].as_span());
}

loia::Vec<BracketItemId> &Score::mut_bracket_ids(staff_idx_t staff_idx) {
    const loia::usize new_size = loia::max(static_cast<loia::usize>(staff_idx) + 1, staves_.size());
    if (brackets_.size() < new_size) {
        if (auto *tx = dom_pool_->recorder)
            tx->before_splice([this]() -> auto & { return brackets_; }, brackets_.size(), 0, new_size - brackets_.size());
        brackets_.resize(new_size);
    }
    if (auto *tx = dom_pool_->recorder) tx->before_splice([this]() -> auto & { return brackets_; }, staff_idx, 1, 1);
    return brackets_[staff_idx];
}

loia::usize Score::bracket_levels(staff_idx_t staff_idx) const {
    loia::usize columns = 0;
    for (const BracketItem *bi : brackets(staff_idx)) {
        columns = loia::max(columns, bi->column());
    }
    return columns;
}

AutomationDataConstPtr Score::automation_data() const { return master_score_->automation_data_master(); }

MutationSession *Score::mutation_session() { return master_score()->mutation_session(); }

const RepeatList &Score::repeat_list() const { return master_score_->repeat_list(); }

const RepeatList &Score::repeat_list(bool expand_repeats) const { return master_score_->repeat_list(expand_repeats); }

loia::Vec<RepeatSegmentInfo> Score::repeat_segment_info_list(bool expand_repeats) const {
    // Read-only: don't trigger tie/jump-point cleanup, safe to call mid-edit
    return repeat_list(expand_repeats).segment_info_list();
}

const RepeatList &Score::expanded_repeat_list() const { return repeat_list(/*expandRepeats*/ true); }

TimeSigMap *Score::sigmap() { return master_score_->sigmap_.get(); }

const TimeSigMap *Score::sigmap() const { return master_score_->sigmap_.get(); }

void Score::set_update_all() { master_score_->cmd_state_.set_update_mode(UpdateMode::UPDATE_ALL); }

void Score::set_layout_all(staff_idx_t staff, const EngravingItem *e) { master_score_->set_layout_all(staff, e); }

void Score::set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e) { master_score_->set_layout(tick, staff, e); }

void Score::set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e) {
    master_score_->set_layout(tick1, tick2, staff1, staff2, e);
}

CmdState &Score::cmd_state() { return master_score_->cmd_state_; }

const CmdState &Score::cmd_state() const { return master_score_->cmd_state_; }

void Score::add_layout_flags(LayoutFlags f) { master_score_->add_layout_flags_master(f); }

void Score::set_instruments_changed(bool v) { master_score_->cmd_state_.instruments_changed = v; }

Fraction Score::loop_boundary_tick(LoopBoundaryType type) const { return master_score_->loop_boundary_tick(type); }

void Score::set_loop_boundary_tick(LoopBoundaryType type, Fraction tick) { master_score_->set_loop_boundary_tick(type, tick); }

Score *Score::resolve_score_slot(DomId id) noexcept { return score_slots_ ? score_slots_->get(id) : nullptr; }

const Score *Score::resolve_score_slot(DomId id) const noexcept {
    return score_slots_ ? static_cast<const ScoreSlotTable *>(score_slots_)->get(id) : nullptr;
}
} // namespace engrave::score
