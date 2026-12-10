/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

#include <loia/expected.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/types/types.h"
#include "model/mnx_model.h"

namespace mu::engraving {
struct Chord;
struct ChordRest;
struct EID;
struct EngravingItem;
struct EngravingObject;
struct Fermata;
struct Hairpin;
struct GraceNotesView;
struct Instrument;
struct Measure;
struct Note;
struct Part;
struct Ottava;
struct Score;
struct Slur;
struct Staff;
struct Volta;
struct TremoloTwoChord;
struct Tuplet;
} // namespace mu::engraving

namespace mu::iex::mnxio {
struct MnxChordTargetPosition {
    model::Fraction fraction;
    loia::Optional<unsigned> grace_index;
};

struct MnxExporter {
    inline MnxExporter(engraving::Score *s, bool export_beams = true, bool export_rest_positions = false)
        : score_(s), export_beams_(export_beams), export_rest_positions_(export_rest_positions) {
        root_.mnx.version = model::schema_version;
    }

    loia::Expected<void, loia::String> export_mnx();

    // The exported document; model::write_document serializes it.
    inline const model::Root &document() const { return root_; }

    inline const loia::HashMap<engraving::staff_idx_t, loia::Pair<loia::usize, int>> &staff_to_part_staff() const {
        return staff_to_part_staff_;
    }

    // utility functions
    engraving::EID get_or_assign_eid(engraving::EngravingObject *item);
    static loia::String eid_to_string(const engraving::EID &eid);
    loia::usize mnx_measure_index_from_measure(const engraving::Measure *measure) const;
    loia::Pair<loia::usize, int> mnx_part_staff_from_staff_idx(engraving::staff_idx_t staff_idx) const;
    static model::Fermata mnx_fermata_from_fermata(const engraving::Fermata *fermata);
    loia::Optional<MnxChordTargetPosition> mnx_chord_target_position(const engraving::Chord *chord, const engraving::Measure *measure);

private:
    enum class ContentContext { SEQUENCE, GRACE, TUPLET, TREMOLO };

    struct ExportContext {
        inline ExportContext(const engraving::Part *part_in, const engraving::Measure *measure_in, model::PartMeasure &mnx_measure_in,
                             engraving::staff_idx_t staff_idx_in, engraving::voice_idx_t voice_in, int mnx_part_staff_in)
            : part(part_in), measure(measure_in), mnx_measure(mnx_measure_in), staff_idx(staff_idx_in), voice(voice_in),
              mnx_part_staff(mnx_part_staff_in) {}

        const engraving::Part *part{};
        const engraving::Measure *measure{};
        model::PartMeasure &mnx_measure;
        engraving::staff_idx_t staff_idx{};
        engraving::voice_idx_t voice{};
        int mnx_part_staff{}; // 1-based staff number within part.
        loia::Vec<const engraving::Tuplet *> tuplet_stack;
        loia::HashSet<const engraving::ChordRest *> grace_before_emitted;
        loia::HashSet<const engraving::ChordRest *> grace_after_emitted;
    };

    void create_global();
    bool create_parts();
    void create_layout(const loia::Vec<engraving::Staff *> &staves, loia::StrView layout_id);
    void create_sequences(const engraving::Part *part, const engraving::Measure *measure, model::PartMeasure &mnx_measure);
    void create_arpeggios(const engraving::Part *part, const engraving::Measure *measure, model::PartMeasure &mnx_measure);
    void create_volta(const engraving::Volta *volta);
    void create_slur(const engraving::Slur *slur);
    void create_hairpin(const engraving::Hairpin *hairpin);
    void create_ottava(const engraving::Ottava *ottava);
    // `Content` is a sequence or tuplet content list (model::RecursiveVec<model::SequenceItem>) or the
    // event list of a grace note or tremolo (loia::Vec<model::Event>).
    template <class Content>
    void append_content(Content &content, ExportContext &ctx, const loia::Vec<engraving::ChordRest *> &chord_rests, ContentContext context);
    void append_grace(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx, engraving::GraceNotesView grace_notes);
    void create_beam(ExportContext &ctx, engraving::ChordRest *chord_rest);
    // These return the index of the last chord/rest they consumed, or nothing when the container
    // cannot be exported (the chord/rest is then exported on its own).
    loia::Optional<loia::usize> append_tuplet(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                              const loia::Vec<engraving::ChordRest *> &chord_rests, loia::usize idx,
                                              engraving::ChordRest *chord_rest, const engraving::Tuplet *tuplet);
    loia::Optional<loia::usize> append_tremolo(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                               const loia::Vec<engraving::ChordRest *> &chord_rests, loia::usize idx,
                                               engraving::ChordRest *chord_rest);
    template <class Content>
    bool append_event(Content &content, ExportContext &ctx, engraving::ChordRest *chord_rest);
    bool create_rest(model::Event &mnx_event, engraving::ChordRest *chord_rest);
    bool create_notes(model::Event &mnx_event, engraving::ChordRest *chord_rest);
    void create_ties(loia::Optional<loia::Vec<model::Tie>> &mnx_ties, engraving::Note *note);
    const engraving::Tuplet *find_top_tuplet(engraving::ChordRest *chord_rest, const ExportContext &ctx) const;
    void export_drumset_kit(const engraving::Part *part, const engraving::Instrument *instrument, model::Part &mnx_part);
    void create_markings(model::Event &mnx_event, engraving::ChordRest *cr);
    // The exported event of a chord/rest; valid once all content is exported.
    model::Event *mnx_event_from_cr(const engraving::ChordRest *cr);

    void export_spanners();

    engraving::Score *score_{};
    model::Root root_;

    // entity tracking
    loia::HashMap<const engraving::Measure *, loia::usize> meas_to_mnx_meas_;
    loia::HashMap<const engraving::ChordRest *, loia::String> cr_to_mnx_event_; // event ids
    loia::HashMap<loia::String, model::Event *> events_by_id_;                  // built after the content is complete
    loia::HashMap<engraving::staff_idx_t, loia::Pair<loia::usize, int>> staff_to_part_staff_;
    loia::Vec<engraving::Staff *> exported_staves_;
    loia::HashSet<int> lyric_verses_; // 1-based verses with lyrics; sorted into line_order on emit

    bool export_beams_{true};
    bool export_rest_positions_{false};
};

// Sets an optional property, leaving it absent when the value is its default.
template <class T>
void set_unless_default(loia::Optional<T> &field, const T &value, const T &default_value) {
    if (value == default_value) {
        field.reset();
    } else {
        field = value;
    }
}

// The value of an optional property, created if absent.
template <class T>
T &ensure(loia::Optional<T> &field) {
    if (!field) {
        field.emplace();
    }
    return *field;
}
} // namespace mu::iex::mnxio
