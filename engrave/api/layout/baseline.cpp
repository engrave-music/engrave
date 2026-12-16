// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave {
namespace {

using engrave::score::AuthoredChildKey;
using engrave::score::AuthoredChildRole;
using engrave::score::AuthoredOverrideTable;
using engrave::score::Beam;
using engrave::score::Chord;
using engrave::score::ChordRest;
using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::Note;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::Spanner;
using engrave::score::Tuplet;

struct MeasureLookup {
    loia::Vec<const Measure *> list;
    loia::HashMap<const Measure *, loia::i32> map;

    explicit MeasureLookup(const Score &score) {
        loia::i32 idx = 0;
        for (const Measure *m = score.first_measure(); m; m = m->next_measure(), ++idx) {
            list.push_back(m);
            map.insert({m, idx});
        }
    }

    loia::i32 index_of(const Measure *m) const {
        if (!m) return -1;
        const auto found = map.find(m);
        return found != map.end() ? found->second : -1;
    }

    loia::i32 index_of_tick(engrave::score::Fraction pos) const {
        if (list.empty()) return -1;
        auto it = loia::upper_bound(list.begin(), list.end(), pos,
                                    [](const engrave::score::Fraction &t, const Measure *m) noexcept { return t < m->tick(); });
        if (it == list.begin()) return 0;
        --it;
        return static_cast<loia::i32>(it - list.begin());
    }

    engrave::Position position_for(engrave::score::Fraction pos, engrave::score::track_idx_t track) const {
        engrave::Position out;
        const loia::i32 idx = index_of_tick(pos);
        if (idx >= 0 && static_cast<loia::usize>(idx) < list.size()) {
            const Measure *m = list[static_cast<loia::usize>(idx)];
            if (m->eid().is_valid()) out.measure = from_engine(m->eid());
            out.measure_index = idx;
            auto rel = pos - m->tick();
            if (rel < engrave::score::Fraction(0, 1)) rel = engrave::score::Fraction(0, 1);
            rel.reduce();
            out.offset = {rel.numerator64(), rel.denominator64()};
        }
        if (track != engrave::base::nidx) {
            out.staff = static_cast<loia::i32>(engrave::score::track2staff(track));
            out.voice = static_cast<loia::i32>(engrave::score::track2voice(track));
        }
        return out;
    }

    engrave::Position position_of(const EngravingItem &item) const { return position_for(item.tick(), item.track()); }
};

bool has_rendered_carrier(const EngravingItem &owner, AuthoredChildKey key) {
    using Role = AuthoredChildRole;
    switch (key.role) {
        case Role::STEM: return owner.is_chord() && engrave::score::to_chord(&owner)->stem() != nullptr;
        case Role::HOOK: return owner.is_chord() && engrave::score::to_chord(&owner)->hook() != nullptr;
        case Role::STEM_SLASH: return owner.is_chord() && engrave::score::to_chord(&owner)->stem_slash() != nullptr;
        case Role::DOT:
            if (owner.is_note()) {
                const auto *note = engrave::score::to_note(&owner);
                return note->has_layout_data() && key.ordinal < note->dots().size();
            }
            if (owner.is_rest()) {
                const auto *rest = engrave::score::to_rest(&owner);
                return rest->has_layout_data() && key.ordinal < static_cast<loia::u32>(loia::max(0, rest->dots()));
            }
            return false;
        case Role::PAREN_LEFT:
        case Role::PAREN_RIGHT: return owner.is_chord() && key.ordinal < engrave::score::to_chord(&owner)->note_parentheses().size();
        case Role::TUPLET_NUMBER: return owner.is_tuplet() && engrave::score::to_tuplet(&owner)->number() != nullptr;
        case Role::BEAM_FRAGMENT:
            if (owner.is_beam()) {
                const auto *beam = engrave::score::to_beam(&owner);
                return beam->has_layout_data() && !beam->rendered_elements().empty() && key.ordinal < beam->beam_fragments().size();
            }
            return owner.type() == ElementType::TREMOLO_TWOCHORD && owner.has_layout_data();
        case Role::SPANNER_SEGMENT:
        case Role::SEGMENT_TEXT: return owner.is_spanner() && key.ordinal < engrave::score::to_spanner(&owner)->nsegments();
        case Role::HOLD_LINE: return owner.is_guitar_bend() && engrave::score::to_guitar_bend(&owner)->has_hold_line();
        case Role::TAPPING_SLUR_ABOVE:
        case Role::TAPPING_SLUR_BELOW: return owner.is_tapping() && owner.has_layout_data();
        case Role::NONE: return true;
    }
    return false;
}

} // namespace

