module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

using namespace engrave::score;

Note *EditChord::set_grace_note(Chord *ch, int pitch, NoteType type, int len, loia::usize index) {
    TDuration duration;
    duration.set_val(len);
    return set_grace_note(ch, pitch, type, duration, index);
}

// The index is in storage order. The after-grace view traverses that order in reverse.
Note *EditChord::set_grace_note(Chord *ch, int pitch, NoteType type, const TDuration &duration, loia::usize index) {
    Chord *chord = Factory::create_chord(ch->score()->dummy());
    Note *note = Factory::create_note(chord);

    // allow grace notes to be added to other grace notes
    // by really adding to parent chord
    if (ch->note_type() != NoteType::NORMAL) {
        ch = to_chord(ch->ownership_parent());
    }

    chord->set_track(ch->track());
    chord->set_ownership_parent(ch);
    chord->add(note);

    // find corresponding note within chord and use its tpc information
    // if no note with same pitch found, derive tpc from pitch / key
    if (Note *n = ch->find_note(pitch)) {
        note->set_nval(n->note_val(), ch->tick());
    } else {
        note->set_pitch(pitch);
        note->set_tpc_from_pitch();
    }

    chord->set_duration_type(duration);
    chord->set_ticks(duration.fraction());
    chord->set_note_type(type);
    chord->set_grace_index(index);
    chord->set_show_stem_slash_in_advance();

    ch->score()->add_element_linked(chord);
    return note;
}

void EditChord::add_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked, bool generated) {
    if (notes.empty()) {
        return;
    }
    add_parentheses_to_notes(chord, notes, add_to_linked, generated);
}

bool EditChord::toggle_articulation(Score *score, EngravingItem *el, Articulation *a) {
    Chord *c;
    if (el->is_note()) {
        c = to_note(el)->chord();
    } else if (el->is_chord()) {
        c = to_chord(el);
    } else {
        return false;
    }
    Articulation *oa = c->has_articulation(a);
    if (oa) {
        score->remove_element_linked(oa);
        return false;
    }

    Tapping *tap = c->tapping();
    if (tap) {
        score->remove_element_linked(tap);
    }

    if (!a->is_double()) {
        a->set_ownership_parent(c);
        a->set_track(c->track());
        score->add_element_linked(a);
        return true;
    }

    const SymId sym_vals[] = {a->sym_id()};
    loia::FlatSet<SymId> new_sub_component_ids = split_articulations(loia::FlatSet<SymId>::from_span(sym_vals));
    for (const SymId &id : new_sub_component_ids) {
        Articulation *artic_copy = a->clone();
        artic_copy->set_sym_id(id);

        if (!c->has_articulation(artic_copy)) {
            artic_copy->set_ownership_parent(c);
            artic_copy->set_track(c->track());
            score->add_element_linked(artic_copy);
            continue;
        }
        delete artic_copy;
    }
    return true;
}

void EditChord::remove_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked, bool generated) {
    if (notes.empty()) {
        return;
    }
    loia::BTreeMap<loia::usize, loia::Vec<Note *>> notes_by_group;

    for (Note *n : notes) {
        const NoteParenthesisInfo *note_paren_info = chord->find_note_parenthesis_info(n);
        if (!note_paren_info) {
            continue;
        }
        const loia::usize group_idx = chord->parenthesis_group_index(note_paren_info);

        auto group_it = notes_by_group.find(group_idx);

        if (group_it == notes_by_group.end()) {
            notes_by_group.emplace(group_idx, loia::Vec<Note *>::of(n));
            continue;
        }

        group_it->second.push_back(n);
    }

    for (auto pair_iterator = notes_by_group.rbegin(); pair_iterator != notes_by_group.rend(); ++pair_iterator) {
        auto group_notes_pair = *pair_iterator;
        const NoteParenthesisInfo *paren_info = &chord->note_parentheses()[group_notes_pair.first];
        const auto paren_notes = paren_info->notes();
        if (paren_notes.size() == group_notes_pair.second.size()) {
            clear_parenthesis_group(chord, loia::Vec<Note *>(paren_notes.begin(), paren_notes.end()), paren_info, add_to_linked);
            continue;
        }

        // Only some notes marked for removal. Remove from lowest note up. This keeps the paren group splitting logic safe
        for (auto note_iterator = group_notes_pair.second.begin(); note_iterator != group_notes_pair.second.end(); ++note_iterator) {
            Note *note = *note_iterator;
            const NoteParenthesisInfo *cur_paren_info = note->parenthesis_info();
            const auto notes_list = cur_paren_info->notes();
            auto note_pos = loia::find(notes_list.begin(), notes_list.end(), note);

            if (note_pos != notes_list.end() && (note_pos + 1) != notes_list.end() && note_pos != notes_list.begin()) {
                loia::Vec<Note *> new_note_group(note_pos + 1, notes_list.end());

                for (Note *note_to_remove : new_note_group) {
                    if (cur_paren_info->notes().size() == 1) {
                        clear_parenthesis_group(chord, loia::Vec<Note *>::of(note_to_remove), cur_paren_info, add_to_linked);
                    } else {
                        remove_parentheses_from_note(chord, note_to_remove, cur_paren_info, add_to_linked);
                    }
                }

                add_parentheses_to_notes(chord, new_note_group, add_to_linked, generated);
                cur_paren_info = note->parenthesis_info();
            }
            if (cur_paren_info->notes().size() == 1) {
                clear_parenthesis_group(chord, loia::Vec<Note *>::of(note), cur_paren_info, add_to_linked);
            } else {
                remove_parentheses_from_note(chord, note, cur_paren_info, add_to_linked);
            }
        }
    }
}

