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

struct CheckpointAccess::Impl {
    struct MidiMappingSnapshot {
        PartId part_id{};
        loia::Optional<loia::Box<InstrChannel>> articulation;
        signed char port = 0;
        signed char channel = 0;
        loia::Optional<ChannelRef> bound_channel;
        loia::u64 binding_id = 0;
    };

    struct LinkGroupPoolSnapshot {
        loia::Vec<LinkGroup> groups;
        loia::u32 free_head = 0;
        loia::u32 live_group_count = 0;
    };

    struct AutomationSnapshot {
        bool initialized = false;
        AutomationDataPtr automation_data;
        TempoTimeline tempo_timeline;
        TempoTimeline flattened_tempo_timeline;
        loia::Optional<TempoTimeline> tempo_timeline_override;
    };

    struct ScoreSnapshot {
        const ElementStyle *element_style = nullptr;
        PropertyFlagsStorage property_flags;
        ObjectId parent{};
        loia::u32 link_group_id = 0;
        EngravingObject::ParentListKind parent_list_kind = EngravingObject::ParentListKind::NONE;

        int file_division = 0;
        SynthesizerState synthesizer_state;
        Excerpt *excerpt = nullptr;
        loia::String mscore_version;
        int mscore_revision = 0;
        EngravingFont *engraving_font = nullptr;
        int page_number_offset = 0;

        loia::Vec<MeasureBaseId> measure_items;
        loia::Vec<int> measure_ticks;
        loia::Vec<PartId> parts;
        loia::Vec<StaffId> staves;
        loia::Vec<StaffId> system_object_staves;
        loia::Vec<RangeLock> system_locks;
        loia::Vec<RangeLock> page_locks;
        SpannerMap spanner_map;
        loia::Vec<SpannerId> unmanaged_spanner;
        loia::Vec<loia::Vec<BracketItemId>> brackets;
        loia::BTreeMap<loia::usize, loia::Array<SystemDividerId, 2>> system_dividers;

        MStyle style;
        loia::Optional<loia::Arc<const ChordList>> chord_list;
        loia::u64 chord_list_revision = 0;

        bool show_invisible = true;
        bool show_unprintable = true;
        bool show_frames = true;
        bool show_pageborders = false;
        bool show_sound_flags = true;
        bool mark_irregular_measures = true;
        bool need_update_ticks_and_time_sig_map = false;

        loia::Optional<loia::Box<ScoreOrder>> score_order;
        int msc_version = Constants::msc_version;
        bool is_open = false;

        loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>();
        DummyParentId dummy{};
        loia::Vec<ObjectId> owned_children;
        LayoutOptions layout_options;
        NormalizeState normalize_state;
        double minimum_padding_unit = 0.0;
    };

    struct ExcerptSnapshot {
        Excerpt *excerpt = nullptr;
        Score *excerpt_score = nullptr;
        loia::String name;
        loia::String file_name;
        loia::Vec<PartId> parts;
        TracksMap tracks_mapping;
        bool inited = false;
        ID initial_part_id;
        loia::Optional<loia::Box<ScoreSnapshot>> score;
    };

    struct State {
        ScoreCheckpoint::Stats stats;
        DomPoolSnapshot dom_pools;
        ScoreSlotTable score_slots;
        LinkGroupPoolSnapshot link_pool;
        loia::Optional<loia::Arc<const EIDRegister::Image>> eid_register;

        loia::u64 source_revision = 0;
        loia::u64 saved_revision = 0;
        TimeSigMap sigmap;
        bool repeat_ties_dirty = false;
        bool expand_repeats = true;
        AutomationSnapshot automation;

        loia::Vec<ExcerptSnapshot> excerpts;
        Score *playback_score = nullptr;
        bool read_only = false;
        loia::Array<Fraction, 2> loop_boundaries;
        loia::Vec<MidiMappingSnapshot> midi_mapping;
        bool is_simple_midi_mapping = false;
        loia::String file_path;

        ScoreSnapshot master_score;
    };

