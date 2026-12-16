// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {

namespace {
void record_edit(EngravingObject &object, Pid id) {
    if (note_change(&object, id)) object.master_score()->cmd_state().changes.changed_property_id_set.insert(id);
}

void write_generated(EngravingItem &item, bool generated, PropertyFlags flags) {
    record_edit(item, Pid::GENERATED);
    item.set_generated(generated);
    item.trigger_layout();
    if (item.is_time_sig() || item.is_key_sig()) item.trigger_layout_all();
    item.set_property_flags(Pid::GENERATED, flags);
}

void clear_generated(EngravingItem &item, PropertyFlags flags = PropertyFlags::NOSTYLE) {
    item.for_each_property_target(Pid::GENERATED, [&](EngravingObject *object) {
        auto &target = *to_engraving_item(object);
        if (target.generated() || target.property_flags(Pid::GENERATED) != flags) write_generated(target, false, flags);
    });
}

// A linked group can contain different concrete members of the same DOM family.
template <typename Item>
bool compatible_target(const Item &source, const EngravingObject &target) {
    if constexpr (loia::is_same_v<Item, EngravingItem>) return target.is_engraving_item();
    if constexpr (loia::is_same_v<Item, ChordRest>) return target.is_chord_rest();
    if constexpr (loia::is_same_v<Item, Rest>) return target.is_rest_family();
    if constexpr (loia::is_same_v<Item, Spanner>) return target.is_spanner();
    if constexpr (loia::is_same_v<Item, TextBase>) return target.is_text_base();
    return target.type() == source.type();
}

// Pid selects link policy, flags and change tracking only. The typed callbacks
// compare source values and perform the actual write, including layout effects.
template <typename Item, typename Matches, typename Apply>
void edit_linked(Item &source, Pid id, PropertyFlags flags, Matches matches, Apply apply) {
    const auto unchanged = [&](Item &target) { return matches(target) && target.property_flags(id) == flags; };
    if (unchanged(source)) return;
    source.for_each_property_target(id, [&](EngravingObject *object) {
        if (!compatible_target(source, *object)) return;
        auto &target = *static_cast<Item *>(object);
        if (unchanged(target)) return;
        record_edit(target, id);
        int old_dots = 0;
        if constexpr (loia::is_same_v<Item, ChordRest>) old_dots = target.actual_dots();
        apply(target);
        target.set_property_flags(id, flags);
        if constexpr (loia::is_same_v<Item, ChordRest>) {
            if (target.actual_dots() < old_dots) target.master_score()->mutation_session()->carry(target, target);
        }
    });
    // GENERATED has its own propagation policy, independent of the edited field.
    clear_generated(source);
}

template <typename Item, typename Matches, typename Apply>
void edit_linked(Item &source, Pid id, Matches matches, Apply apply) {
    edit_linked(source, id, source.property_flags(id), matches, apply);
}

template <typename Item, typename Value, typename Get, typename Set>
void edit_field(Item &item, Pid id, const Value &value, Get get, Set set) {
    edit_linked(
        item, id,
        [&](const Item &target) {
            if constexpr (loia::is_same_v<Value, Fraction>)
                return (target.*get)().identical(value);
            else
                return (target.*get)() == value;
        },
        [&](Item &target) {
            (target.*set)(value);
            target.trigger_layout();
        });
}

void apply_span(Spanner &line, Fraction length) {
    if (line.is_ottava()) {
        line.set_ticks(length);
        line.staff()->update_ottava();
        line.trigger_layout();
    } else if (line.is_lyrics_line()) {
        to_lyrics_line(&line)->apply_lyrics_span(length);
    } else {
        line.apply_span(length);
    }
}

void apply_barline_type(BarLine &line, BarLineType type) {
    line.set_bar_line_type(type);
    line.set_generated(false);
    line.trigger_layout();
}

template <typename Matches, typename Apply>
void edit_signature(TimeSig &sig, Pid id, Matches matches, Apply apply) {
    edit_linked(sig, id, matches, [&](TimeSig &target) {
        apply(target);
        target.trigger_layout_all();
        target.set_generated(false);
    });
}

// Bracket edits belong to the score. A column edit can replace the item.
void prepare_bracket_edit(BracketItem &item, Pid id) {
    const auto flags = item.property_flags(id);
    const auto record = [&](Pid property) {
        if (note_change(item.score())) item.master_score()->cmd_state().changes.changed_property_id_set.insert(property);
    };
    if (item.generated()) {
        record(Pid::GENERATED);
        item.set_property_flags(Pid::GENERATED, PropertyFlags::NOSTYLE);
        item.set_generated(false);
        item.trigger_layout();
    }
    record(id);
    item.set_property_flags(id, flags);
}
} // namespace

