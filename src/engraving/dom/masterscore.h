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

#include <loia/arc.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../engravingerrors.h"
#include "../infrastructure/eidregister.h"
#include "instrument.h"
#include "score.h"

namespace mu::engraving {
struct EngravingProject;
struct MscReader;
struct MscWriter;
struct MscLoader;
struct MutationSession;
} // namespace mu::engraving

namespace mu::engraving {
struct Excerpt;
struct MasterScore;
struct Part;
struct RepeatList;
struct RuntimeTempoState;
struct RepeatSegmentInfo;
struct Revisions;
struct TempoTimeline;
struct TimeSigMap;
struct ScoreAutomationController;

struct MidiMapping {
    Part *part() noexcept;

    const Part *part() const noexcept;

    inline PartId part_id() const noexcept { return part_; }

    inline InstrChannel *articulation() { return articulation_ ? articulation_->get() : nullptr; }

    inline const InstrChannel *articulation() const { return articulation_ ? articulation_->get() : nullptr; }

    inline signed char port() const { return port_; }

    inline signed char channel() const { return channel_; }

private:

    MidiMapping() = default; // should be created only within MasterScore
    friend struct CheckpointAccess;
    friend struct MasterScore;

    const MasterScore *master_score_ = nullptr;
    PartId part_{};
    loia::Optional<loia::Box<InstrChannel>> articulation_;
    signed char port_ = 0;
    signed char channel_ = 0;
    PartChannelSettingsLink link_;
};

struct MasterScore : Score {

public:

    explicit MasterScore(const EngravingServices &services, loia::Weak<EngravingProject> project = {});
    MasterScore(const EngravingServices &services, const MStyle &, loia::Weak<EngravingProject> project = {});
    ~MasterScore();
    MasterScore *clone();

    Score *create_score();
    Score *create_score(const MStyle &s);

    inline loia::Optional<loia::Arc<EngravingProject>> project() const { return project_.upgrade(); }

    inline EIDRegister *eid_register() { return &eid_register_; }

    inline const EIDRegister *eid_register() const { return &eid_register_; }

    inline loia::u64 document_id() const noexcept { return eid_register_.document_id(); }

    inline void set_read_only(bool ro) { read_only_ = ro; }

    inline MutationSession *mutation_session() const { return mutation_session_ ? mutation_session_->get() : nullptr; }

    inline loia::u64 source_revision() const { return source_revision_; }

    inline loia::u64 saved_revision() const { return saved_revision_; }

    inline void mark_saved() { saved_revision_ = source_revision_; }

    inline void advance_source_revision() noexcept { ++source_revision_; }

    inline void restore_source_revisions(loia::u64 current, loia::u64 saved) noexcept {
        source_revision_ = current;
        saved_revision_ = saved;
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

    const TempoTimeline &tempo_timeline() const;
    const TempoTimeline &tempo_timeline(bool expand_repeats) const;
    bool set_tempo_multiplier(BeatsPerSecond val);
    void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);
    RuntimeTempoState runtime_tempo_state() const;
    const TempoTimeline *tempo_timeline_override() const;
    void restore_runtime_tempo_state(RuntimeTempoState state);

    inline loia::Vec<Excerpt *> &excerpts() { return excerpts_; }

    inline const loia::Vec<Excerpt *> &excerpts() const { return excerpts_; }

    void set_layout_all(staff_idx_t staff = muse::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);

    inline void set_excerpts_changed(bool val) { cmd_state_.excerpts_changed = val; }

    inline bool excerpts_changed() const { return cmd_state_.excerpts_changed; }

    inline bool instruments_changed() const { return cmd_state_.instruments_changed; }

    inline void update() { update(true); }

    inline int midi_port_count() const { return midi_port_count_; }

    inline void set_midi_port_count(int val) { midi_port_count_ = val; }

    inline loia::Vec<MidiMapping> &midi_mapping() { return midi_mapping_; }

    inline MidiMapping *midi_mapping(int channel) { return &midi_mapping_[channel]; }

