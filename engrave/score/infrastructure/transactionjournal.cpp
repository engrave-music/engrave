module;
#include <loia/macros/assert.h>

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;
import engrave.score.playback;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {

TransactionJournal::~TransactionJournal() noexcept {
    LOIA_DEBUG_ASSERT(phase == Phase::IDLE);
    reclaim(false);
}

void TransactionJournal::begin() {
    LOIA_DEBUG_ASSERT(phase == Phase::IDLE);
    ++active_count;
    stats = {};
    phase = Phase::RECORDING;
}

void *TransactionJournal::allocate(loia::usize bytes, loia::usize alignment) {
    LOIA_DEBUG_ASSERT(phase == Phase::RECORDING || phase == Phase::PREPARING);
    alignment = loia::max(alignment, alignof(Block));
    auto offset = blocks_ ? (blocks_->used + alignment - 1) & ~(alignment - 1) : 0;
    if (!blocks_ || alignment > blocks_->alignment || offset + bytes > blocks_->size) {
        offset = (sizeof(Block) + alignment - 1) & ~(alignment - 1);
        const auto size = loia::max<loia::usize>(4096, offset + bytes);
        auto *mem = static_cast<Block *>(loia::alloc_bytes(size, alignment));
        if (!mem) loia::oom_abort();
        blocks_ = loia::construct_at(mem, Block{blocks_, size, 0, alignment});
    }
    blocks_->used = offset + bytes;
    stats.bytes += bytes;
    return reinterpret_cast<loia::u8 *>(blocks_) + offset;
}

void TransactionJournal::abort() noexcept {
    LOIA_DEBUG_ASSERT(covered());
    if (abort_probe) abort_probe(true);
    phase = Phase::ABORTING;
    for (auto *n = ranges_; n; n = n->older) {
        n->ops->restore(*n);
        ++stats.visits;
    }
    for (auto *n = images_; n; n = n->older)
        if (n->ops->retire) n->ops->retire(*n);
    for (auto *n = images_; n; n = n->older) {
        n->ops->restore(*n);
        ++stats.visits;
    }
    for (auto *n = images_; n; n = n->older)
        if (n->ops->finish) n->ops->finish(*n);
    reclaim();
    if (abort_probe) abort_probe(false);
}

void TransactionJournal::publish() noexcept {
    LOIA_DEBUG_ASSERT(covered());
    phase = Phase::PUBLISHING;
    reclaim();
}

void TransactionJournal::reclaim(bool retain) noexcept {
    if (phase != Phase::IDLE) --active_count;
    phase = Phase::RECLAIMING;
    for (auto *n = ranges_; n; n = n->older)
        if (n->ops->dispose) n->ops->dispose(*n);
    for (auto *n = images_; n; n = n->older)
        if (n->ops->dispose) n->ops->dispose(*n);
    ranges_ = images_ = nullptr;
    added_layout.clear();
    changed_output.clear();
    new_shells.clear();
#ifndef NDEBUG
    stamps.clear();
    writes_by_table = {};
    splice_writes = 0;
#endif
    // Keep a small working set warm without pinning a large edit's high water mark.
    if (retain && first_.capacity() <= 256)
        first_.clear();
    else
        first_ = {};
    Block *spare = nullptr;
    while (blocks_) {
        auto *block = blocks_;
        blocks_ = block->older;
        if (retain && !spare && block->size == 4096) {
            spare = block;
            spare->older = nullptr;
            spare->used = sizeof(Block);
        } else {
            loia::free_bytes(block, block->size, block->alignment);
        }
    }
    blocks_ = spare;
    phase = Phase::IDLE;
}

#ifndef NDEBUG
// A read-only walk independent of journal images.
void DomPoolStore::inspect_slots(loia::Vec<loia::u64> &out) const {
    pools_->for_each_slot([&]<typename Entry>(const DomPoolSlot<Entry> &slot) {
        const auto &p = slot.pool;
        out.push_back(static_cast<loia::u64>(p.type_tag_));
        out.push_back(p.live_count_);
        out.push_back(p.next_fresh_);
        out.push_back(p.free_head_);
        out.push_back(p.chunks_.size());
        for (const auto *chunk : p.chunks_) {
            out.push_back(chunk->live_mask);
            out.push_back(chunk->destroying_mask);
            for (loia::usize i = 0; i < Entry::chunk_size; ++i) {
                out.push_back(chunk->gen[i]);
                out.push_back(chunk->next_free[i]);
                if (!(chunk->live_mask & p.bit(i))) continue;
                const EngravingObject &obj = *p.payload(*chunk, i);
                out.push_back(obj.dom_id().slot);
                out.push_back(obj.dom_id().gen_type);
                out.push_back(obj.parent_id().id.slot);
                out.push_back(obj.parent_id().id.gen_type);
                out.push_back(obj.link_group_id());
                out.push_back(reinterpret_cast<loia::usize>(obj.score()));
                const auto ids = [&](const auto &handles) {
                    out.push_back(handles.size());
                    for (auto h : handles) {
                        out.push_back(h.id.slot);
                        out.push_back(h.id.gen_type);
                    }
                };
                if (obj.is_chord()) {
                    auto *chord = to_chord(&obj);
                    ids(chord->starting_spanner_ids());
                    ids(chord->ending_spanner_ids());
                }
                if (obj.is_note()) {
                    auto *note = to_note(&obj);
                    ids(note->spanner_for_ids());
                    ids(note->spanner_back_ids());
                    out.push_back(note->pitch());
                    out.push_back(note->tpc1());
                    out.push_back(note->tpc2());
                }
            }
        }
    });
}

#endif

struct CheckpointAccess::Impl {
#ifndef NDEBUG
    // Stable, field-wise endpoint encoding. No traversal through public getters
    // that lazily repair the registry, repeat cache or layout is allowed here.
    static loia::Vec<loia::u64> inspect(MasterScore &m) {
        loia::Vec<loia::u64> out;
        const auto add = [&](auto... values) { (out.push_back(static_cast<loia::u64>(values)), ...); };
        const auto addr = [&](const void *p) { add(reinterpret_cast<loia::usize>(p)); };
        const auto id = [&](DomId value) { add(value.slot, value.gen_type); };
        const auto order = [&](const auto &handles) {
            add(handles.size());
            for (auto handle : handles) id(handle.id);
        };
        m.dom_pool()->inspect_slots(out);
        add(m.source_revision_, m.saved_revision_, m.repeat_ties_dirty_, m.expand_repeats_, m.read_only_,
            m.expanded_repeat_list_->score_changed_, m.non_expanded_repeat_list_->score_changed_);
        add(m.score_slots_->slots.size(), m.score_slots_->free.size());
        for (const auto &slot : m.score_slots_->slots) {
            addr(slot.score);
            add(slot.generation);
        }
        for (auto slot : m.score_slots_->free) add(slot);
        const auto &r = m.eid_register_;
        add(r.document_, r.revision_, r.free_side_slot_, r.non_score_side_count_, r.membership_ready_, r.repairs_.malformed,
            r.repairs_.duplicate, r.eid_to_id_.size(), r.side_by_ptr_.size());
        const auto meta = [&](const auto &slot) {
            add(slot.generation, slot.flags, slot.eid.first(), slot.eid.second());
            if (slot.eid.is_valid()) {
                auto it = r.eid_to_id_.find(slot.eid);
                id(it == r.eid_to_id_.end() ? DomId{} : it->second);
            }
        };
        for (const auto &slots : r.pool_slots_) {
            add(slots.size());
            for (const auto &slot : slots) meta(slot);
        }
        add(r.side_slots_.size());
        for (const auto &slot : r.side_slots_) {
            meta(slot);
            add(slot.next_free);
            addr(slot.item);
            auto it = r.side_by_ptr_.find(slot.item);
            id(it == r.side_by_ptr_.end() ? DomId{} : it->second);
        }
        const auto &groups = *m.link_pool_;
        add(groups.free_head_, groups.live_group_count_, groups.groups_.size());
        for (const auto &group : groups.groups_) {
            add(group.next_free, group.members.size());
            for (auto member : group.members) id(member);
        }
        add(m.excerpts_.size());
        for (auto *ex : m.excerpts_) {
            addr(ex);
            if (!ex) continue;
            addr(ex->excerpt_score());
            order(ex->parts_);
            add(ex->inited_, ex->tracks_mapping_.size());
            for (auto [from, to] : ex->tracks_mapping_) add(from, to);
            add(ex->name_.size());
            for (auto ch : ex->name_) add(ch);
        }
        for (auto *s : m.score_list_view()) {
            addr(s);
            id(s->dom_id());
            add(s->style_.revision(), s->chord_list_revision_, s->link_group_id_, s->file_division_, s->page_number_offset_,
                s->show_invisible_, s->show_unprintable_, s->show_frames_, s->show_pageborders_, s->show_sound_flags_,
                s->mark_irregular_measures_, s->need_update_ticks_and_time_sig_map_, s->is_open_, s->normalize_state.scope,
                s->normalize_state.deps);
            order(s->measures_.items_);
            for (auto tick : s->measures_.ticks_) add(tick);
            order(s->parts_);
            for (const Part *part : s->parts()) {
                add(part->instruments().size());
                for (const auto &[tick, instrument] : part->instruments()) {
                    add(tick, instrument != nullptr);
                    if (!instrument) continue;
                    add(instrument->is_primary(), instrument->channel().size());
                    for (const auto *channel : instrument->channel()) add(channel->channel());
                }
            }
            order(s->staves_);
            order(s->owned_children_);
            order(s->system_object_staves_);
            order(s->unmanaged_spanner_);
            add(s->brackets_.size());
            for (const auto &column : s->brackets_) order(column);
            s->spanner_.inspect_trees(out);
        }
        addr(m.playback_score_);
        add(m.midi_mapping_.size(), m.mapping_positions_.size(), m.channel_bindings_.size());
        for (const auto &mm : m.midi_mapping_) {
            id(mm.part_.id);
            add(mm.port_, mm.channel_, mm.binding_id_, mm.bound_channel() != nullptr);
            if (mm.bound_) {
                id(mm.bound_->owner.owner_id);
                add(mm.bound_->owner.kind, mm.bound_->serial);
            }
            auto pos = m.mapping_positions_.find(mm.binding_id_);
            add(pos == m.mapping_positions_.end() ? 0 : pos->second + 1);
        }
        for (const auto &[ref, bindings] : m.channel_bindings_) {
            id(ref.owner.owner_id);
            add(ref.owner.kind, ref.serial, bindings.size());
            for (const auto &b : bindings) add(b.id, b.link->for_excerpt(), b.link->bound_channel() == ref.resolve(*m.dom_pool()));
        }
        return out;
    }
#endif

    struct MasterBefore {
        MasterScore &master;
        loia::u64 eid_revision = master.eid_register_.revision_;
        loia::u64 source_revision = master.source_revision_;
        loia::u64 saved_revision = master.saved_revision_;
        bool repeat_ties_dirty = master.repeat_ties_dirty_;
        bool expand_repeats = master.expand_repeats_;
        bool read_only = master.read_only_;
        bool simple_mapping = master.is_simple_midi_mapping_;
        bool expanded_changed = master.expanded_repeat_list_->score_changed_;
        bool non_expanded_changed = master.non_expanded_repeat_list_->score_changed_;
        loia::Array<Fraction, 2> loop_boundaries = master.loop_boundaries_;
        loia::String file_path = master.file_path_;
        Score *automation_score = master.automation_controller_->score_;
        AutomationDataPtr automation_data = master.automation_controller_->automation_data_;

        void restore() noexcept {
            master.eid_register_.revision_ = eid_revision;
            master.source_revision_ = source_revision;
            master.saved_revision_ = saved_revision;
            master.repeat_ties_dirty_ = repeat_ties_dirty;
            master.expand_repeats_ = expand_repeats;
            master.read_only_ = read_only;
            master.is_simple_midi_mapping_ = simple_mapping;
            master.expanded_repeat_list_->score_changed_ = expanded_changed;
            master.non_expanded_repeat_list_->score_changed_ = non_expanded_changed;
            master.loop_boundaries_ = loop_boundaries;
            master.file_path_ = loia::move(file_path);
            master.automation_controller_->score_ = automation_score;
            master.automation_controller_->automation_data_ = loia::move(automation_data);
        }
    };

    struct ScoreHotBefore {
        Score &score;
        NormalizeState normalize = score.normalize_state;
        LayoutVersions versions = score.layout_versions;
        bool update_ticks = score.need_update_ticks_and_time_sig_map_;
        using Store = rendering::score::LayoutDataStore;
        Store *output = score.layout_data_store();
        Store::LayoutState layout = output ? output->layout_state : Store::LayoutState{};

        void restore() noexcept {
            score.normalize_state = loia::move(normalize);
            score.layout_versions = versions;
            score.need_update_ticks_and_time_sig_map_ = update_ticks;
            if (output) output->layout_state = layout;
        }
    };

    struct ScoreColdBefore {
        Score &score;
        const ElementStyle *element_style = score.element_style_;
        PropertyFlagsStorage property_flags = score.property_flags_;
        ObjectId parent = score.parent_;
        loia::u32 link_group_id = score.link_group_id_;
        EngravingObject::ParentListKind parent_list_kind = score.parent_list_kind_;
        int file_division = score.file_division_;
        SynthesizerState synthesizer_state = score.synthesizer_state_;
        Excerpt *excerpt = score.excerpt_;
        loia::String mscore_version = score.mscore_version_;
        int mscore_revision = score.mscore_revision_;
        EngravingFont *engraving_font = score.engraving_font_;
        int page_number_offset = score.page_number_offset_;
        MStyle style = score.style_;
        bool show_invisible = score.show_invisible_;
        bool show_unprintable = score.show_unprintable_;
        bool show_frames = score.show_frames_;
        bool show_pageborders = score.show_pageborders_;
        bool show_sound_flags = score.show_sound_flags_;
        bool mark_irregular_measures = score.mark_irregular_measures_;
        int msc_version = score.msc_version_;
        bool is_open = score.is_open_;
        loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags = score.meta_tags_;
        DummyParentId dummy = score.dummy_;
        LayoutOptions layout_options = score.layout_options_;
        double minimum_padding_unit = score.minimum_padding_unit_;

        explicit ScoreColdBefore(Score &target) : score(target) {}

        void restore() noexcept {
            score.element_style_ = element_style;
            score.property_flags_ = loia::move(property_flags);
            score.parent_ = parent;
            score.link_group_id_ = link_group_id;
            score.parent_list_kind_ = parent_list_kind;
            score.file_division_ = file_division;
            score.synthesizer_state_ = loia::move(synthesizer_state);
            score.excerpt_ = excerpt;
            score.mscore_version_ = loia::move(mscore_version);
            score.mscore_revision_ = mscore_revision;
            score.engraving_font_ = engraving_font;
            score.page_number_offset_ = page_number_offset;
            score.style_ = loia::move(style);
            score.show_invisible_ = show_invisible;
            score.show_unprintable_ = show_unprintable;
            score.show_frames_ = show_frames;
            score.show_pageborders_ = show_pageborders;
            score.show_sound_flags_ = show_sound_flags;
            score.mark_irregular_measures_ = mark_irregular_measures;
            score.msc_version_ = msc_version;
            score.is_open_ = is_open;
            score.meta_tags_ = loia::move(meta_tags);
            score.dummy_ = dummy;
            score.layout_options_ = loia::move(layout_options);
            score.minimum_padding_unit_ = minimum_padding_unit;
        }
    };

    static void clear_score_dom_handles_for_shell_teardown(Score &score) noexcept {
        score.measures_.items_.clear();
        score.measures_.ticks_.clear();
        score.spanner_.clear();
        score.unmanaged_spanner_.clear();
        score.system_locks_.clear();
        score.page_locks_.clear();
        score.staves_.clear();
        score.system_object_staves_.clear();
        score.parts_.clear();
        score.brackets_.clear();
        score.system_dividers_.clear();
        score.dummy_ = {};
        score.owned_children_.clear();
    }
};

#ifndef NDEBUG
loia::Vec<loia::u64> MasterScore::transaction_state_for_test() { return CheckpointAccess::Impl::inspect(*this); }
#endif

void Score::capture_header() {
    auto *tx = dom_pool_ ? dom_pool_->recorder : nullptr;
    if (!tx || tx->new_shells.contains(this)) return;
    const CellKey key{TxTable::HEADER, &style_};
    tx->save<CheckpointAccess::Impl::ScoreColdBefore>(key, *this);
    tx->observe_write(key);
}

void Score::capture_hot_header() {
    auto *tx = dom_pool_ ? dom_pool_->recorder : nullptr;
    if (!tx || tx->new_shells.contains(this)) return;
    const CellKey key{TxTable::HEADER, &normalize_state};
    tx->save<CheckpointAccess::Impl::ScoreHotBefore>(key, *this);
    tx->observe_write(key);
}

void MasterScore::begin_transaction() {
    auto &session = *mutation_session();
    LOIA_DEBUG_ASSERT(!dom_pool()->recorder && !session.is_active());
    session.cleanup_detached();
    session.baseline_current = rhythm_baseline.document_epoch == document_epoch;
    session.journal.begin();
    dom_pool()->recorder = &session.journal;
    const CellKey key{TxTable::HEADER, this};
    session.journal.save<CheckpointAccess::Impl::MasterBefore>(key, *this);
    session.journal.observe_write(key);
}

void MasterScore::finish_transaction(bool commit) noexcept {
    auto &session = *mutation_session();
    auto &journal = session.journal;
    LOIA_DEBUG_ASSERT(dom_pool()->recorder == &journal);
    if (commit) {
        dom_pool()->recorder = nullptr;
        journal.publish();
        session.provisional_excerpts.clear();
        return;
    }

    session.end_for_rollback();
    session.flush_layout();
    while (!journal.added_layout.empty()) {
        auto [score, id] = journal.added_layout.back();
        journal.added_layout.pop_back();
        if (auto *store = score->layout_data_store()) store->discard_provisional(id);
    }
    for (auto *ex : session.provisional_excerpts) {
        if (auto *s = ex->excerpt_score(); s && s->layout_data_store()) s->layout_data_store()->clear();
    }
    // Each detached shell either returns to the excerpt order via a splice
    // or is owned by provisional_excerpts until all borrowed cells are restored.
    for (auto &owner : session.detached().excerpts()) loia::ignore = loia::move(owner).into_raw();
    session.detached().discard_sources_for_rollback();
    auto changed_output = loia::move(journal.changed_output);
    dom_pool()->recorder = nullptr;
    journal.abort();
    for (auto *score : changed_output) {
        if (score->layout_data_store()) score->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
    for (auto *ex : session.provisional_excerpts) {
        if (auto *s = ex->excerpt_score()) {
            CheckpointAccess::Impl::clear_score_dom_handles_for_shell_teardown(*s);
            s->score_slots_ = nullptr;
            s->master_score_ = nullptr;
            s->clear_dom_links_for_rollback();
        }
        loia::ignore = loia::Box<Excerpt>::from_raw(ex);
    }
    session.provisional_excerpts.clear();
    ++projection_epoch_;
    ++document_epoch;
    if (session.baseline_current) rhythm_baseline.document_epoch = document_epoch;
    cmd_state_.reset();
}

} // namespace engrave::score