    // Style and chord list images are reused while the live values keep the
    // revision of the last capture; only a changed value is copied again.
    static void capture_score(Score &score, ScoreSnapshot &out, ScoreCheckpoint::Stats &stats) {
        out.element_style = score.element_style_;
        out.property_flags = score.property_flags_;
        out.parent = score.parent_;
        out.link_group_id = score.link_group_id_;
        out.parent_list_kind = score.parent_list_kind_;

        out.file_division = score.file_division_;
        out.synthesizer_state = score.synthesizer_state_;
        out.excerpt = score.excerpt_;
        out.mscore_version = score.mscore_version_;
        out.mscore_revision = score.mscore_revision_;
        out.engraving_font = score.engraving_font_;
        out.page_number_offset = score.page_number_offset_;

        out.measure_items = score.measures_.items_;
        out.measure_ticks = score.measures_.ticks_;
        out.parts = score.parts_;
        out.staves = score.staves_;
        out.system_object_staves = score.system_object_staves_;
        out.system_locks = score.system_locks_.all_locks();
        out.page_locks = score.page_locks_.all_locks();
        out.spanner_map = score.spanner_.snapshot();
        out.unmanaged_spanner = score.unmanaged_spanner_;
        out.brackets = score.brackets_;
        out.system_dividers = score.system_dividers_;

        if (score.checkpoint_style_revision_ != score.style_.revision()) {
            score.checkpoint_style_revision_ = score.style_.revision();
            ++stats.styles_copied;
        }
        out.style = score.style_;
        if (!score.checkpoint_chord_list_ || score.checkpoint_chord_list_revision_ != score.chord_list_revision_) {
            score.checkpoint_chord_list_ = loia::Arc<const ChordList>(loia::make_arc<ChordList>(score.chord_list_));
            score.checkpoint_chord_list_revision_ = score.chord_list_revision_;
            ++stats.chord_lists_copied;
        }
        out.chord_list = *score.checkpoint_chord_list_;
        out.chord_list_revision = score.chord_list_revision_;

        out.show_invisible = score.show_invisible_;
        out.show_unprintable = score.show_unprintable_;
        out.show_frames = score.show_frames_;
        out.show_pageborders = score.show_pageborders_;
        out.show_sound_flags = score.show_sound_flags_;
        out.mark_irregular_measures = score.mark_irregular_measures_;
        out.need_update_ticks_and_time_sig_map = score.need_update_ticks_and_time_sig_map_;

        if (score.score_order_) {
            out.score_order = loia::make_box<ScoreOrder>(**score.score_order_);
        }
        out.msc_version = score.msc_version_;
        out.is_open = score.is_open_;

        out.meta_tags = score.meta_tags_arc();
        out.dummy = score.dummy_;
        out.owned_children = score.owned_children_;
        out.layout_options = score.layout_options_;
        out.normalize_state = score.normalize_state;
        out.minimum_padding_unit = score.minimum_padding_unit_;
    }

    static void restore_score_core(Score &score, ScoreSnapshot &snap) {
        score.element_style_ = snap.element_style;
        score.property_flags_ = loia::move(snap.property_flags);
        score.parent_ = snap.parent;
        score.link_group_id_ = snap.link_group_id;
        score.parent_list_kind_ = snap.parent_list_kind;

        score.file_division_ = snap.file_division;
        score.synthesizer_state_ = loia::move(snap.synthesizer_state);
        score.excerpt_ = snap.excerpt;
        score.mscore_version_ = loia::move(snap.mscore_version);
        score.mscore_revision_ = snap.mscore_revision;
        score.set_engraving_font(snap.engraving_font);
        score.page_number_offset_ = snap.page_number_offset;

        score.measures_.owner_ = &score;
        score.measures_.items_ = loia::move(snap.measure_items);
        score.measures_.ticks_ = loia::move(snap.measure_ticks);
        score.parts_ = loia::move(snap.parts);
        score.staves_ = loia::move(snap.staves);
        score.system_object_staves_ = loia::move(snap.system_object_staves);
        score.system_locks_.clear();
        score.page_locks_.clear();

        score.spanner_ = loia::move(snap.spanner_map);
        score.unmanaged_spanner_ = loia::move(snap.unmanaged_spanner);
        score.brackets_ = loia::move(snap.brackets);
        score.system_dividers_ = loia::move(snap.system_dividers);

        // An image shares its revision with an unchanged live value; copy only what changed.
        score.style_ = snap.style;
        if (score.chord_list_revision_ != snap.chord_list_revision) {
            score.chord_list_ = (*snap.chord_list)->owned_copy();
            score.chord_list_revision_ = snap.chord_list_revision;
        }

        score.show_invisible_ = snap.show_invisible;
        score.show_unprintable_ = snap.show_unprintable;
        score.show_frames_ = snap.show_frames;
        score.show_pageborders_ = snap.show_pageborders;
        score.show_sound_flags_ = snap.show_sound_flags;
        score.mark_irregular_measures_ = snap.mark_irregular_measures;
        score.need_update_ticks_and_time_sig_map_ = snap.need_update_ticks_and_time_sig_map;

        if (snap.score_order) {
            score.score_order_ = loia::move(*snap.score_order);
        } else {
            score.score_order_.reset();
        }
        score.msc_version_ = snap.msc_version;
        score.is_open_ = snap.is_open;

        score.restore_meta_tags_arc(loia::move(snap.meta_tags));
        score.dummy_ = snap.dummy;
        score.owned_children_ = loia::move(snap.owned_children);
        score.layout_options_ = snap.layout_options;
        score.normalize_state = loia::move(snap.normalize_state);
        // The restored source is exact, but its normalization is not assumed.
        score.normalize_state.clear_pending();
        score.normalize_state.clear_repair();
        score.normalize_state.mark_full(normalize_dep::general);
        score.minimum_padding_unit_ = snap.minimum_padding_unit;
    }