    void add_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel);
    void update_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel);

    inline int midi_port(int idx) const { return midi_mapping_[idx].port(); }

    inline int midi_channel(int idx) const { return midi_mapping_[idx].channel(); }

    void rebuild_midi_mapping();
    void check_midi_mapping();

    inline bool export_midi_mapping() { return !is_simple_midi_mapping_; }

    int get_next_free_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, int p = -1,
                                   int ch = -1);
    int get_next_free_drum_midi_mapping(loia::HashSet<int> &occupied_midi_channels);
    void rebuild_and_update_expressive(Synthesizer *synth);
    void update_expressive(Synthesizer *synth);
    void update_expressive(Synthesizer *synth, bool expressive, bool force = false);

    using Score::loop_boundary_tick;
    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void add_excerpt(Excerpt *, loia::usize index = muse::nidx);
    void remove_excerpt(Excerpt *);
    void delete_excerpt(Excerpt *);

    void init_and_add_excerpt(Excerpt *, bool);
    void init_excerpt(Excerpt *);
    void init_empty_excerpt(Excerpt *);

    void init_automation(); // TODO: Placeholder?

    void set_playback_score(Score *);

    inline Score *playback_score() { return playback_score_; }

    inline const Score *playback_score() const { return playback_score_; }

    inline InstrChannel *playback_channel(const InstrChannel *c) { return midi_mapping_[c->channel()].articulation(); }

    inline const InstrChannel *playback_channel(const InstrChannel *c) const { return midi_mapping_[c->channel()].articulation(); }

    MeasureBase *insert_measure(MeasureBase *before_measure = nullptr, const InsertMeasureOptions &options = InsertMeasureOptions());

    const loia::String &file_path() const;
    void set_file_path(loia::StrView path);

    EngravingResult<void> sanity_check();

private:
    void update(bool reset_cmd_state, NormalizeMode mode = NormalizeMode::TRANSACTION);

    void update_automation(const ScoreChanges &changes);

    AutomationDataConstPtr automation_data_master() const;
    void add_layout_flags_master(LayoutFlags val);
    loia::String name_master() const;
    void on_time_inserted_master(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    void reorder_midi_mapping();
    void rebuild_excerpts_midi_mapping();
    void remove_deleted_midi_mapping();

    int update_midi_mapping();
    void do_update_midi_mapping(int &maxport, loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from,
                                Part *part, InstrChannel *channel, bool use_drumset);

    friend struct CheckpointAccess;
    friend struct Score;
    friend struct EngravingProject;
    friend struct MutationSession;

    void init_parts(Excerpt *);

    EIDRegister eid_register_;
    mutable loia::Optional<loia::Box<MutationSession>> mutation_session_;
    loia::u64 source_revision_ = 0;
    loia::u64 saved_revision_ = 0;
    TimeSigMap *sigmap_ = nullptr;
    RepeatList *expanded_repeat_list_ = nullptr;
    RepeatList *non_expanded_repeat_list_ = nullptr;
    bool repeat_ties_dirty_ = false;
    ScoreAutomationController *automation_controller_ = nullptr;
    bool expand_repeats_ = true;

    loia::Vec<Excerpt *> excerpts_;
    loia::Vec<PartChannelSettingsLink> playback_settings_links_;
    Score *playback_score_ = nullptr;

    bool read_only_ = false;

    CmdState cmd_state_; // modified during cmd processing
    bool updates_locked_ = false;

    loia::Array<Fraction, 2> loop_boundaries_; ///< 0 - LoopIn, 1 - LoopOut

    int midi_port_count_ = 0; // A count of ALSA midi out ports
    loia::Vec<MidiMapping> midi_mapping_;
    bool is_simple_midi_mapping_ = false; // midi mapping is simple if all ports and channels
    // don't decrease and don't have gaps

    loia::Weak<EngravingProject> project_;

    // FIXME: Move to EngravingProject
    // We can't yet, because project_ is not set on every MasterScore
    loia::String file_path_;
};
} // namespace mu::engraving