void mutate_segment_end_of_measure_change(Segment &segment, bool value) {
    edit_field(segment, Pid::END_OF_MEASURE_CHANGE, value, &Segment::end_of_measure_change, &Segment::set_end_of_measure_change);
}

void mutate_lyric_ticks(Lyrics &lyric, Fraction length) {
    edit_linked(
        lyric, Pid::LYRIC_TICKS, [&](const Lyrics &l) { return l.ticks().identical(length); },
        [&](Lyrics &l) { l.apply_melisma_ticks(length); });
}

void mutate_styled_text(TextBase &item, const StyledText &content) {
    edit_linked(
        item, Pid::TEXT, [&](const TextBase &text) { return text.styled_text() == content; },
        [&](TextBase &text) {
            text.set_styled_text(content);
            text.trigger_layout();
        });
}

void mutate_exclude_vertical_align(EngravingItem &item, bool exclude) {
    mutate_exclude_vertical_align(item, exclude, item.property_flags(Pid::EXCLUDE_VERTICAL_ALIGN));
}

void mutate_exclude_vertical_align(EngravingItem &item, bool exclude, PropertyFlags flags) {
    edit_linked(
        item, Pid::EXCLUDE_VERTICAL_ALIGN, flags, [&](const EngravingItem &target) { return target.exclude_vertical_align() == exclude; },
        [&](EngravingItem &target) {
            target.set_exclude_vertical_align(exclude);
            target.trigger_layout();
        });

    const auto sync = [&](EngravingItem *peer) {
        if (peer && peer->exclude_vertical_align() != exclude) mutate_exclude_vertical_align(*peer, exclude, flags);
    };
    Segment *segment = nullptr;
    if (item.is_harmony()) {
        auto *harmony = to_harmony(&item);
        sync(harmony->get_parent_fret_diagram());
        segment = harmony->get_parent_seg();
    } else if (item.is_fret_diagram()) {
        auto *diagram = to_fret_diagram(&item);
        sync(diagram->harmony());
        segment = diagram->segment();
    }
    if (!segment) return;
    for (auto *peer : segment->annotations()) {
        if (peer != &item && (peer->is_harmony() || peer->is_fret_diagram()) && track2staff(peer->track()) == item.staff_idx()) sync(peer);
    }
}

void mutate_note_ghost(Note &note, bool ghost) { edit_field(note, Pid::GHOST, ghost, &Note::ghost, &Note::set_ghost); }

void mutate_note_dead(Note &note, bool dead) { edit_field(note, Pid::DEAD, dead, &Note::dead_note, &Note::set_dead_note); }

void mutate_note_head_group(Note &note, NoteHeadGroup group) {
    edit_field(note, Pid::HEAD_GROUP, group, &Note::head_group, &Note::set_head_group);
}

void mutate_note_tpc2(Note &note, int tpc) { edit_field(note, Pid::TPC2, tpc, &Note::tpc2, &Note::set_tpc2); }

void mutate_note_parentheses(Note &note) {
    edit_field(note, Pid::HIDE_GENERATED_PARENTHESES, true, &Note::hide_generated_parens, &Note::set_hide_generated_parens);
    edit_field(note, Pid::HAS_PARENTHESES, true, &Note::has_parentheses_flag, &Note::set_parentheses_flag);
}

void mutate_bend_amount(GuitarBend &bend, int amount) {
    edit_field(bend, Pid::GUITAR_BEND_AMOUNT, amount, &GuitarBend::bend_amount_in_quarter_tones,
               &GuitarBend::set_bend_amount_in_quarter_tones);
}

void mutate_trill_type(Trill &trill, TrillType type) {
    edit_field(trill, Pid::TRILL_TYPE, type, &Trill::trill_type, &Trill::set_trill_type);
}

void mutate_rest_gap(Rest &rest, bool gap) { edit_field(rest, Pid::GAP, gap, &Rest::is_gap, &Rest::set_gap); }

void reset_rest_beam_mode(Rest &rest) { edit_field(rest, Pid::BEAM_MODE, BeamMode::AUTO, &Rest::beam_mode, &Rest::set_beam_mode); }