    static void restore_score_post(Score &score, const ScoreSnapshot &snap) {
        score.system_locks_.clear();
        for (const RangeLock &lock : snap.system_locks) {
            score.system_locks_.range_locks_.insert_or_assign(lock.start_mb_id(), lock);
        }
        score.page_locks_.clear();
        for (const RangeLock &lock : snap.page_locks) {
            score.page_locks_.range_locks_.insert_or_assign(lock.start_mb_id(), lock);
        }
        score.update_padding_tables();
        score.layout_data_store()->layout_state.dirty = true;
        score.layout_data_store()->layout_state.start = Fraction(0, 1);
        score.layout_data_store()->layout_state.end = Fraction(-1, 1);
    }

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

    // Purge non-Score side slots (e.g. layout-cloned items whose LayoutPool storage
    // is destroyed on rollback) so the restored EIDRegister never holds dangling pointers.
    static void purge_layout_side_slots(const MasterScore &master, const State &data, EIDRegister &reg) {
        auto is_live_score_ptr = [&](const EngravingObject *obj) noexcept {
            if (obj == &master) return true;
            for (const ExcerptSnapshot &ex_snap : data.excerpts) {
                if (ex_snap.excerpt && ex_snap.excerpt_score == obj) return true;
            }
            return false;
        };
        for (loia::usize i = 1; i < reg.side_slots_.size(); ++i) {
            EIDRegister::SideSlot &slot = reg.side_slots_[i];
            if (!slot.item || is_live_score_ptr(slot.item)) continue;
            if (slot.eid.is_valid()) {
                reg.eid_to_id_.erase(slot.eid);
            }
            reg.side_by_ptr_.erase(slot.item);
            slot.item = nullptr;
            slot.eid = EID::invalid();
            slot.flags = 0;
            if (slot.generation < DomId::max_generation) {
                ++slot.generation;
                slot.next_free = reg.free_side_slot_;
                reg.free_side_slot_ = static_cast<loia::u32>(i);
            } else {
                slot.next_free = 0;
            }
        }
        reg.non_score_side_count_ = 0;
    }