void EditChord::add_parentheses_to_notes(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked, bool generated) {
    if (!add_to_linked) {
        apply_add_note_parenthesis_info(chord, NoteParenthesisInfo(loia::move(notes), generated));
        return;
    }

    for (EngravingObject *linked_object : chord->link_list()) {
        if (linked_object == chord) {
            apply_add_note_parenthesis_info(chord, NoteParenthesisInfo(notes, generated));
            continue;
        }

        Chord *linked_chord = to_chord(linked_object);
        Staff *linked_staff = linked_chord->staff();

        loia::Vec<Note *> linked_notes;
        linked_notes.reserve(notes.size());
        for (Note *note : notes) {
            Note *linked_note = to_note(note->find_linked_in_staff(linked_staff));
            if (!linked_note) {
                continue;
            }
            linked_notes.push_back(linked_note);
        }
        if (linked_notes.empty()) {
            continue;
        }

        apply_add_note_parenthesis_info(linked_chord, NoteParenthesisInfo(loia::move(linked_notes), generated));
    }
}

void EditChord::remove_parentheses_from_note(Chord *chord, Note *note, const NoteParenthesisInfo *group, bool remove_from_linked) {
    if (!remove_from_linked) {
        apply_remove_single_note_parentheses(chord, note, group);
        return;
    }
    const auto original = *group;
    for (EngravingObject *object : chord->link_list()) {
        auto *linked_chord = to_chord(object);
        auto *linked_note = object == chord ? note : to_note(note->find_linked_in_staff(linked_chord->staff()));
        if (!linked_note) continue;
        const auto *linked_group = linked_chord == chord ? group : linked_chord->matching_parenthesis_group(original);
        if (linked_group) apply_remove_single_note_parentheses(linked_chord, linked_note, linked_group);
    }
}

void EditChord::clear_parenthesis_group(Chord *chord, loia::Vec<Note *> notes, const NoteParenthesisInfo *group, bool remove_from_linked) {
    if (!remove_from_linked) {
        apply_remove_note_parenthesis_info(chord, group);
        return;
    }
    const auto original = *group;
    for (EngravingObject *object : chord->link_list()) {
        auto *linked_chord = to_chord(object);
        auto *note = object == chord ? notes.front() : to_note(notes.front()->find_linked_in_staff(linked_chord->staff()));
        if (!note) continue;
        const auto *linked_group = linked_chord == chord ? group : linked_chord->matching_parenthesis_group(original);
        if (linked_group) apply_remove_note_parenthesis_info(linked_chord, linked_group);
    }
}

void engrave::score::apply_change_span_arpeggio(Chord *chord, Arpeggio *span_arpeggio) {
    note_change(chord);

    chord->set_span_arpeggio(span_arpeggio);
}

void engrave::score::apply_add_note_parenthesis_info(Chord *chord, NoteParenthesisInfo note_paren_info) {
    note_change(chord);

    chord->add_note_parenthesis_info(loia::move(note_paren_info));

    chord->trigger_layout();
}

void engrave::score::apply_remove_note_parenthesis_info(Chord *chord, const NoteParenthesisInfo *note_paren_info) {
    note_change(chord);

    chord->remove_note_parenthesis_info(note_paren_info);

    chord->trigger_layout();
}

void engrave::score::apply_remove_single_note_parentheses(Chord *chord, Note *note, const NoteParenthesisInfo *group) {
    note_change(chord);

    chord->remove_note_from_parenthesis_info(note, group);

    chord->trigger_layout();
}