void mutate_chordrest_duration(ChordRest &cr, Fraction length) {
    edit_field(cr, Pid::DURATION, length, &ChordRest::raw_ticks, &ChordRest::set_ticks);
}

void mutate_chordrest_duration_type(ChordRest &cr, DurationTypeWithDots duration) {
    edit_linked(
        cr, Pid::DURATION_TYPE_WITH_DOTS,
        [&](const ChordRest &target) { return target.actual_duration_type().type_with_dots() == duration; },
        [&](ChordRest &target) {
            target.set_duration_type(duration);
            target.trigger_layout();
        });
}

void init_tuplet_display(Tuplet &tuplet, TupletNumberType number, TupletBracketType bracket) {
    const auto flags = [&](auto value, Sid style) {
        return value == decltype(value)(tuplet.style().style_i(style)) ? PropertyFlags::STYLED : PropertyFlags::UNSTYLED;
    };
    tuplet.set_number_type(number);
    tuplet.set_property_flags(Pid::NUMBER_TYPE, flags(number, Sid::TUPLET_NUMBER_TYPE));
    tuplet.set_bracket_type(bracket);
    tuplet.set_property_flags(Pid::BRACKET_TYPE, flags(bracket, Sid::TUPLET_BRACKET_TYPE));
}

void mutate_measure_timesig(Measure &measure, Fraction signature) {
    edit_field(measure, Pid::TIMESIG_NOMINAL, signature, &Measure::timesig, &Measure::set_timesig);
}

void mutate_measure_ticks(Measure &measure, Fraction length) {
    edit_field(measure, Pid::TIMESIG_ACTUAL, length, &Measure::ticks, &Measure::set_ticks);
}

void mutate_measure_number_mode(Measure &measure, MeasureNumberMode mode) {
    edit_field(measure, Pid::MEASURE_NUMBER_MODE, mode, &Measure::measure_number_mode, &Measure::set_measure_number_mode);
}

void mutate_exclude_from_numbering(Measure &measure, bool exclude) {
    edit_linked(
        measure, Pid::EXCLUDE_FROM_NUMBERING, [&](const Measure &bar) { return bar.exclude_from_numbering() == exclude; },
        [&](Measure &bar) {
            bar.set_exclude_from_numbering(exclude);
            bar.trigger_layout_all();
        });
}

void mutate_repeat_start(Measure &measure, bool repeat) {
    if (measure.repeat_start() == repeat) return;
    if (auto *cover = measure.covering_mm_rest_or_this(); cover != &measure) mutate_repeat_start(*cover, repeat);
    edit_linked(
        measure, Pid::REPEAT_START, [&](const Measure &bar) { return bar.repeat_start() == repeat; },
        [&](Measure &bar) {
            bar.set_repeat_start(repeat);
            bar.score()->invalidate_repeat_list();
            bar.trigger_layout();
        });
}

void mutate_repeat_end(Measure &measure, bool repeat) {
    if (measure.repeat_end() == repeat) return;
    if (auto *cover = measure.covering_mm_rest_or_this(); cover != &measure) mutate_repeat_end(*cover, repeat);
    edit_linked(
        measure, Pid::REPEAT_END, [&](const Measure &bar) { return bar.repeat_end() == repeat; },
        [&](Measure &bar) {
            bar.set_repeat_end(repeat);
            bar.score()->invalidate_repeat_list();
            bar.trigger_layout();
        });
}

void mutate_repeat_count(Measure &measure, int count) {
    edit_linked(
        measure, Pid::REPEAT_COUNT, [&](const Measure &bar) { return bar.repeat_count() == count; },
        [&](Measure &bar) {
            bar.set_repeat_count(count);
            bar.score()->invalidate_repeat_list();
            bar.score()->update_play_count_text(&bar);
            bar.trigger_layout();
        });
}

void hide_play_count_text(PlayCountText &text) {
    edit_field(text, Pid::PLAY_COUNT_TEXT_SETTING, AutoCustomHide::HIDE, &PlayCountText::play_count_text_setting,
               &PlayCountText::set_play_count_text_setting);
}

void mutate_barline_type(BarLine &line, BarLineType type) {
    if (line.segment() && line.segment()->segment_type() != SegmentType::BAR_LINE) {
        loia::ignore = line.score()->change_bar_line_type(&line, type, true, true);
        return;
    }
    edit_linked(
        line, Pid::BARLINE_TYPE, [&](const BarLine &target) { return target.bar_line_type() == type; },
        [&](BarLine &target) { apply_barline_type(target, type); });
}