    static void capture(MasterScore &master, State &data) {
        // Flush detached sources and layout deletions before snapshotting pools so
        // pre-existing detached objects cannot be captured as live and resurrected on rollback.
        if (MutationSession *ms = master.mutation_session()) {
            ms->cleanup_detached();
        }

        DomPoolStore &dom_pool = *master.dom_pool();

        data.dom_pools = dom_pool.capture_snapshot();
        data.score_slots = *master.score_slots_;

        {
            const LinkGroupPool &lp = *master.link_pool_;
            data.link_pool.groups = lp.groups_;
            data.link_pool.free_head = lp.free_head_;
            data.link_pool.live_group_count = lp.live_group_count_;
        }

        {
            // Layout clones in side slots are purged at rollback, which knows the
            // restored score set; the image itself is the live register verbatim.
            EIDRegister &reg = master.eid_register_;
            if (!reg.checkpoint_image_ || (*reg.checkpoint_image_)->revision != reg.revision_) {
                auto image = loia::make_arc<EIDRegister::Image>();
                image->pool_slots = reg.pool_slots_;
                image->side_slots = reg.side_slots_;
                image->free_side_slot = reg.free_side_slot_;
                image->side_by_ptr = reg.side_by_ptr_;
                image->non_score_side_count = reg.non_score_side_count_;
                image->eid_to_id = reg.eid_to_id_;
                image->membership_ready = reg.membership_ready_;
                image->repairs = reg.repairs_;
                image->max_sequential_val = reg.max_sequential_val_;
                image->revision = reg.revision_;
                reg.checkpoint_image_ = loia::Arc<const EIDRegister::Image>(loia::move(image));
                data.stats.eid_register_copied = true;
            }
            data.eid_register = *reg.checkpoint_image_;
        }

        // Capture MasterScore scalars, sigmap, midi_mapping_, automation, and scores/excerpts.
        data.source_revision = master.source_revision_;
        data.saved_revision = master.saved_revision_;
        data.sigmap = *master.sigmap_;
        data.repeat_ties_dirty = master.repeat_ties_dirty_;
        data.expand_repeats = master.expand_repeats_;
        {
            const ScoreAutomationController &ctrl = *master.automation_controller_;
            data.automation.initialized = (ctrl.score_ != nullptr);
            data.automation.automation_data = ctrl.automation_data_;
            data.automation.tempo_timeline = ctrl.tempo_timeline_;
            data.automation.flattened_tempo_timeline = ctrl.flattened_tempo_timeline_;
            data.automation.tempo_timeline_override = ctrl.tempo_timeline_override_;
        }

        data.playback_score = master.playback_score_;
        data.read_only = master.read_only_;
        data.loop_boundaries = master.loop_boundaries_;
        data.is_simple_midi_mapping = master.is_simple_midi_mapping_;
        data.file_path = master.file_path_;

        data.midi_mapping.reserve(master.midi_mapping_.size());
        for (const MidiMapping &mm : master.midi_mapping_) {
            MidiMappingSnapshot snap;
            snap.part_id = mm.part_;
            if (mm.articulation_) {
                snap.articulation = loia::make_box<InstrChannel>(**mm.articulation_);
            }
            snap.port = mm.port_;
            snap.channel = mm.channel_;
            if (mm.bound_ && mm.bound_->resolve(*master.dom_pool())) {
                snap.bound_channel = mm.bound_;
                snap.binding_id = mm.binding_id_;
            }
            data.midi_mapping.push_back(loia::move(snap));
        }

        capture_score(master, data.master_score, data.stats);

        data.excerpts.reserve(master.excerpts_.size());
        for (Excerpt *ex : master.excerpts_) {
            ExcerptSnapshot ex_snap;
            ex_snap.excerpt = ex;
            if (ex) {
                ex_snap.excerpt_score = ex->excerpt_score();
                ex_snap.name = ex->name_;
                ex_snap.file_name = ex->file_name_;
                ex_snap.parts = ex->parts_;
                ex_snap.tracks_mapping = ex->tracks_mapping_;
                ex_snap.inited = ex->inited_;
                ex_snap.initial_part_id = ex->initial_part_id_;
                if (ex->excerpt_score()) {
                    auto sc_snap = loia::make_box<ScoreSnapshot>();
                    capture_score(*ex->excerpt_score(), *sc_snap, data.stats);
                    ex_snap.score = loia::move(sc_snap);
                }
            }
            data.excerpts.push_back(loia::move(ex_snap));
        }
    }

