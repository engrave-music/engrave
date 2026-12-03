// SPDX-License-Identifier: GPL-3.0-only
#include "score_semantic.h"

#include <string>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/math.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "engraving/dom/accidental.h"
#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/bracket.h"
#include "engraving/dom/breath.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/fermata.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/gradualtempochange.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurerepeat.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ottava.h"
#include "engraving/dom/part.h"
#include "engraving/dom/playtechannotation.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slurtie.h"
#include "engraving/dom/spacer.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/symbol.h"
#include "engraving/dom/tapping.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/tempotimeline.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/textlinebase.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/trill.h"
#include "engraving/dom/tripletfeel.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/vibrato.h"
#include "engraving/dom/volta.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"

using namespace mu::engraving;
using json = music::Json;

namespace music {
namespace {

std::string str(const muse::String &value) { return value.to_std_string(); }

std::string str(muse::AsciiStringView value) { return std::string(value.ascii(), value.size()); }

// Instrument names are stored as rich text; formatting tags are appearance.
std::string plain(const muse::String &rich) {
    muse::String text;
    bool tag = false;
    for (size_t i = 0; i < rich.size(); ++i) {
        const char32_t c = rich.at(i).unicode();
        if (c == U'<')
            tag = true;
        else if (c == U'>')
            tag = false;
        else if (!tag)
            text.append(rich.at(i));
    }
    return TextBase::un_escape(text).to_std_string();
}

std::string fraction(const Fraction &f) {
    const loia::String s = loia::format("{}/{}", f.numerator(), f.denominator());
    return std::string(s.data(), s.size());
}

// Same names as the MSCX grace tags parsed by tests/integration/test_roundtrip.py.
const char *grace_kind(NoteType type) {
    switch (type) {
        case NoteType::NORMAL: return "none";
        case NoteType::ACCIACCATURA: return "acciaccatura";
        case NoteType::APPOGGIATURA: return "appoggiatura";
        case NoteType::GRACE4: return "grace4";
        case NoteType::GRACE16: return "grace16";
        case NoteType::GRACE32: return "grace32";
        case NoteType::GRACE8_AFTER: return "grace8after";
        case NoteType::GRACE16_AFTER: return "grace16after";
        case NoteType::GRACE32_AFTER: return "grace32after";
        default: return "invalid";
    }
}

const char *staff_group(StaffGroup group) {
    switch (group) {
        case StaffGroup::STANDARD: return "pitched";
        case StaffGroup::PERCUSSION: return "percussion";
        case StaffGroup::TAB: return "tablature";
        case StaffGroup::JIANPU: return "jianpu";
    }
    return "unknown";
}

std::string canonical_subtype(const EngravingItem *item) {
    if (item->is_spanner_segment()) {
        item = to_spanner_segment(item)->spanner();
        if (!item) return {};
    }
    if (item->is_slur_tie()) {
        switch (to_slur_tie(item)->style_type()) {
            case SlurStyleType::SOLID: return "solid";
            case SlurStyleType::DOTTED: return "dotted";
            case SlurStyleType::DASHED: return "dashed";
            case SlurStyleType::WIDE_DASHED: return "wide-dashed";
            case SlurStyleType::UNDEFINED: return "undefined";
        }
        return {};
    }
    switch (item->type()) {
        case ElementType::ACCIDENTAL: return str(SymNames::name_for_sym_id(to_accidental(item)->sym_id()));
        case ElementType::ARPEGGIO:
        case ElementType::CHORD_BRACKET: return str(TConv::to_xml(to_arpeggio(item)->arpeggio_type()));
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT: return str(SymNames::name_for_sym_id(to_articulation(item)->sym_id()));
        case ElementType::BAR_LINE: return str(TConv::to_xml(to_bar_line(item)->bar_line_type()));
        case ElementType::BRACKET: return str(TConv::to_xml(to_bracket(item)->bracket_type()));
        case ElementType::BREATH: return str(SymNames::name_for_sym_id(to_breath(item)->sym_id()));
        case ElementType::CHORDLINE: return str(TConv::to_xml(to_chord_line(item)->chord_line_type()));
        case ElementType::CLEF: return str(TConv::to_xml(to_clef(item)->clef_type()));
        case ElementType::DYNAMIC: return str(TConv::to_xml(to_dynamic(item)->dynamic_type()));
        case ElementType::FERMATA: return str(SymNames::name_for_sym_id(to_fermata(item)->sym_id()));
        case ElementType::GLISSANDO: return str(TConv::to_xml(to_glissando(item)->glissando_type()));
        case ElementType::GRADUAL_TEMPO_CHANGE: return str(TConv::to_xml(to_gradual_tempo_change(item)->tempo_change_type()));
        case ElementType::HAIRPIN:
            switch (to_hairpin(item)->hairpin_type()) {
                case HairpinType::CRESC_HAIRPIN: return "crescendo";
                case HairpinType::DIM_HAIRPIN: return "diminuendo";
                case HairpinType::CRESC_LINE: return "crescendo_line";
                case HairpinType::DIM_LINE: return "diminuendo_line";
                case HairpinType::INVALID: return "invalid";
            }
            return {};
        case ElementType::HARMONY:
            switch (to_harmony(item)->harmony_type()) {
                case HarmonyType::STANDARD: return "standard";
                case HarmonyType::ROMAN: return "roman";
                case HarmonyType::NASHVILLE: return "nashville";
            }
            return {};
        case ElementType::JUMP:
            switch (to_jump(item)->jump_type()) {
                case JumpType::DC: return "dc";
                case JumpType::DC_AL_FINE: return "dcalfine";
                case JumpType::DC_AL_CODA: return "dcalcoda";
                case JumpType::DS_AL_CODA: return "dsalcoda";
                case JumpType::DS_AL_FINE: return "dsalfine";
                case JumpType::DS: return "ds";
                case JumpType::DC_AL_DBLCODA: return "dcaldblcoda";
                case JumpType::DS_AL_DBLCODA: return "dsaldblcoda";
                case JumpType::DSS: return "dss";
                case JumpType::DSS_AL_CODA: return "dssalcoda";
                case JumpType::DSS_AL_DBLCODA: return "dssaldblcoda";
                case JumpType::DSS_AL_FINE: return "dssalfine";
                case JumpType::USER: return "user";
            }
            return {};
        case ElementType::KEYSIG: {
            const KeySig *key = to_key_sig(item);
            if (key->is_atonal()) return "atonal";
            if (key->is_custom()) return "custom";
            return str(TConv::to_xml(key->key()));
        }
        case ElementType::LAYOUT_BREAK: return str(TConv::to_xml(to_layout_break(item)->layout_break_type()));
        case ElementType::MARKER: return str(TConv::to_xml(to_marker(item)->marker_type()));
        case ElementType::MEASURE_REPEAT: return std::to_string(to_measure_repeat(item)->num_measures());
        case ElementType::NOTE: return str(TConv::to_xml(to_note(item)->head_group()));
        case ElementType::OTTAVA: return Ottava::ottava_type_name(to_ottava(item)->ottava_type());
        case ElementType::PLAYTECH_ANNOTATION: return str(TConv::to_xml(to_play_tech_annotation(item)->technique_type()));
        case ElementType::SPACER:
            switch (to_spacer(item)->spacer_type()) {
                case SpacerType::UP: return "vspacerUp";
                case SpacerType::DOWN: return "vspacerDown";
                case SpacerType::FIXED: return "vspacerFixed";
            }
            return {};
        case ElementType::SYMBOL:
        case ElementType::HOOK:
        case ElementType::NOTEHEAD:
        case ElementType::SYSTEM_DIVIDER: return str(SymNames::name_for_sym_id(static_cast<const Symbol *>(item)->sym()));
        case ElementType::TAPPING: return str(TConv::to_xml(to_tapping(item)->hand()));
        case ElementType::TAPPING_TEXT: return str(TConv::to_xml(static_cast<const TappingText *>(item)->text_style_type()));
        case ElementType::TIMESIG: {
            const TimeSig *sig = to_time_sig(item);
            switch (sig->time_sig_type()) {
                case TimeSigType::NORMAL: return fraction(sig->sig());
                case TimeSigType::FOUR_FOUR: return str(SymNames::name_for_sym_id(SymId::TIME_SIG_COMMON));
                case TimeSigType::ALLA_BREVE: return str(SymNames::name_for_sym_id(SymId::TIME_SIG_CUT_COMMON));
                case TimeSigType::CUT_BACH: return str(SymNames::name_for_sym_id(SymId::TIME_SIG_CUT2));
                case TimeSigType::CUT_TRIPLE: return str(SymNames::name_for_sym_id(SymId::TIME_SIG_CUT3));
            }
            return {};
        }
        case ElementType::TREMOLO_SINGLECHORD: return str(TConv::to_xml(static_cast<const TremoloSingleChord *>(item)->tremolo_type()));
        case ElementType::TREMOLO_TWOCHORD: return str(TConv::to_xml(static_cast<const TremoloTwoChord *>(item)->tremolo_type()));
        case ElementType::TRILL: return str(TConv::to_xml(to_trill(item)->trill_type()));
        case ElementType::TRIPLET_FEEL:
            switch (to_triplet_feel(item)->get_triplet_feel_type()) {
                case TripletFeelType::NONE: return "None";
                case TripletFeelType::TRIPLET_8TH: return "Triplet8th";
                case TripletFeelType::TRIPLET_16TH: return "Triplet16th";
                case TripletFeelType::DOTTED_8TH: return "Dotted8th";
                case TripletFeelType::DOTTED_16TH: return "Dotted16th";
                case TripletFeelType::SCOTTISH_8TH: return "Scottish8th";
                case TripletFeelType::SCOTTISH_16TH: return "Scottish16th";
            }
            return {};
        case ElementType::VIBRATO: return str(TConv::to_xml(to_vibrato(item)->vibrato_type()));
        default:
            if (item->is_text_base()) return str(TConv::to_xml(to_text_base(item)->text_style_type()));
            return {};
    }
}

loia::JsonObject text_item(const EngravingItem *item) {
    loia::JsonObject out;
    out.set("type", str(TConv::to_xml(item->type())));
    out.set("tick", item->tick().ticks());
    out.set("track", static_cast<int>(item->track()));
    // The schema stores a dynamic's subtype in its dedicated field.
    if (!item->is_dynamic()) {
        const std::string sub = canonical_subtype(item);
        if (!sub.empty()) {
            out.set("subtype", sub);
        }
    }
    // Dynamics render as SMuFL glyphs; their kind is recorded below instead.
    if (item->is_text_base() && !item->is_dynamic()) {
        out.set("text", str(to_text_base(item)->plain_text()));
    }
    if (item->is_tempo_text()) {
        // Quarter-note BPM rounded like test_roundtrip.py rounds <tempo> (beats per second there).
        out.set("bpm", loia::round(to_tempo_text(item)->tempo().val * 60.0 * 1e4) / 1e4);
    } else if (item->is_dynamic()) {
        out.set("dynamic", canonical_subtype(item));
    } else if (item->is_harmony()) {
        out.set("harmony", str(to_harmony(item)->harmony_name()));
    }
    return out;
}

// Measure-level elements (measure->el()): system-level items omit track when not
// meaningful (e.g. LayoutBreak track is unassigned -1 in 4.7.6 vs 0 in 5.0);
// staff-level items retain track to identify the staff.
loia::JsonObject measure_element_json(const EngravingItem *item) {
    loia::JsonObject out = text_item(item);
    switch (item->type()) {
        case ElementType::LAYOUT_BREAK:
            // LayoutBreak is a system-level break (line/page/section); track is not
            // meaningful (-1 in 4.7.6 vs 0 in 5.0).
            out.erase("track");
            break;
        case ElementType::STAFFTYPE_CHANGE:
            // StaffTypeChange is staff-level; track identifies the affected staff.
            break;
        case ElementType::SPACER:
            // Spacer is staff-level; track identifies the affected staff.
            break;
        case ElementType::JUMP:
        case ElementType::MARKER:
            // Repeat jumps and markers are anchored to a staff (typically track 0).
            break;
        default:
            // Other system-level elements without a meaningful staff omit track.
            if (item->system_flag() && !item->flag(ElementFlag::ON_STAFF)) {
                out.erase("track");
            }
            break;
    }
    return out;
}

loia::JsonObject note_json(const Note *note) {
    loia::JsonObject out;
    out.set("pitch", note->pitch());
    out.set("tpc1", note->tpc1());
    out.set("tpc2", note->tpc2());
    out.set("head", str(TConv::to_xml(note->head_group())));
    out.set("headType", str(TConv::to_xml(note->head_type())));
    if (note->fret() >= 0 || note->string() >= 0) {
        out.set("fret", note->fret());
        out.set("string", note->string());
    }
    if (note->ghost()) {
        out.set("ghost", true);
    }
    if (!note->play()) {
        out.set("play", false);
    }
    if (const Tie *tie = note->tie_for()) {
        if (tie->type() == ElementType::LAISSEZ_VIB) {
            out.set("laissezVib", true);
        } else if (const Note *end = tie->end_note()) {
            out.set("tieTo", json_array_of(end->tick().ticks(), static_cast<int>(end->track()), end->pitch()));
        } else {
            out.set("tieTo", nullptr); // partial tie (e.g. into a volta)
        }
    }
    loia::JsonArray fingerings;
    loia::JsonArray elements; // symbols, bends, note-attached text, ...
    for (const EngravingItem *e : const_cast<Note *>(note)->el()) {
        if (e->is_fingering()) {
            fingerings.push_back(str(to_text_base(e)->plain_text()));
        } else if (!e->generated()) {
            loia::JsonObject item = text_item(e);
            item.erase("tick");
            item.erase("track");
            elements.push_back(loia::move(item));
        }
    }
    if (!fingerings.empty()) {
        out.set("fingerings", loia::move(fingerings));
    }
    if (!elements.empty()) {
        out.set("elements", loia::move(elements));
    }
    return out;
}

loia::JsonObject chord_rest_json(const ChordRest *cr) {
    loia::JsonObject out;
    out.set("kind", cr->is_chord() ? "chord" : cr->is_measure_repeat() ? "measureRepeat" : "rest");
    out.set("tick", cr->tick().ticks());
    out.set("ticks", cr->is_chord() && to_chord(cr)->is_grace() ? 0 : cr->actual_ticks().ticks());
    out.set("duration", str(TConv::to_xml(cr->duration_type().type())));
    if (cr->dots()) {
        out.set("dots", cr->dots());
    }
    if (const Tuplet *tuplet = cr->tuplet()) {
        out.set("tuplet", fraction(tuplet->ratio()));
    }
    if (cr->is_chord()) {
        const Chord *chord = to_chord(cr);
        out.set("grace", grace_kind(chord->note_type()));
        loia::JsonArray notes;
        for (const Note *note : chord->notes()) {
            notes.push_back(note_json(note));
        }
        out.set("notes", loia::move(notes));
        loia::JsonArray articulations;
        for (const Articulation *a : chord->articulations()) {
            if (a->is_tapping()) {
                articulations.push_back("tapping:" + str(TConv::to_xml(to_tapping(a)->hand())));
            } else if (a->text_type() != ArticulationTextType::NO_TEXT) {
                articulations.push_back(str(TConv::to_xml(a->text_type())));
            } else {
                articulations.push_back(str(SymNames::name_for_sym_id(static_cast<SymId>(a->canonical_subtype()))));
            }
        }
        if (!articulations.empty()) {
            out.set("articulations", loia::move(articulations));
        }
        // Chord lines, arpeggios, tremolos, stems set by the user.
        loia::JsonArray elements;
        for (const EngravingItem *e : const_cast<Chord *>(chord)->el()) {
            if (!e->generated()) {
                elements.push_back(str(TConv::to_xml(e->type())) + ":" + canonical_subtype(e));
            }
        }
        if (chord->arpeggio()) {
            elements.push_back("Arpeggio:" + canonical_subtype(chord->arpeggio()));
        }
        if (chord->tremolo_single_chord()) {
            elements.push_back("TremoloSingleChord:" + canonical_subtype(chord->tremolo_single_chord()));
        }
        if (chord->tremolo_two_chord()) {
            elements.push_back("TremoloTwoChord:" + canonical_subtype(chord->tremolo_two_chord()));
        }
        if (!elements.empty()) {
            out.set("elements", loia::move(elements));
        }
        if (chord->stem_direction() != DirectionV::AUTO) {
            out.set("stemDirection", str(TConv::to_xml(chord->stem_direction())));
        }
    } else if (!to_rest(cr)->visible()) {
        out.set("visible", false);
    }
    loia::JsonArray lyrics;
    for (const Lyrics *l : cr->lyrics()) {
        lyrics.push_back(json_array_of(l->verse(), str(l->plain_text())));
    }
    if (!lyrics.empty()) {
        out.set("lyrics", loia::move(lyrics));
    }
    return out;
}

loia::JsonObject spanner_json(const Spanner *sp) {
    loia::JsonObject out;
    out.set("type", str(TConv::to_xml(sp->type())));
    out.set("tick", sp->tick().ticks());
    out.set("tick2", sp->tick2().ticks());
    out.set("track", static_cast<int>(sp->track()));
    out.set("track2", static_cast<int>(sp->track2()));
    const std::string sub = canonical_subtype(sp);
    if (!sub.empty()) {
        out.set("subtype", sub);
    }
    out.set("anchor", static_cast<int>(sp->anchor()));
    if (sp->is_volta()) {
        loia::JsonArray endings;
        for (const int ending : to_volta(sp)->endings()) {
            endings.push_back(ending);
        }
        out.set("endings", loia::move(endings));
    }
    if (sp->is_text_line_base()) {
        const std::string begin = str(to_text_line_base(sp)->begin_text());
        if (!begin.empty()) {
            out.set("beginText", begin);
        }
    }
    return out;
}

loia::JsonObject part_json(const Part *part) {
    loia::JsonObject out;
    out.set("id", part->id().to_std_string());
    out.set("partName", plain(part->part_name()));
    out.set("longName", plain(part->long_name()));
    out.set("shortName", plain(part->short_name()));
    out.set("instrumentId", str(part->instrument_id()));
    out.set("show", part->show());
    const Interval transpose = part->instrument()->transpose();
    out.set("transpose", json_array_of(transpose.chromatic, transpose.diatonic));
    loia::JsonArray staves;
    for (const Staff *staff : part->staves()) {
        const StaffType *type = staff->staff_type(Fraction(0, 1));
        staves.push_back(json_obj({{"index", static_cast<int>(staff->idx())},
                                   {"group", staff_group(type->group())},
                                   {"lines", type->lines()},
                                   {"invisible", type->invisible()}}));
    }
    out.set("staves", loia::move(staves));
    return out;
}

// Annotation and spanner containers keep insertion order, which a save and
// reload does not preserve; order by position, then by content.
void sort_items(loia::JsonArray &values) {
    if (values.size() <= 1) return;

    struct KeyedItem {
        int tick;
        int track;
        loia::String dumped;
        json value;
    };

    loia::Vec<KeyedItem> keyed;
    keyed.reserve(values.size());
    for (auto &value : values) {
        keyed.push_back(
            {json_value<int>(value, "tick", 0), json_value<int>(value, "track", 0), music::dump_json(value), loia::move(value)});
    }
    loia::sort(keyed.begin(), keyed.end(), [](const KeyedItem &a, const KeyedItem &b) noexcept {
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.track != b.track) return a.track < b.track;
        return a.dumped < b.dumped;
    });
    for (loia::usize i = 0; i < keyed.size(); ++i) {
        values[i] = loia::move(keyed[i].value);
    }
}

// Musical content of one score (master or excerpt).
loia::JsonObject score_body(Score *score) {
    loia::JsonObject out;
    loia::JsonArray parts;
    for (const Part *part : score->parts()) {
        parts.push_back(part_json(part));
    }
    out.set("parts", loia::move(parts));

    loia::JsonArray measures;
    loia::JsonArray signatures; // clefs, key and time signatures per staff
    loia::JsonArray annotations;
    loia::JsonArray segment_elements;
    const size_t nstaves = score->nstaves();
    loia::Vec<loia::Array<loia::JsonArray, ::mu::engraving::voices>> staff_events;
    staff_events.resize(nstaves);

    for (const Measure *m = score->first_measure(); m; m = m->next_measure()) {
        loia::JsonObject measure;
        measure.set("tick", m->tick().ticks());
        measure.set("ticks", m->ticks().ticks());
        measure.set("timesig", fraction(m->timesig()));
        measure.set("startRepeat", m->repeat_start());
        measure.set("endRepeat", m->repeat_end() ? m->repeat_count() : 0);
        if (m->flag(ElementFlag::EXCLUDE_FROM_NUMBERING)) {
            // 5.0 renamed the "irregular" measure flag (Pid::IRREGULAR) to this.
            measure.set("irregular", true);
        }
        loia::JsonArray elements;
        for (const EngravingItem *e : const_cast<Measure *>(m)->el()) {
            if (!e->generated()) {
                elements.push_back(measure_element_json(e));
            }
        }
        if (!elements.empty()) {
            sort_items(elements);
            measure.set("elements", loia::move(elements));
        }
        measures.push_back(loia::move(measure));

        for (const Segment *seg = m->first(); seg; seg = seg->next()) {
            for (const EngravingItem *a : seg->annotations()) {
                if (!a->generated()) {
                    annotations.push_back(text_item(a));
                }
            }
            for (size_t track = 0; track < nstaves * ::mu::engraving::voices; ++track) {
                const EngravingItem *e = seg->element(static_cast<track_idx_t>(track));
                if (!e || e->generated()) {
                    continue;
                }
                const size_t staff = track / ::mu::engraving::voices;
                if (e->is_chord_rest()) {
                    const ChordRest *cr = to_chord_rest(e);
                    loia::JsonArray &voice = staff_events[staff][track % ::mu::engraving::voices];
                    if (cr->is_chord()) {
                        for (const Chord *g : to_chord(cr)->grace_notes_before()) {
                            voice.push_back(chord_rest_json(g));
                        }
                    }
                    voice.push_back(chord_rest_json(cr));
                    if (cr->is_chord()) {
                        for (const Chord *g : to_chord(cr)->grace_notes_after()) {
                            voice.push_back(chord_rest_json(g));
                        }
                    }
                } else if (e->is_clef()) {
                    signatures.push_back(json_obj({{"type", "Clef"},
                                                   {"tick", seg->tick().ticks()},
                                                   {"staff", staff},
                                                   {"value", str(TConv::to_xml(to_clef(e)->clef_type()))}}));
                } else if (e->is_key_sig()) {
                    const KeySig *k = to_key_sig(e);
                    signatures.push_back(json_obj({{"type", "KeySig"},
                                                   {"tick", seg->tick().ticks()},
                                                   {"staff", staff},
                                                   {"value", static_cast<int>(k->concert_key())},
                                                   {"key", static_cast<int>(k->key())}}));
                } else if (e->is_time_sig()) {
                    signatures.push_back(json_obj({{"type", "TimeSig"},
                                                   {"tick", seg->tick().ticks()},
                                                   {"staff", staff},
                                                   {"value", fraction(to_time_sig(e)->sig())}}));
                } else {
                    // Breaths, user barlines, ambitus, ...
                    segment_elements.push_back(text_item(e));
                }
            }
        }
    }
    loia::JsonArray events; // [staff][voice] -> chord/rest list
    events.reserve(nstaves);
    for (size_t s = 0; s < nstaves; ++s) {
        loia::JsonArray staff_arr;
        staff_arr.reserve(::mu::engraving::voices);
        for (size_t v = 0; v < ::mu::engraving::voices; ++v) {
            staff_arr.push_back(loia::move(staff_events[s][v]));
        }
        events.push_back(loia::move(staff_arr));
    }
    out.set("measures", loia::move(measures));
    out.set("signatures", loia::move(signatures));
    out.set("events", loia::move(events));
    sort_items(annotations);
    out.set("annotations", loia::move(annotations));
    out.set("segmentElements", loia::move(segment_elements));

    loia::JsonArray spanners;
    for (const auto &entry : score->spanner_map().map()) {
        const Spanner *sp = entry.second;
        if (!sp->generated()) {
            spanners.push_back(spanner_json(sp));
        }
    }
    sort_items(spanners);
    out.set("spanners", loia::move(spanners));
    return out;
}

} // namespace