void mutate_local_barline(BarLine &line, BarLineType type, bool generated) {
    // The caller visits each staff. Set GENERATED on both sides of the type change,
    // which itself clears the flag.
    write_generated(line, generated, PropertyFlags::NOSTYLE);
    record_edit(line, Pid::BARLINE_TYPE);
    apply_barline_type(line, type);
    line.set_property_flags(Pid::BARLINE_TYPE, PropertyFlags::NOSTYLE);
    write_generated(line, generated, PropertyFlags::NOSTYLE);
}

void mutate_spanner_tick(Spanner &line, Fraction tick) {
    edit_linked(
        line, Pid::SPANNER_TICK, [&](const Spanner &target) { return target.tick_impl().identical(tick); },
        [&](Spanner &target) {
            if (target.is_ottava()) {
                target.set_tick(tick);
                target.staff()->update_ottava();
                target.trigger_layout();
            } else
                target.apply_start_tick(tick);
        });
}

void mutate_spanner_span(Spanner &line, Fraction length) {
    edit_linked(
        line, Pid::SPANNER_TICKS, [&](const Spanner &target) { return target.ticks().identical(length); },
        [&](Spanner &target) { apply_span(target, length); });
}

void mutate_local_spanner_span(Spanner &line, Fraction length) {
    record_edit(line, Pid::SPANNER_TICKS);
    apply_span(line, length);
    line.set_property_flags(Pid::SPANNER_TICKS, PropertyFlags::NOSTYLE);
}

void mark_keysig_authored(KeySig &sig) {
    if (sig.generated()) clear_generated(sig, sig.property_flags(Pid::GENERATED));
}

void mutate_bracket_column(BracketItem &item, loia::usize column) {
    if (item.column() == column) return;
    auto *score = item.score();
    prepare_bracket_edit(item, Pid::BRACKET_COLUMN);
    EditStaffBrackets::change_bracket_column(score, item.start_staff_idx(), item.column(), column);
    score->set_layout_all();
}

void mutate_bracket_span(BracketItem &item, loia::usize span) {
    if (item.bracket_span() == span) return;
    prepare_bracket_edit(item, Pid::BRACKET_SPAN);
    item.set_bracket_span(span);
    item.score()->set_layout_all();
}

void mutate_timesig_courtesy(TimeSig &sig, bool value) {
    edit_linked(
        sig, Pid::SHOW_COURTESY, [&](const TimeSig &target) { return target.show_courtesy_sig() == value; },
        [&](TimeSig &target) {
            if (target.generated()) return;
            target.set_show_courtesy_sig(value);
            target.trigger_layout_all();
        });
}

void mutate_timesig_sig(TimeSig &sig, Fraction value) {
    edit_signature(
        sig, Pid::TIMESIG, [&](const TimeSig &target) { return target.sig().identical(value); },
        [&](TimeSig &target) { target.set_sig(value); });
}

void mutate_timesig_type(TimeSig &sig, TimeSigType value) {
    edit_signature(
        sig, Pid::TIMESIG_TYPE, [&](const TimeSig &target) { return target.time_sig_type() == value; },
        [&](TimeSig &target) { target.set_time_sig_type(value); });
}

void mutate_timesig_numerator(TimeSig &sig, const loia::String &value) {
    edit_signature(
        sig, Pid::NUMERATOR_STRING, [&](const TimeSig &target) { return target.numerator_string() == value; },
        [&](TimeSig &target) { target.set_numerator_string(value); });
}

void mutate_timesig_denominator(TimeSig &sig, const loia::String &value) {
    edit_signature(
        sig, Pid::DENOMINATOR_STRING, [&](const TimeSig &target) { return target.denominator_string() == value; },
        [&](TimeSig &target) { target.set_denominator_string(value); });
}

void mutate_timesig_stretch(TimeSig &sig, Fraction value) {
    edit_signature(
        sig, Pid::TIMESIG_STRETCH, [&](const TimeSig &target) { return target.stretch().identical(value); },
        [&](TimeSig &target) { target.set_stretch(value); });
}

void mutate_timesig_groups(TimeSig &sig, const GroupNodes &value) {
    edit_signature(
        sig, Pid::GROUP_NODES, [&](const TimeSig &target) { return target.groups().nodes() == value; },
        [&](TimeSig &target) { target.set_groups(value); });
}

} // namespace engrave::score
