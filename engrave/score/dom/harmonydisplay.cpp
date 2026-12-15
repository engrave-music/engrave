module engrave.score.dom:impl_harmonydisplay;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :lyrics_harmony;
import :staff;
import :score;

// SPDX-License-Identifier: GPL-3.0-only

using namespace engrave::score;

namespace {
using Action = Harmony::DisplayAction;
using Kind = Action::Kind;

struct DisplayBuilder {
    const Harmony &harmony;
    Key source_key;
    loia::Vec<Action> actions;
    int tpc = Tpc::TPC_INVALID;
    NoteSpellingType spelling = NoteSpellingType::STANDARD;
    NoteCaseType note_case = NoteCaseType::AUTO;
    double scale = 1.0;

    void text(loia::String value, int font_idx = 0, bool literal = false) {
        actions.push_back({Kind::TEXT, {}, value, font_idx, scale, literal});
    }

    void action(const RenderAction &command) {
        const ChordList *list = harmony.score()->chord_list();
        switch (command.action_type()) {
            case RenderAction::RenderActionType::SET: {
                const auto &set = command.as<RenderActionSet>();
                const ChordSymbol symbol = list->symbol(set.text());
                actions.push_back(
                    {Kind::SET, command, symbol.is_valid() ? symbol.value : set.text(), symbol.is_valid() ? symbol.font_idx : 0, scale});
                break;
            }
            case RenderAction::RenderActionType::NOTE: {
                if (!tpc_is_valid(tpc)) break;
                loia::String note;
                AccidentalVal accidental;
                if (harmony.harmony_type() == HarmonyType::STANDARD) {
                    tpc2name(tpc, spelling, note_case, note, accidental);
                } else if (harmony.harmony_type() == HarmonyType::NASHVILLE) {
                    loia::String acc;
                    tpc2_function(tpc, source_key, acc, note);
                }
                if (note.empty()) break;
                ChordSymbol symbol = list->symbol("note" + note);
                if (!symbol.is_valid()) symbol = list->symbol(note);
                text(symbol.is_valid() ? symbol.value : note, symbol.is_valid() ? symbol.font_idx : 0);
                break;
            }
            case RenderAction::RenderActionType::ACCIDENTAL: {
                if (!tpc_is_valid(tpc)) break;
                loia::String note, acc;
                if (harmony.harmony_type() == HarmonyType::STANDARD) {
                    tpc2name(tpc, spelling, note_case, note, acc);
                } else if (harmony.harmony_type() == HarmonyType::NASHVILLE) {
                    tpc2_function(tpc, source_key, acc, note);
                }
                if (acc.empty()) break;
                const ChordToken token = list->token(acc, ChordTokenClass::ACCIDENTAL);
                if (token.is_valid()) {
                    for (const auto &child : token.render_list) action(child);
                    break;
                }
                loia::String context = tpc == Tpc::TPC_B_B && spelling == NoteSpellingType::GERMAN ? "german_B" : "accidental";
                ChordSymbol symbol = list->symbol(context + acc);
                if (!symbol.is_valid()) symbol = list->symbol(acc);
                text(symbol.is_valid() ? symbol.value : note, symbol.is_valid() ? symbol.font_idx : 0);
                break;
            }
            case RenderAction::RenderActionType::SCALE: scale *= command.as<RenderActionScale>().scale(); break;
            case RenderAction::RenderActionType::PAREN: actions.push_back({Kind::PAREN, command}); break;
            default: actions.push_back({Kind::COMMAND, command, {}, 0, scale}); break;
        }
    }

    void render(const loia::Vec<RenderAction> &commands, int pitch, NoteSpellingType note_spelling = NoteSpellingType::STANDARD,
                NoteCaseType note_case_value = NoteCaseType::AUTO, double mag = 1.0) {
        tpc = pitch;
        spelling = note_spelling;
        note_case = note_case_value;
        scale = mag;
        actions.push_back({Kind::RESET});
        for (const auto &command : commands) action(command);
    }