    static void rollback(MasterScore &master, State &&data) {
        DomPoolStore &dom_pool = *master.dom_pool();

        // Flush retired layout items before Step 1 clears LayoutDataStore so LayoutPool
        // objects return to their LayoutDomPool cleanly; AuthoredPool objects are
        // restored or torn down en bloc by Step 4.
        if (MutationSession *ms = master.mutation_session()) {
            ms->flush_layout();
        }

        // Step 1: Clear LayoutDataStore on master + all current, detached, and snapshotted excerpts.
        loia::Vec<Score *> scores_to_clear;
        auto push_unique_score = [&](Score *s) {
            if (!s || !Score::is_alive(s)) return;
            for (Score *existing : scores_to_clear) {
                if (existing == s) return;
            }
            scores_to_clear.push_back(s);
        };
        push_unique_score(&master);
        for (Excerpt *ex : master.excerpts_) {
            if (ex) push_unique_score(ex->excerpt_score());
        }
        if (MutationSession *ms = master.mutation_session()) {
            for (auto &ex : ms->detached().excerpts()) push_unique_score(ex->excerpt_score());
        }
        for (const ExcerptSnapshot &ex_snap : data.excerpts) {
            push_unique_score(ex_snap.excerpt_score);
        }
        for (Score *s : scores_to_clear) {
            if (auto *lds = s->layout_data_store()) {
                lds->clear();
            }
        }

        // Step 2: Detach playback channel listeners, MIDI mappings, and repeat caches.
        master.expanded_repeat_list_->reset_for_rollback();
        master.non_expanded_repeat_list_->reset_for_rollback();
        master.playback_settings_links_.clear();
        master.playback_score_ = nullptr;
        master.channel_bindings_.clear();
        master.mapping_positions_.clear();
        master.midi_mapping_.clear();

        // Step 3: Collect newly-created Excerpt shells, discard postponed deletions & detached buffers without deleting DOM/snapshotted Excerpts.
        auto is_snapshotted_excerpt = [&](const Excerpt *ex) {
            for (const ExcerptSnapshot &ex_snap : data.excerpts) {
                if (ex_snap.excerpt == ex) return true;
            }
            return false;
        };
        // Exactly one owner per shell, either the master or the detached store.
        // Snapshotted shells rejoin the master in original order in step 6.
        loia::Vec<loia::Box<Excerpt>> newly_created_excerpts;
        for (Excerpt *ex : master.excerpts_) {
            if (!is_snapshotted_excerpt(ex)) newly_created_excerpts.push_back(loia::Box<Excerpt>::from_raw(ex));
        }
        if (MutationSession *ms = master.mutation_session()) {
            for (auto &ex : ms->detached().excerpts()) {
                if (is_snapshotted_excerpt(ex.get()))
                    loia::ignore = loia::move(ex).into_raw();
                else
                    newly_created_excerpts.push_back(loia::move(ex));
            }
            ms->detached().discard_sources_for_rollback();
            ms->flush_layout();
        }

        // Step 4: Restore all 105 TypedDomPool<T>s, then re-attach ImageStoreItem references before Step 5's ~Score().
        dom_pool.restore_snapshot(loia::move(data.dom_pools));

        // Step 5: Delete newly-created Excerpt shells after clearing their Score handle containers.
        master.excerpts_.clear();
        for (auto &ex : newly_created_excerpts) {
            if (Score *s = ex->excerpt_score()) {
                clear_score_dom_handles_for_shell_teardown(*s);
            }
        }
        newly_created_excerpts.clear();

        // Step 6: Restore ScoreSlotTable, LinkGroupPool, EIDRegister, MasterScore, all snapshotted Scores & Excerpts.
        *master.score_slots_ = loia::move(data.score_slots);

        {
            LinkGroupPool &lp = *master.link_pool_;
            lp.groups_ = loia::move(data.link_pool.groups);
            lp.free_head_ = data.link_pool.free_head;
            lp.live_group_count_ = data.link_pool.live_group_count;
        }

        {
            EIDRegister &reg = master.eid_register_;
            loia::Vec<loia::u32> prev_side_gens;
            prev_side_gens.reserve(reg.side_slots_.size());
            for (const EIDRegister::SideSlot &s : reg.side_slots_) {
                prev_side_gens.push_back(s.generation);
            }
            // An unchanged revision means the live register still equals the image.
            const EIDRegister::Image &image = **data.eid_register;
            if (reg.revision_ != image.revision) {
                reg.pool_slots_ = image.pool_slots;
                reg.side_slots_ = image.side_slots;
                reg.free_side_slot_ = image.free_side_slot;
                reg.side_by_ptr_ = image.side_by_ptr;
                reg.non_score_side_count_ = image.non_score_side_count;
                reg.eid_to_id_ = image.eid_to_id;
                reg.membership_ready_ = image.membership_ready;
                reg.repairs_ = image.repairs;
                reg.max_sequential_val_ = image.max_sequential_val;
            }
            reg.bump_revision();
            purge_layout_side_slots(master, data, reg);
            for (loia::usize i = 1; i < reg.side_slots_.size() && i < prev_side_gens.size(); ++i) {
                if (!reg.side_slots_[i].item && prev_side_gens[i] > reg.side_slots_[i].generation &&
                    prev_side_gens[i] < DomId::max_generation) {
                    reg.side_slots_[i].generation = prev_side_gens[i];
                }
            }
            LOIA_DEBUG_ASSERT(reg.non_score_side_count_ == 0);
        }

        restore_score_core(master, data.master_score);

        master.excerpts_.reserve(data.excerpts.size());
        for (ExcerptSnapshot &ex_snap : data.excerpts) {
            Excerpt *ex = ex_snap.excerpt;
            if (ex) {
                ex->master_score_ = &master;
                LOIA_DEBUG_ASSERT(ex->excerpt_score() == ex_snap.excerpt_score);
                ex->name_ = loia::move(ex_snap.name);
                ex->file_name_ = loia::move(ex_snap.file_name);
                ex->parts_ = loia::move(ex_snap.parts);
                ex->tracks_mapping_ = loia::move(ex_snap.tracks_mapping);
                ex->inited_ = ex_snap.inited;
                ex->initial_part_id_ = ex_snap.initial_part_id;
                if (ex->excerpt_score() && ex_snap.score) {
                    restore_score_core(*ex->excerpt_score(), **ex_snap.score);
                }
            }
            master.excerpts_.push_back(ex);
        }

        master.source_revision_ = data.source_revision;
        master.saved_revision_ = data.saved_revision;
        ++master.projection_epoch_;
        ++master.document_epoch;
        *master.sigmap_ = loia::move(data.sigmap);
        master.repeat_ties_dirty_ = data.repeat_ties_dirty;
        master.expand_repeats_ = data.expand_repeats;
        {
            ScoreAutomationController &ctrl = *master.automation_controller_;
            ctrl.score_ = data.automation.initialized ? &master : nullptr;
            ctrl.automation_data_ = loia::move(data.automation.automation_data);
            ctrl.tempo_timeline_ = loia::move(data.automation.tempo_timeline);
            ctrl.flattened_tempo_timeline_ = loia::move(data.automation.flattened_tempo_timeline);
            ctrl.tempo_timeline_override_ = loia::move(data.automation.tempo_timeline_override);
        }

        master.read_only_ = data.read_only;
        master.loop_boundaries_ = data.loop_boundaries;
        master.is_simple_midi_mapping_ = data.is_simple_midi_mapping;
        master.file_path_ = loia::move(data.file_path);

        // Step 7: all DOM owners have their final addresses. Recreate runtime listeners.
        master.midi_mapping_.reserve(data.midi_mapping.size());
        for (MidiMappingSnapshot &mm_snap : data.midi_mapping) {
            MidiMapping mm;
            mm.master_score_ = &master;
            mm.part_ = mm_snap.part_id;
            mm.articulation_ = loia::move(mm_snap.articulation);
            mm.port_ = mm_snap.port;
            mm.channel_ = mm_snap.channel;
            if (mm_snap.bound_channel && mm_snap.bound_channel->resolve(*master.dom_pool())) {
                mm.bound_ = mm_snap.bound_channel;
                mm.binding_id_ = master.bind_channel(*mm.bound_, mm.articulation(), false, mm_snap.binding_id);
            }
            master.midi_mapping_.push_back(loia::move(mm));
        }

        master.set_playback_score(data.playback_score);

        restore_score_post(master, data.master_score);
        for (const ExcerptSnapshot &ex_snap : data.excerpts) {
            if (ex_snap.excerpt_score && ex_snap.score) {
                restore_score_post(*ex_snap.excerpt_score, **ex_snap.score);
            }
        }

        master.update_repeat_list(false);
        master.repeat_ties_dirty_ = data.repeat_ties_dirty;
        master.cmd_state_.reset();
    }
};

