/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/box.h>
#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/types.h>
#include <loia/unique_fn.h>
#include <loia/vec.h>

#include "engraving/infrastructure/dompoolstore.h"
#include "engraving/types/stavesharing.h"

namespace mu::engraving {
struct Beam;
struct BeamBase;
struct EngravingItem;
struct ItemLayoutData;
struct Measure;
struct Page;
struct Score;
struct SharedPart;
struct Spanner;
struct System;
struct Tuplet;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct LayoutDataStore {
    explicit LayoutDataStore(Score &score);
    ~LayoutDataStore();
    LayoutDataStore(const LayoutDataStore &) = delete;
    LayoutDataStore &operator=(const LayoutDataStore &) = delete;

    struct ScoreOutput {
        // LayoutState temporarily borrows a raw tail during range reuse.
        loia::Vec<Beam *> beams;
        loia::Vec<Page *> pages;
        loia::Vec<System *> systems;
        loia::Vec<Spanner *> shared_spanners;
        loia::Vec<const Spanner *> suppressed_shared_spanners;
        loia::Vec<Tuplet *> shared_tuplets;
        loia::FlatMap<const SharedPart *, RenderedStaveSharingStates> stave_sharing_states;
        loia::Vec<const SharedPart *> suspended_shared_parts;
    };

    inline Score *score() const { return score_; }

    inline DomPoolStore &dom_pool() noexcept { return *layout_dom_pool_; }

    inline const DomPoolStore &dom_pool() const noexcept { return *layout_dom_pool_; }

    inline const ScoreOutput &score_output() const { return output_; }

    inline ScoreOutput &score_output() { return output_; }

    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);
    void retire_layout_copy(const EngravingItem &item);
    void discard_score_output();
    void retire_shared_auxiliary_output();
    loia::Vec<Spanner *> rendered_spanners(int first_tick, int last_tick) const;
    void retire_measure_borrowers(Measure &measure);
    void retire_spanner_refs(const Spanner &spanner);
    Beam *create_beam();
    void retire_beam_borrowers(const BeamBase &beam);
    void retire_destroyed_item(const EngravingItem &item);
    void note_shape_written() noexcept;
    void prune_spanner_segments();

    loia::usize size() const;
    const ItemLayoutData *find(const EngravingItem &item) const;
    ItemLayoutData *mut_data(EngravingItem &item);
    void erase(EngravingItem &item);
    // Invalidate geometry before retiring payloads and their generated children.
    // Call only after active layout borrowers have unwound.
    void clear();
    void detach_score();
    // Explicit producer pass. The callback may mutate payloads, not membership.
    void for_each_output(loia::FnRef<void(EngravingItem &, ItemLayoutData &)> complete);

private:
    void drain_records();
    bool has_borrower_containers() const;
    bool is_layout_locked() const;
    void clear_spanner_segment_skylines(const Spanner &spanner);
    void retire_all_shape_borrowers();

    struct Records;
    // Declared first so layout_dom_pool_ outlives output_ and records_.
    loia::Box<DomPoolStore> layout_dom_pool_;
    loia::Box<Records> records_;
    loia::usize total_size_ = 0;
    Score *score_;
    ScoreOutput output_;
    loia::HashMap<const EngravingItem *, EngravingItem *> layout_copies_;
    loia::HashMap<const EngravingItem *, loia::Vec<const EngravingItem *>> layout_copy_sources_;
    loia::HashSet<const Measure *> retired_measures_;
    bool clearing_ = false;
    bool all_shapes_cleared_ = false;
};
} // namespace mu::engraving::rendering::score

namespace mu::engraving {
struct LayoutBoundaries {
    loia::UniqueFn<void(Score &)> layout;
    loia::UniqueFn<rendering::score::LayoutDataStore &(Score &)> store;
};
} // namespace mu::engraving