Result<LayoutFingerprint> capture_layout_fingerprint(const Score &score) {
    LayoutFingerprint fp;
    const auto charge = [&](loia::usize bytes) -> bool {
        if (bytes > k_max_layout_baseline_bytes || fp.estimated_bytes > k_max_layout_baseline_bytes - bytes) return false;
        fp.estimated_bytes += bytes;
        return true;
    };
    if (!charge(sizeof(LayoutFingerprint))) {
        return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
    }

    auto *store = score.layout_data_store();
    if (!store) return fp;
    const auto &output = store->score_output();
    const MeasureLookup measures(score);

    // 1. Page measure ranges, system measure ranges, and MMRest measure ranges from ScoreOutput.
    for (const auto *page : output.pages) {
        if (!page) continue;
        LayoutFingerprint::MeasureRange page_range;
        for (const auto *system : page->systems()) {
            if (!system) continue;
            LayoutFingerprint::MeasureRange sys_range;
            for (const MeasureBase *mb : system->measures()) {
                if (!mb || !mb->is_measure()) continue;
                const Measure *m = engrave::score::to_measure(mb);
                const Measure *first_m = m->is_mm_rest() ? m->mm_rest_first() : m;
                const Measure *last_m = m->is_mm_rest() ? m->mm_rest_last() : m;
                const loia::i32 first_idx = measures.index_of(first_m);
                const loia::i32 last_idx = measures.index_of(last_m);
                if (first_idx < 0 || last_idx < 0) continue;
                const ElementId first_eid = first_m->eid().is_valid() ? from_engine(first_m->eid()) : ElementId{};
                const ElementId last_eid = last_m->eid().is_valid() ? from_engine(last_m->eid()) : ElementId{};

                if (m->is_mm_rest()) {
                    if (!charge(sizeof(LayoutFingerprint::MMRestRange)))
                        return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
                    fp.mmrests.push_back({first_idx, last_idx, static_cast<loia::i32>(m->mm_rest_count()), first_eid, last_eid});
                }

                if (sys_range.first < 0) {
                    sys_range.first = first_idx;
                    sys_range.first_eid = first_eid;
                }
                sys_range.last = last_idx;
                sys_range.last_eid = last_eid;

                if (page_range.first < 0) {
                    page_range.first = first_idx;
                    page_range.first_eid = first_eid;
                }
                page_range.last = last_idx;
                page_range.last_eid = last_eid;
            }
            if (sys_range.first >= 0) {
                if (!charge(sizeof(LayoutFingerprint::MeasureRange)))
                    return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
                fp.systems.push_back(sys_range);
            }
        }
        if (page_range.first >= 0) {
            if (!charge(sizeof(LayoutFingerprint::MeasureRange)))
                return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
            fp.pages.push_back(page_range);
        }
    }

    loia::HashSet<const EngravingItem *> seen_override_owners;
    const auto collect_overrides = [&](const EngravingItem *owner) -> bool {
        if (!owner || !owner->eid().is_valid() || !seen_override_owners.insert(owner).second) return true;
        const AuthoredOverrideTable *table = engrave::score::authored_override_table(owner);
        if (!table || table->entries().empty()) return true;
        const ElementId owner_id = from_engine(owner->eid());
        const engrave::Position pos = measures.position_of(*owner);
        loia::Optional<AuthoredChildKey> previous;
        for (const auto &entry : table->entries()) {
            if (previous && *previous == entry.child) continue;
            previous = entry.child;
            if (!charge(sizeof(LayoutFingerprint::OverrideEntry))) return false;
            fp.overrides.push_back({owner_id, entry.child, has_rendered_carrier(*owner, entry.child), pos});
        }
        return true;
    };

    // 2. Spanners: segment counts, musical endpoints, slur directions, and spanner overrides.
    loia::HashSet<const Spanner *> seen_spanners;
    const auto record_spanner = [&](const Spanner *sp) -> bool {
        if (!sp || !seen_spanners.insert(sp).second) return true;
        if (!collect_overrides(sp)) return false;
        if (!sp->eid().is_valid()) return true;
        const ElementId id = from_engine(sp->eid());
        const engrave::Position start_pos = measures.position_for(sp->tick(), sp->track());
        const engrave::Position end_pos = measures.position_for(sp->tick2(), sp->effective_track2());
        if (!charge(sizeof(LayoutFingerprint::SpannerEntry))) return false;
        LayoutFingerprint::SpannerEntry entry;
        entry.id = id;
        entry.segment_count = static_cast<loia::u32>(sp->nsegments());
        entry.start_ticks = sp->tick().ticks();
        entry.end_ticks = sp->tick2().ticks();
        if (const EngravingItem *se = sp->start_element(); se && se->eid().is_valid()) entry.start_elem = from_engine(se->eid());
        if (const EngravingItem *ee = sp->end_element(); ee && ee->eid().is_valid()) entry.end_elem = from_engine(ee->eid());
        entry.start_pos = start_pos;
        entry.end_pos = end_pos;
        fp.spanners.push_back(loia::move(entry));

        if (sp->is_slur()) {
            if (!charge(sizeof(LayoutFingerprint::DirectionEntry))) return false;
            fp.directions.push_back({id, 1, engrave::score::to_slur(sp)->up(), start_pos});
        }
        return true;
    };

    for (const Spanner *sp : score.spanner_list()) {
        if (!record_spanner(sp)) return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
    }

    // 3. Beams, stem directions, tuplet directions, note-anchored spanners, and authored overrides.
    loia::HashSet<const Beam *> seen_beams;
    loia::HashSet<const Tuplet *> seen_tuplets;

    const auto record_beam = [&](const Beam *beam) -> bool {
        if (!beam || !seen_beams.insert(beam).second) return true;
        if (!collect_overrides(beam)) return false;
        const auto rendered = beam->rendered_elements();
        if (rendered.empty()) return true;
        LayoutFingerprint::BeamEntry entry;
        entry.members.reserve(rendered.size());
        for (const ChordRest *member : rendered) {
            if (member && member->eid().is_valid()) entry.members.push_back(from_engine(member->eid()));
        }
        if (entry.members.empty()) return true;
        if (!charge(sizeof(LayoutFingerprint::BeamEntry) + entry.members.size() * sizeof(ElementId))) return false;
        if (beam->eid().is_valid()) entry.beam_id = from_engine(beam->eid());
        entry.start_pos = measures.position_of(*rendered.front());
        entry.end_pos = measures.position_of(*rendered.back());
        fp.beams.push_back(loia::move(entry));
        return true;
    };

    const auto visit_cr = [&](auto &&self, const ChordRest *cr) -> bool {
        if (!cr) return true;
        if (!collect_overrides(cr)) return false;
        if (const Beam *beam = cr->beam()) {
            if (!record_beam(beam)) return false;
        }
        if (const Beam *authored_beam = cr->authored_beam()) {
            if (!collect_overrides(authored_beam)) return false;
        }
        for (const Tuplet *t = cr->tuplet(); t; t = t->tuplet()) {
            if (!seen_tuplets.insert(t).second) break;
            if (!collect_overrides(t)) return false;
            if (t->eid().is_valid()) {
                if (!charge(sizeof(LayoutFingerprint::DirectionEntry))) return false;
                fp.directions.push_back({from_engine(t->eid()), 2, t->is_up(), measures.position_of(*t)});
            }
        }
        if (cr->is_chord()) {
            const Chord *chord = engrave::score::to_chord(cr);
            if (chord->eid().is_valid() && chord->has_layout_data() && chord->stem() != nullptr) {
                if (!charge(sizeof(LayoutFingerprint::DirectionEntry))) return false;
                fp.directions.push_back({from_engine(chord->eid()), 0, chord->up(), measures.position_of(*chord)});
            }
            if (const auto *trem = chord->tremolo_two_chord()) {
                if (!collect_overrides(trem)) return false;
            }
            for (const auto *art : chord->articulations()) {
                if (!collect_overrides(art)) return false;
            }
            for (const Note *note : chord->notes()) {
                if (!collect_overrides(note)) return false;
                if (const auto *tie = note->tie_for()) {
                    if (!record_spanner(tie)) return false;
                }
                for (const Spanner *sp : note->spanner_for()) {
                    if (!record_spanner(sp)) return false;
                }
            }
            for (const Chord *grace : chord->grace_notes()) {
                if (!self(self, grace)) return false;
            }
        }
        return true;
    };

    for (const Measure *m = score.first_measure(); m; m = m->next_measure()) {
        for (const Segment *seg = m->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
            for (const EngravingItem *el : seg->elist()) {
                if (!el || !el->is_chord_rest()) continue;
                if (!visit_cr(visit_cr, engrave::score::to_chord_rest(el))) {
                    return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
                }
            }
        }
        // Check MMRest decorations attached to this measure.
        if (m->eid().is_valid()) {
            const ElementId m_id = from_engine(m->eid());
            const engrave::Position m_pos = measures.position_of(*m);
            const auto &staves = m->mstaves();
            for (loia::usize s = 0; s < staves.size(); ++s) {
                const auto &decorations = staves[s].decorations;
                for (loia::usize d = 0; d < decorations.size(); ++d) {
                    const auto &record = decorations[d];
                    if (record.authored.entries().empty()) continue;
                    const Measure *target_last = score.resolve(record.last);
                    const bool active = m->mm_rest() != nullptr && m->mm_rest()->mm_rest_last() == target_last;
                    const AuthoredChildKey key{AuthoredChildRole::NONE, static_cast<loia::u32>(s), 0, static_cast<loia::u32>(d)};
                    if (!charge(sizeof(LayoutFingerprint::OverrideEntry))) {
                        return fail(ErrorCode::RESOURCE_LIMIT, "layout baseline exceeds 16 MiB memory cap");
                    }
                    fp.overrides.push_back({m_id, key, active, m_pos});
                }
            }
        }
    }

    // Sort keyed collections for deterministic O(N) diffing.
    loia::sort(fp.spanners.begin(), fp.spanners.end(), [](const auto &a, const auto &b) noexcept { return a.id < b.id; });
    loia::sort(fp.beams.begin(), fp.beams.end(), [](const auto &a, const auto &b) noexcept { return a.members < b.members; });
    loia::sort(fp.directions.begin(), fp.directions.end(), [](const auto &a, const auto &b) noexcept {
        if (a.id != b.id) return a.id < b.id;
        return a.kind < b.kind;
    });
    loia::sort(fp.overrides.begin(), fp.overrides.end(), [](const auto &a, const auto &b) noexcept {
        if (a.owner != b.owner) return a.owner < b.owner;
        return a.key < b.key;
    });

    return fp;
}

} // namespace engrave