struct ScoreCheckpoint::Data {
    CheckpointAccess::Impl::State state;
};

ScoreCheckpoint::ScoreCheckpoint() noexcept = default;

ScoreCheckpoint::ScoreCheckpoint(loia::Box<Data> data) noexcept : data_(loia::move(data)) {}

ScoreCheckpoint::ScoreCheckpoint(ScoreCheckpoint &&) noexcept = default;
ScoreCheckpoint &ScoreCheckpoint::operator=(ScoreCheckpoint &&) noexcept = default;
ScoreCheckpoint::~ScoreCheckpoint() noexcept = default;

ScoreCheckpoint ScoreCheckpoint::capture(MasterScore &master) {
    auto data = loia::make_box<Data>();
    CheckpointAccess::Impl::capture(master, data->state);
    return ScoreCheckpoint(loia::move(data));
}

ScoreCheckpoint::Stats ScoreCheckpoint::stats() const noexcept { return data_ ? (*data_)->state.stats : Stats{}; }

void ScoreCheckpoint::rollback(MasterScore &master) && {
    LOIA_DEBUG_ASSERT(data_.has_value());
    loia::Box<Data> owned = loia::move(*data_);
    data_.reset();
    CheckpointAccess::Impl::rollback(master, loia::move(owned->state));
}

} // namespace engrave::score