    void single(const HarmonyInfo *info, int root, int bass) {
        const ChordList *list = info->chord_list();
        if (!list) return;
        const auto &style = harmony.style();
        const auto spelling = style.style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();
        const auto root_case = harmony.root_render_case(info);
        const auto bass_case = harmony.bass_render_case();
        const ChordDescription *description = info->descr();
        const bool stacked = style.style_b(Sid::VERTICALLY_STACK_MODIFIERS) && !harmony.do_not_stack_modifiers();
        if (harmony.harmony_type() == HarmonyType::STANDARD && tpc_is_valid(root)) {
            render(list->render_list_root, root, spelling, root_case);
            if (description) render(stacked ? description->render_list_stacked : description->render_list, 0);
        } else if (harmony.harmony_type() == HarmonyType::NASHVILLE && tpc_is_valid(root)) {
            render(list->render_list_function, root, spelling, bass_case);
            actions.push_back({Kind::NOMINAL_ADJUST});
            if (description) render(stacked ? description->render_list_stacked : description->render_list, 0);
        } else {
            text(info->text_name(), 0, true);
        }
        if (tpc_is_valid(bass)) {
            const auto &commands = style.style_b(Sid::CHORD_BASS_NOTE_STAGGER) ? list->render_list_bass_offset : list->render_list_bass;
            const loia::String name = info->text_name();
            const bool is69 = name.contains("69") || name.contains("6,9") || name.contains("6/9");
            const bool modifier_stack = stacked && info->parsed_chord() && info->parsed_chord()->modifier_list().size() > 1;
            if (modifier_stack || is69)
                render(loia::Vec<RenderAction>::of(RenderAction::move(0.05, 0.0)), bass, spelling, bass_case, harmony.bass_scale());
            render(commands, bass, spelling, bass_case, harmony.bass_scale());
        }
    }

    void chord(const HarmonyInfo *info) {
        const auto &style = harmony.style();
        const int root = info->root_tpc(), bass = info->bass_tpc();
        const auto display = static_cast<DisplayCapoChordType>(style.style_v(Sid::DISPLAY_CAPO_CHORDS).to_int());
        if (display == DisplayCapoChordType::BOTH || display == DisplayCapoChordType::CONCERT) single(info, root, bass);
        const int capo = style.style_i(Sid::CAPO_POSITION);
        if (!capo) return;
        int capo_root = Tpc::TPC_INVALID, capo_bass = Tpc::TPC_INVALID;
        if (tpc_is_valid(root) && capo > 0 && capo < 12) {
            const int offsets[] = {0, 5, -2, 3, -4, 1, 6, -1, 4, -3, 2, -5};
            capo_root = root + offsets[capo];
            capo_bass = bass;
            if (tpc_is_valid(capo_bass)) capo_bass += offsets[capo];
            // Keep guitar roots and basses in the same enharmonic range as rendering.
            if (capo_root < 8 || (tpc_is_valid(capo_bass) && capo_bass < 6)) {
                capo_root += 12;
                if (tpc_is_valid(capo_bass)) capo_bass += 12;
            } else if (capo_root > 24 || (tpc_is_valid(capo_bass) && capo_bass > 26)) {
                capo_root -= 12;
                if (tpc_is_valid(capo_bass)) capo_bass -= 12;
            }
        }
        if (display == DisplayCapoChordType::BOTH) action(RenderAction::paren_left());
        if (display == DisplayCapoChordType::BOTH || display == DisplayCapoChordType::TRANSPOSED) single(info, capo_root, capo_bass);
        if (display == DisplayCapoChordType::BOTH) action(RenderAction::paren_right());
    }
};
} // namespace

loia::String Harmony::display_name(loia::Vec<loia::Vec<DisplayAction>> *output) const {
    const Staff *source_staff = staff();
    return harmony_display_name(*this, source_staff ? source_staff->key(tick()) : Key::INVALID, output);
}

loia::String engrave::score::harmony_display_name(const Harmony &harmony, Key source_key,
                                                  loia::Vec<loia::Vec<Harmony::DisplayAction>> *output) {
    using DisplayAction = Harmony::DisplayAction;
    const auto &chords = harmony.chords();
    loia::Vec<loia::Vec<DisplayAction>> groups;
    if (harmony.harmony_type() == HarmonyType::ROMAN) {
        if (!chords.empty())
            groups.push_back(
                loia::Vec<DisplayAction>::of(DisplayAction{DisplayAction::Kind::TEXT, {}, chords.front()->text_name(), 0, 1.0, true}));
    } else {
        for (loia::usize i = chords.size(); i-- > 0;) {
            DisplayBuilder builder{harmony, source_key};
            builder.chord(chords[i].get());
            groups.push_back(loia::move(builder.actions));
        }
    }
    loia::String name;
    for (const auto &group : groups) {
        for (const auto &action : group) {
            if (action.kind == DisplayAction::Kind::TEXT ||
                (action.kind == DisplayAction::Kind::SET && action.command.as<RenderActionSet>().render_text()))
                name += action.text;
            else if (action.kind == DisplayAction::Kind::PAREN)
                name += action.command.as<RenderActionParen>().direction() == DirectionH::LEFT ? "(" : ")";
        }
    }
    engrave::base::text_ops::replace_in_place(name, "\uE87C", "/");
    if (output) *output = loia::move(groups);
    return name;
}