json semantic_dump(MasterScore *score) {
    loia::JsonObject out;
    out.set("schema", 1);
    loia::JsonObject meta;
    for (const auto &[name, value] : score->meta_tags()) {
        if (name != u"creationDate" && name != u"platform") {
            meta.set(str(name), str(value));
        }
    }
    out.set("metadata", loia::move(meta));

    // 5.0 derives tempo from an automation curve; the flattened timeline is the
    // replacement for the 4.x TempoMap it replaced: one point per tempo marking,
    // per resampled gradual-change step and per pause, keyed by score tick.
    loia::JsonArray tempo;
    for (const TempoTimePoint &point : score->tempo_timeline(false).points()) {
        tempo.push_back(json_array_of(point.utick, loia::round(point.bps * 60.0 * 1e4) / 1e4));
    }
    out.set("tempoMap", loia::move(tempo));

    score->set_expand_repeats(true);
    loia::JsonArray playback;
    for (const RepeatSegment *rs : score->repeat_list()) {
        playback.push_back(json_array_of(rs->tick, rs->len(), rs->utick));
    }
    out.set("playbackOrder", loia::move(playback));

    merge_object(out, score_body(score));

    loia::JsonArray excerpts;
    for (const Excerpt *excerpt : score->excerpts()) {
        loia::JsonObject e;
        e.set("name", str(excerpt->name()));
        loia::JsonArray part_ids;
        for (const Part *p : excerpt->parts()) {
            part_ids.push_back(p->id().to_std_string());
        }
        e.set("partIds", loia::move(part_ids));
        if (Score *es = excerpt->excerpt_score()) {
            e.set("score", score_body(es));
        }
        excerpts.push_back(loia::move(e));
    }
    out.set("excerpts", loia::move(excerpts));
    return Json(loia::move(out));
}

} // namespace music
