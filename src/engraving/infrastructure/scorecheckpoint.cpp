module;
#include <loia/macros/assert.h>

module engrave.engraving.dom;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.editing;
import engrave.engraving.playback;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace mu::engraving {

struct CheckpointAccess::Impl {
    enum class InstrumentOwnerKind : loia::u8 {
        Primary,
        InstrumentChange,
        StaffState,
    };

    struct InstrumentOwnerRef {
        InstrumentOwnerKind kind = InstrumentOwnerKind::Primary;
        DomId owner_id{};
    };

    struct ChannelOwnerRef {
        InstrumentOwnerRef instrument;
        loia::usize channel_idx = 0;
    };

    struct PartInstrumentEntry {
        int tick = 0;
        InstrumentOwnerRef owner;
    };

    struct PartInstrumentsRebind {
        DomId part_id{};
        loia::Vec<PartInstrumentEntry> entries;
    };

    struct StaffTypeChangeRebind {
        DomHandle<StaffTypeChange> stc_id{};
        StaffId staff_id{};
        int tick = 0;
    };

    struct TieJumpPointRebind {
        DomId tie_id{};
        NoteId owner_note_id{};
        loia::String jp_id;
    };

    struct MidiMappingSnapshot {
        PartId part_id{};
        loia::Optional<loia::Box<InstrChannel>> articulation;
        signed char port = 0;
        signed char channel = 0;
        loia::Optional<ChannelOwnerRef> bound_channel;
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
        SpannerMap::StorageMap spanner_map;
        loia::Vec<SpannerId> unmanaged_spanner;
        loia::Vec<loia::Vec<BracketItemId>> brackets;
        loia::BTreeMap<loia::usize, loia::Array<SystemDividerId, 2>> system_dividers;

        // Immutable images shared with the score's checkpoint cache (see capture_score).
        loia::Optional<loia::Arc<const MStyle>> style;
        loia::Optional<loia::Arc<const ChordList>> chord_list;
        loia::u64 chord_list_revision = 0;

        bool show_invisible = true;
        bool show_unprintable = true;
        bool show_frames = true;
        bool show_pageborders = false;
        bool show_sound_flags = true;
        bool mark_irregular_measures = true;
        bool saved_capture = false;
        bool corrupted = false;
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
        bool updates_locked = false;
        loia::Array<Fraction, 2> loop_boundaries;
        int midi_port_count = 0;
        loia::Vec<MidiMappingSnapshot> midi_mapping;
        bool is_simple_midi_mapping = false;
        loia::String file_path;

        ScoreSnapshot master_score;

        loia::Vec<PartInstrumentsRebind> part_instruments;
        loia::Vec<StaffTypeChangeRebind> staff_type_changes;
        loia::Vec<TieJumpPointRebind> tie_jump_points;
    };

    // Style and chord list images are reused while the live values keep the
    // revision of the last capture; only a changed value is copied again.
    static void capture_score(const Score &score, ScoreSnapshot &out, ScoreCheckpoint::Stats &stats) {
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
        out.spanner_map = score.spanner_.map_;
        out.unmanaged_spanner = score.unmanaged_spanner_;
        out.brackets = score.brackets_;
        out.system_dividers = score.system_dividers_;

        if (!score.checkpoint_style_ || (*score.checkpoint_style_)->revision() != score.style_.revision()) {
            score.checkpoint_style_ = loia::Arc<const MStyle>(loia::make_arc<MStyle>(score.style_));
            ++stats.styles_copied;
        }
        out.style = *score.checkpoint_style_;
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
        out.saved_capture = score.saved_capture_;
        out.corrupted = score.corrupted_;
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
        score.engraving_font_ = snap.engraving_font;
        score.page_number_offset_ = snap.page_number_offset;

        score.measures_.owner_ = &score;
        score.measures_.items_ = loia::move(snap.measure_items);
        score.measures_.ticks_ = loia::move(snap.measure_ticks);
        score.parts_ = loia::move(snap.parts);
        score.staves_ = loia::move(snap.staves);
        score.system_object_staves_ = loia::move(snap.system_object_staves);
        score.system_locks_.clear();
        score.page_locks_.clear();

        score.spanner_.clear();
        score.spanner_.map_ = loia::move(snap.spanner_map);
        for (const auto &entry : score.spanner_.map_) score.spanner_.index_member(entry.second, entry.first);

        score.unmanaged_spanner_ = loia::move(snap.unmanaged_spanner);
        score.brackets_ = loia::move(snap.brackets);
        score.system_dividers_ = loia::move(snap.system_dividers);

        // An image shares its revision with an unchanged live value; copy only what changed.
        if (score.style_.revision() != (*snap.style)->revision()) score.style_ = **snap.style;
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
        score.saved_capture_ = snap.saved_capture;
        score.corrupted_ = snap.corrupted;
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
        score.layout_state.dirty = true;
        score.layout_state.start = Fraction(0, 1);
        score.layout_state.end = Fraction(-1, 1);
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

    static Instrument *resolve_instrument_owner(const DomPoolStore &dom_pool, const InstrumentOwnerRef &ref) noexcept {
        switch (ref.kind) {
            case InstrumentOwnerKind::Primary: {
                EngravingObject *obj = dom_pool.get_object(ref.owner_id);
                if (!obj || (!obj->is_part() && !obj->is_shared_part())) return nullptr;
                return static_cast<Part *>(obj)->primary_instrument();
            }
            case InstrumentOwnerKind::InstrumentChange: {
                auto *ic = dom_pool.get_concrete<InstrumentChange>(ref.owner_id);
                return ic ? ic->instrument() : nullptr;
            }
            case InstrumentOwnerKind::StaffState: {
                auto *ss = dom_pool.get_concrete<StaffState>(ref.owner_id);
                return ss ? ss->instrument() : nullptr;
            }
        }
        return nullptr;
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
        // Flush deferred roots and postponed deletions before snapshotting pools so
        // pre-existing detached objects cannot be captured as live and resurrected on rollback.
        if (MutationSession *ms = master.mutation_session(); ms && !ms->is_cleanup_deferred()) {
            ms->cleanup_detached();
        }
        master.cmd_state_.flush_postponed_deletions();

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
            const EIDRegister &reg = master.eid_register_;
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

        // Index Instrument* and InstrChannel* owners for Part::instruments_ and MidiMapping rebind.
        loia::HashMap<const Instrument *, InstrumentOwnerRef> instr_owners;
        loia::HashMap<const InstrChannel *, ChannelOwnerRef> channel_owners;

        auto register_instrument_channels = [&](const Instrument *instr, InstrumentOwnerRef owner_ref) {
            if (!instr) return;
            const auto &channels = instr->channel();
            for (loia::usize i = 0; i < channels.size(); ++i) {
                if (channels[i]) {
                    channel_owners.insert_or_assign(channels[i], ChannelOwnerRef{owner_ref, i});
                }
            }
        };

        dom_pool.for_each_live<InstrumentChange>([&](DomId id, const InstrumentChange &ic) {
            if (const Instrument *instr = ic.instrument()) {
                const InstrumentOwnerRef ref{InstrumentOwnerKind::InstrumentChange, id};
                instr_owners.insert_or_assign(instr, ref);
                register_instrument_channels(instr, ref);
            }
        });
        dom_pool.for_each_live<StaffState>([&](DomId id, const StaffState &ss) {
            if (const Instrument *instr = ss.instrument()) {
                const InstrumentOwnerRef ref{InstrumentOwnerKind::StaffState, id};
                instr_owners.insert_or_assign(instr, ref);
                register_instrument_channels(instr, ref);
            }
        });

        auto capture_part_instruments = [&](DomId part_id, const Part &part) {
            const InstrumentOwnerRef primary_ref{InstrumentOwnerKind::Primary, part_id};
            const Instrument *primary = part.primary_instrument();
            register_instrument_channels(primary, primary_ref);

            if (part.instruments().empty()) return;
            PartInstrumentsRebind rebind;
            rebind.part_id = part_id;
            rebind.entries.reserve(part.instruments().size());
            for (const auto &[tick, instr_ptr] : part.instruments()) {
                if (!instr_ptr) continue;
                if (instr_ptr == primary) {
                    rebind.entries.push_back({tick, primary_ref});
                } else if (auto it = instr_owners.find(instr_ptr); it != instr_owners.end()) {
                    rebind.entries.push_back({tick, it->second});
                }
            }
            data.part_instruments.push_back(loia::move(rebind));
        };

        dom_pool.for_each_live<Part>(capture_part_instruments);
        dom_pool.for_each_live<SharedPart>(
            [&](DomId part_id, const SharedPart &sp) { capture_part_instruments(part_id, static_cast<const Part &>(sp)); });

        // Index StaffType* owners for non-owning StaffTypeChange rebind.
        loia::HashMap<const StaffType *, loia::Pair<StaffId, int>> staff_type_owners;
        dom_pool.for_each_live<Staff>([&](DomId id, const Staff &staff) {
            const StaffId sid{id};
            const StaffTypeList &stl = staff.staff_type_list_;
            staff_type_owners.insert_or_assign(&stl.staff_type(Fraction(0, 1)), loia::Pair<StaffId, int>{sid, 0});
            for (const auto &[tick, st_box] : stl.staff_type_changes()) {
                staff_type_owners.insert_or_assign(st_box.get(), loia::Pair<StaffId, int>{sid, tick});
            }
        });
        dom_pool.for_each_live<StaffTypeChange>([&](DomId id, const StaffTypeChange &stc) {
            if (stc.owns_staff_type() || !stc.staff_type()) return;
            if (auto it = staff_type_owners.find(stc.staff_type()); it != staff_type_owners.end()) {
                data.staff_type_changes.push_back(
                    StaffTypeChangeRebind{DomHandle<StaffTypeChange>{id}, it->second.first, it->second.second});
            } else if (Staff *st = stc.staff()) {
                data.staff_type_changes.push_back(
                    StaffTypeChangeRebind{DomHandle<StaffTypeChange>{id}, st->dom_handle<Staff>(), stc.tick().ticks()});
            }
        });

        // Capture Tie / LaissezVib / PartialTie jump_point_ rebinds.
        auto capture_tie_jump_point = [&](DomId id, const Tie &tie) {
            if (TieJumpPoint *jp = tie.jump_point()) {
                Note *owner_note = jp->jump_point_list() ? jp->jump_point_list()->note() : nullptr;
                if (owner_note) {
                    data.tie_jump_points.push_back(TieJumpPointRebind{id, owner_note->dom_handle<Note>(), jp->id()});
                }
            }
        };
        dom_pool.for_each_live<Tie>(capture_tie_jump_point);
        dom_pool.for_each_live<LaissezVib>(
            [&](DomId id, const LaissezVib &lv) { capture_tie_jump_point(id, static_cast<const Tie &>(lv)); });
        dom_pool.for_each_live<PartialTie>(
            [&](DomId id, const PartialTie &pt) { capture_tie_jump_point(id, static_cast<const Tie &>(pt)); });

        // Capture MasterScore scalars, sigmap, midi_mapping_, automation, and scores/excerpts.
        data.source_revision = master.source_revision_;
        data.saved_revision = master.saved_revision_;
        if (master.sigmap_) {
            data.sigmap = *master.sigmap_;
        }
        data.repeat_ties_dirty = master.repeat_ties_dirty_;
        data.expand_repeats = master.expand_repeats_;
        if (master.automation_controller_) {
            const ScoreAutomationController &ctrl = *master.automation_controller_;
            data.automation.initialized = (ctrl.score_ != nullptr);
            data.automation.automation_data = ctrl.automation_data_;
            data.automation.tempo_timeline = ctrl.tempo_timeline_;
            data.automation.flattened_tempo_timeline = ctrl.flattened_tempo_timeline_;
            data.automation.tempo_timeline_override = ctrl.tempo_timeline_override_;
        }

        data.playback_score = master.playback_score_;
        data.read_only = master.read_only_;
        data.updates_locked = master.updates_locked_;
        data.loop_boundaries = master.loop_boundaries_;
        data.midi_port_count = master.midi_port_count_;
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
            if (const InstrChannel *bound = mm.link_.bound_channel()) {
                if (auto it = channel_owners.find(bound); it != channel_owners.end()) {
                    snap.bound_channel = it->second;
                }
            }
            data.midi_mapping.push_back(loia::move(snap));
        }

        capture_score(master, data.master_score, data.stats);

        data.excerpts.reserve(master.excerpts_.size());
        for (Excerpt *ex : master.excerpts_) {
            ExcerptSnapshot ex_snap;
            ex_snap.excerpt = ex;
            if (ex) {
                ex_snap.excerpt_score = ex->excerpt_score_;
                ex_snap.name = ex->name_;
                ex_snap.file_name = ex->file_name_;
                ex_snap.parts = ex->parts_;
                ex_snap.tracks_mapping = ex->tracks_mapping_;
                ex_snap.inited = ex->inited_;
                ex_snap.initial_part_id = ex->initial_part_id_;
                if (ex->excerpt_score_) {
                    auto sc_snap = loia::make_box<ScoreSnapshot>();
                    capture_score(*ex->excerpt_score_, *sc_snap, data.stats);
                    ex_snap.score = loia::move(sc_snap);
                }
            }
            data.excerpts.push_back(loia::move(ex_snap));
        }
    }

    static void rollback(MasterScore &master, State &&data) {
        DomPoolStore &dom_pool = *master.dom_pool();

        // Delete non-AuthoredPool postponed deletions (LayoutPool / Heap) before Step 1
        // clears LayoutDataStore so LayoutPool objects return to their LayoutDomPool cleanly;
        // AuthoredPool objects are restored or torn down en bloc by Step 4.
        auto drain_non_authored_postponed_deletions = [&]() {
            for (auto batch = master.cmd_state_.take_postponed_deletions(); !batch.empty();
                 batch = master.cmd_state_.take_postponed_deletions()) {
                for (EngravingObject *obj : batch) {
                    if (obj && obj->pool_kind() != DomPoolKind::AuthoredPool) {
                        delete obj;
                    }
                }
            }
        };
        drain_non_authored_postponed_deletions();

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
            if (ex) push_unique_score(ex->excerpt_score_);
        }
        if (MutationSession *ms = master.mutation_session()) {
            for (const DetachedRoot &root : ms->detached_roots) {
                if (auto *ex_ptr = loia::get_if<Excerpt *>(&root.object); ex_ptr && *ex_ptr) {
                    push_unique_score((*ex_ptr)->excerpt_score_);
                }
            }
        }
        for (const ExcerptSnapshot &ex_snap : data.excerpts) {
            push_unique_score(ex_snap.excerpt_score);
        }
        for (Score *s : scores_to_clear) {
            if (auto *lds = s->layout_data_store()) {
                lds->clear();
            }
        }

        // Step 2: Detach playback channel listeners, MIDI mappings, repeat caches, and live ImageStoreItem references.
        if (master.expanded_repeat_list_) master.expanded_repeat_list_->reset_for_rollback();
        if (master.non_expanded_repeat_list_) master.non_expanded_repeat_list_->reset_for_rollback();
        master.playback_settings_links_.clear();
        master.playback_score_ = nullptr;
        master.midi_mapping_.clear();
        dom_pool.for_each_live<Image>([](Image &img) { img.detach_store_item_for_rollback(); });

        // Step 3: Collect newly-created Excerpt shells, discard postponed deletions & detached buffers without deleting DOM/snapshotted Excerpts.
        auto is_snapshotted_excerpt = [&](const Excerpt *ex) {
            for (const ExcerptSnapshot &ex_snap : data.excerpts) {
                if (ex_snap.excerpt == ex) return true;
            }
            return false;
        };
        loia::Vec<Excerpt *> newly_created_excerpts;
        auto push_new_excerpt = [&](Excerpt *ex) {
            if (!ex || is_snapshotted_excerpt(ex)) return;
            for (Excerpt *existing : newly_created_excerpts) {
                if (existing == ex) return;
            }
            newly_created_excerpts.push_back(ex);
        };
        for (Excerpt *ex : master.excerpts_) {
            push_new_excerpt(ex);
        }
        if (MutationSession *ms = master.mutation_session()) {
            for (const DetachedRoot &root : ms->detached_roots) {
                if (auto *ex_ptr = loia::get_if<Excerpt *>(&root.object); ex_ptr && *ex_ptr) {
                    push_new_excerpt(*ex_ptr);
                }
            }
            ms->detached_roots.clear();
            for (MStaff &mstaff : ms->detached_mstaves) {
                mstaff.clear_handles_for_rollback();
            }
            ms->detached_mstaves.clear();
        }
        drain_non_authored_postponed_deletions();

        // Step 4: Restore all 105 TypedDomPool<T>s, then re-attach ImageStoreItem references before Step 5's ~Score().
        dom_pool.restore_snapshot(loia::move(data.dom_pools));
        dom_pool.for_each_live<Image>([](Image &img) { img.rebind_store_item_after_restore(); });

        // Step 5: Delete newly-created Excerpt shells after clearing their Score handle containers.
        master.excerpts_.clear();
        for (Excerpt *ex : newly_created_excerpts) {
            if (Score *s = ex->excerpt_score_) {
                clear_score_dom_handles_for_shell_teardown(*s);
            }
            delete ex;
        }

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
                ex->excerpt_score_ = ex_snap.excerpt_score;
                ex->name_ = loia::move(ex_snap.name);
                ex->file_name_ = loia::move(ex_snap.file_name);
                ex->parts_ = loia::move(ex_snap.parts);
                ex->tracks_mapping_ = loia::move(ex_snap.tracks_mapping);
                ex->inited_ = ex_snap.inited;
                ex->initial_part_id_ = ex_snap.initial_part_id;
                if (ex->excerpt_score_ && ex_snap.score) {
                    restore_score_core(*ex->excerpt_score_, **ex_snap.score);
                }
            }
            master.excerpts_.push_back(ex);
        }

        master.source_revision_ = data.source_revision;
        master.saved_revision_ = data.saved_revision;
        if (master.sigmap_) {
            *master.sigmap_ = loia::move(data.sigmap);
        }
        master.repeat_ties_dirty_ = data.repeat_ties_dirty;
        master.expand_repeats_ = data.expand_repeats;
        if (master.automation_controller_) {
            ScoreAutomationController &ctrl = *master.automation_controller_;
            ctrl.score_ = data.automation.initialized ? &master : nullptr;
            ctrl.automation_data_ = loia::move(data.automation.automation_data);
            ctrl.tempo_timeline_ = loia::move(data.automation.tempo_timeline);
            ctrl.flattened_tempo_timeline_ = loia::move(data.automation.flattened_tempo_timeline);
            ctrl.tempo_timeline_override_ = loia::move(data.automation.tempo_timeline_override);
        }

        master.read_only_ = data.read_only;
        master.updates_locked_ = data.updates_locked;
        master.loop_boundaries_ = data.loop_boundaries;
        master.midi_port_count_ = data.midi_port_count;
        master.is_simple_midi_mapping_ = data.is_simple_midi_mapping;
        master.file_path_ = loia::move(data.file_path);

        // Step 7: Post-restore pointer rebinds and derived-state invalidation.
        dom_pool.for_each_live<Measure>([](Measure &m) { m.rebind_after_restore(); });
        dom_pool.for_each_live<Harmony>([](Harmony &h) { h.rebind_realized_harmony_after_restore(); });
        dom_pool.for_each_live<Note>([](Note &n) { n.rebind_jump_points_after_restore(); });

        for (const TieJumpPointRebind &rebind : data.tie_jump_points) {
            EngravingObject *tie_obj = dom_pool.get_object(rebind.tie_id);
            Note *owner_note = dom_pool.get(rebind.owner_note_id);
            if (!tie_obj || !owner_note) continue;
            TieJumpPoint *jp = owner_note->tie_jump_points()->find_jump_point(rebind.jp_id);
            if (jp) {
                static_cast<Tie *>(tie_obj)->set_jump_point(jp);
            }
        }

        for (const PartInstrumentsRebind &rebind : data.part_instruments) {
            EngravingObject *part_obj = dom_pool.get_object(rebind.part_id);
            if (!part_obj || (!part_obj->is_part() && !part_obj->is_shared_part())) continue;
            auto *part = static_cast<Part *>(part_obj);
            InstrumentList &list = part->mut_instruments_for_rollback();
            list.clear();
            for (const PartInstrumentEntry &entry : rebind.entries) {
                if (Instrument *instr = resolve_instrument_owner(dom_pool, entry.owner)) {
                    list.set_instrument(instr, entry.tick);
                }
            }
        }

        for (const StaffTypeChangeRebind &rebind : data.staff_type_changes) {
            auto *stc = dom_pool.get(rebind.stc_id);
            auto *staff = dom_pool.get(rebind.staff_id);
            if (!stc || !staff || stc->owns_staff_type()) continue;
            auto *st = const_cast<StaffType *>(staff->staff_type(Fraction::from_ticks(rebind.tick)));
            stc->set_staff_type(st, false);
        }

        master.midi_mapping_.reserve(data.midi_mapping.size());
        for (MidiMappingSnapshot &mm_snap : data.midi_mapping) {
            MidiMapping mm;
            mm.master_score_ = &master;
            mm.part_ = mm_snap.part_id;
            mm.articulation_ = loia::move(mm_snap.articulation);
            mm.port_ = mm_snap.port;
            mm.channel_ = mm_snap.channel;
            if (mm.articulation_ && mm_snap.bound_channel) {
                if (Instrument *instr = resolve_instrument_owner(dom_pool, mm_snap.bound_channel->instrument)) {
                    const auto &channels = instr->channel();
                    if (mm_snap.bound_channel->channel_idx < channels.size()) {
                        if (InstrChannel *bound = channels[mm_snap.bound_channel->channel_idx]) {
                            mm.link_ = PartChannelSettingsLink(mm.articulation(), bound, /* excerpt */ false);
                        }
                    }
                }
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

} // namespace mu::engraving
