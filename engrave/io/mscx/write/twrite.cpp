module;
#include "engrave/base/macros/global.h"

module engrave.io.mscx;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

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

using namespace engrave::base;
using namespace engrave::score;
using namespace engrave::score::write;

void TWrite::write_item(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx) {
    if (xml.has_error()) [[unlikely]]
        return;
    if (item->is_layout_copy()) return;
    switch (item->type()) {
        case ElementType::ACCIDENTAL: write(item_cast<const Accidental *>(item), xml, ctx); break;
        case ElementType::AMBITUS: write(item_cast<const Ambitus *>(item), xml, ctx); break;
        case ElementType::ARPEGGIO: write(item_cast<const Arpeggio *>(item), xml, ctx); break;
        case ElementType::ARTICULATION: write(item_cast<const Articulation *>(item), xml, ctx); break;
        case ElementType::BAGPIPE_EMBELLISHMENT: write(item_cast<const BagpipeEmbellishment *>(item), xml, ctx); break;
        case ElementType::BAR_LINE: write(item_cast<const BarLine *>(item), xml, ctx); break;
        case ElementType::BEAM: write(item_cast<const Beam *>(item), xml, ctx); break;
        case ElementType::BEND: write(item_cast<const Bend *>(item), xml, ctx); break;
        case ElementType::HBOX: write(item_cast<const HBox *>(item), xml, ctx); break;
        case ElementType::VBOX: write(item_cast<const VBox *>(item), xml, ctx); break;
        case ElementType::FBOX: write(item_cast<const FBox *>(item), xml, ctx); break;
        case ElementType::TBOX: write(item_cast<const TBox *>(item), xml, ctx); break;
        case ElementType::BREATH: write(item_cast<const Breath *>(item), xml, ctx); break;
        case ElementType::CHORD: write(item_cast<const Chord *>(item), xml, ctx); break;
        case ElementType::CHORD_BRACKET: write(item_cast<const ChordBracket *>(item), xml, ctx); break;
        case ElementType::CHORDLINE: write(item_cast<const ChordLine *>(item), xml, ctx); break;
        case ElementType::CLEF: write(item_cast<const Clef *>(item), xml, ctx); break;
        case ElementType::CAPO: write(item_cast<const Capo *>(item), xml, ctx); break;
        case ElementType::DYNAMIC: write(item_cast<const Dynamic *>(item), xml, ctx); break;
        case ElementType::EXPRESSION: write(item_cast<const Expression *>(item), xml, ctx); break;
        case ElementType::FERMATA: write(item_cast<const Fermata *>(item), xml, ctx); break;
        case ElementType::FIGURED_BASS: write(item_cast<const FiguredBass *>(item), xml, ctx); break;
        case ElementType::FINGERING: write(item_cast<const Fingering *>(item), xml, ctx); break;
        case ElementType::FRET_DIAGRAM: write(item_cast<const FretDiagram *>(item), xml, ctx); break;
        case ElementType::GLISSANDO: write(item_cast<const Glissando *>(item), xml, ctx); break;
        case ElementType::GRADUAL_TEMPO_CHANGE: write(item_cast<const GradualTempoChange *>(item), xml, ctx); break;
        case ElementType::GUITAR_BEND: write(item_cast<const GuitarBend *>(item), xml, ctx); break;
        case ElementType::HAIRPIN: write(item_cast<const Hairpin *>(item), xml, ctx); break;
        case ElementType::HAMMER_ON_PULL_OFF: write(item_cast<const HammerOnPullOff *>(item), xml, ctx); break;
        case ElementType::HARMONY: write(item_cast<const Harmony *>(item), xml, ctx); break;
        case ElementType::HARMONIC_MARK: write(item_cast<const HarmonicMark *>(item), xml, ctx); break;
        case ElementType::HARP_DIAGRAM: write(item_cast<const HarpPedalDiagram *>(item), xml, ctx); break;
        case ElementType::IMAGE: write(item_cast<const Image *>(item), xml, ctx); break;
        case ElementType::INSTRUMENT_CHANGE: write(item_cast<const InstrumentChange *>(item), xml, ctx); break;
        case ElementType::JUMP: write(item_cast<const Jump *>(item), xml, ctx); break;
        case ElementType::KEYSIG: write(item_cast<const KeySig *>(item), xml, ctx); break;
        case ElementType::LAISSEZ_VIB: write(item_cast<const LaissezVib *>(item), xml, ctx); break;
        case ElementType::LAYOUT_BREAK: write(item_cast<const LayoutBreak *>(item), xml, ctx); break;
        case ElementType::LET_RING: write(item_cast<const LetRing *>(item), xml, ctx); break;
        case ElementType::LYRICS: write(item_cast<const Lyrics *>(item), xml, ctx); break;
        case ElementType::LYRICSLINE: write(item_cast<const LyricsLine *>(item), xml, ctx); break;
        case ElementType::MARKER: write(item_cast<const Marker *>(item), xml, ctx); break;
        case ElementType::MEASURE_NUMBER: write(item_cast<const MeasureNumber *>(item), xml, ctx); break;
        case ElementType::MEASURE_REPEAT: write(item_cast<const MeasureRepeat *>(item), xml, ctx); break;
        case ElementType::MMREST: write(item_cast<const MMRest *>(item), xml, ctx); break;
        case ElementType::MMREST_RANGE: write(item_cast<const MMRestRange *>(item), xml, ctx); break;
        case ElementType::NOTE: write(item_cast<const Note *>(item), xml, ctx); break;
        case ElementType::NOTEHEAD: write(item_cast<const NoteHead *>(item), xml, ctx); break;
        case ElementType::NOTELINE: write(item_cast<const NoteLine *>(item), xml, ctx); break;
        case ElementType::ORNAMENT: write(item_cast<const Ornament *>(item), xml, ctx); break;
        case ElementType::OTTAVA: write(item_cast<const Ottava *>(item), xml, ctx); break;
        case ElementType::PAGE: write(item_cast<const Page *>(item), xml, ctx); break;
        case ElementType::PALM_MUTE: write(item_cast<const PalmMute *>(item), xml, ctx); break;
        case ElementType::PARENTHESIS: write(item_cast<const Parenthesis *>(item), xml, ctx); break;
        case ElementType::PARTIAL_LYRICSLINE: write(item_cast<const PartialLyricsLine *>(item), xml, ctx); break;
        case ElementType::PARTIAL_TIE: write(item_cast<const PartialTie *>(item), xml, ctx); break;
        case ElementType::PEDAL: write(item_cast<const Pedal *>(item), xml, ctx); break;
        case ElementType::PICK_SCRAPE: write(item_cast<const PickScrape *>(item), xml, ctx); break;
        case ElementType::PLAY_COUNT_TEXT: write(item_cast<const PlayCountText *>(item), xml, ctx); break;
        case ElementType::PLAYTECH_ANNOTATION: write(item_cast<const PlayTechAnnotation *>(item), xml, ctx); break;
        case ElementType::RASGUEADO: write(item_cast<const Rasgueado *>(item), xml, ctx); break;
        case ElementType::REHEARSAL_MARK: write(item_cast<const RehearsalMark *>(item), xml, ctx); break;
        case ElementType::REST: write(item_cast<const Rest *>(item), xml, ctx); break;
        case ElementType::SEGMENT: write(item_cast<const Segment *>(item), xml, ctx); break;
        case ElementType::SLUR: write(item_cast<const Slur *>(item), xml, ctx); break;
        case ElementType::SPACER: write(item_cast<const Spacer *>(item), xml, ctx); break;
        case ElementType::STAFF_STATE: write(item_cast<const StaffState *>(item), xml, ctx); break;
        case ElementType::STAFF_TEXT: write(item_cast<const StaffText *>(item), xml, ctx); break;
        case ElementType::STAVE_SHARING_LABEL: write(item_cast<const StaveSharingLabel *>(item), xml, ctx); break;
        case ElementType::STAFFTYPE_CHANGE: write(item_cast<const StaffTypeChange *>(item), xml, ctx); break;
        case ElementType::STICKING: write(item_cast<const Sticking *>(item), xml, ctx); break;
        case ElementType::STRING_TUNINGS: write(item_cast<const StringTunings *>(item), xml, ctx); break;
        case ElementType::SYMBOL: write(item_cast<const Symbol *>(item), xml, ctx); break;
        case ElementType::FSYMBOL: write(item_cast<const FSymbol *>(item), xml, ctx); break;
        case ElementType::SYSTEM: write(item_cast<const System *>(item), xml, ctx); break;
        case ElementType::SYSTEM_DIVIDER: write(item_cast<const SystemDivider *>(item), xml, ctx); break;
        case ElementType::SYSTEM_TEXT: write(item_cast<const SystemText *>(item), xml, ctx); break;
        case ElementType::SOUND_FLAG: write(item_cast<const SoundFlag *>(item), xml, ctx); break;
        case ElementType::TAPPING: write(item_cast<const Tapping *>(item), xml, ctx); break;
        case ElementType::TEMPO_TEXT: write(item_cast<const TempoText *>(item), xml, ctx); break;
        case ElementType::TEXT: write(item_cast<const Text *>(item), xml, ctx); break;
        case ElementType::TEXTLINE: write(item_cast<const TextLine *>(item), xml, ctx); break;
        case ElementType::TIE: write(item_cast<const Tie *>(item), xml, ctx); break;
        case ElementType::TIMESIG: write(item_cast<const TimeSig *>(item), xml, ctx); break;
        case ElementType::TREMOLO_SINGLECHORD: write(item_cast<const TremoloSingleChord *>(item), xml, ctx); break;
        case ElementType::TREMOLO_TWOCHORD: write(item_cast<const TremoloTwoChord *>(item), xml, ctx); break;
        case ElementType::TREMOLOBAR: write(item_cast<const TremoloBar *>(item), xml, ctx); break;
        case ElementType::TRILL: write(item_cast<const Trill *>(item), xml, ctx); break;
        case ElementType::TUPLET: write(item_cast<const Tuplet *>(item), xml, ctx); break;
        case ElementType::VIBRATO: write(item_cast<const Vibrato *>(item), xml, ctx); break;
        case ElementType::VOLTA: write(item_cast<const Volta *>(item), xml, ctx); break;
        case ElementType::WHAMMY_BAR: write(item_cast<const WhammyBar *>(item), xml, ctx); break;
        default: {
            UNREACHABLE;
            LOGE() << "not implemented write for type: " << item->type_name();
        }
    }
}

void TWrite::write_items(DomHandleRange<EngravingItem> items, XmlWriter &xml, WriteContext &ctx) {
    for (const EngravingItem *e : items) {
        if (xml.has_error()) return;
        write_item(e, xml, ctx);
    }
}

//-----------------------------------------------------------------------------
//   writeProperty
//
//    - styled properties are never written
//    - other properties are written if forced or if different from default value
//-----------------------------------------------------------------------------

namespace {
const Write470ScorePlan *score_plan_470(const Score *score, const WriteContext &ctx) {
    if (!ctx.is_470() || !ctx.plan_470 || !score) return nullptr;
    const auto it = ctx.plan_470->scores.find(score);
    return it != ctx.plan_470->scores.end() ? &it->second : nullptr;
}

EID resolve_parenthesis_alias(EID eid, const Score *target_score, const Score *owner_score, const WriteContext &ctx) {
    if (!ctx.is_470() || !ctx.plan_470 || !eid.is_valid()) return eid;
    auto lookup = [&](const Score *score) {
        if (const auto *sp = score_plan_470(score, ctx)) {
            const loia::usize limit = sp->parenthesis_aliases.size();
            for (loia::usize steps = 0; steps < limit; ++steps) {
                const auto it = sp->parenthesis_aliases.find(eid);
                if (it == sp->parenthesis_aliases.end() || it->second == eid) break;
                eid = it->second;
            }
        }
    };
    lookup(target_score);
    if (owner_score && owner_score != target_score) lookup(owner_score);
    return eid;
}

bool is_neutral_mask_470(AutoOnOff mask, bool is_slur, const MStyle &style) {
    if (mask == AutoOnOff::AUTO) return true;
    return mask == AutoOnOff::OFF && !style.style_b(is_slur ? Sid::MASK_SLURS : Sid::MASK_TIES);
}

int legacy_note_case(NoteCaseType c) {
    switch (c) {
        case NoteCaseType::AUTO: return -1;
        case NoteCaseType::CAPITAL: return 0;
        case NoteCaseType::LOWER: return 1;
        case NoteCaseType::UPPER: return 2;
    }
    return 0;
}

int legacy_guitar_bend_type(GuitarBendType t) {
    switch (t) {
        case GuitarBendType::BEND: return 0;
        case GuitarBendType::PRE_BEND: return 1;
        case GuitarBendType::GRACE_NOTE_BEND: return 2;
        case GuitarBendType::SLIGHT_BEND: return 3;
        case GuitarBendType::DIVE: return 4;
        case GuitarBendType::PRE_DIVE: return 5;
        case GuitarBendType::DIP: return 6;
        case GuitarBendType::SCOOP: return 7;
    }
    return 0;
}

void write_spanner_connector(const Write470SpannerPlacement &placement, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element("Spanner", {{"type", placement.spanner->type_name()}});
    if (placement.start) {
        const Fraction saved_tick = ctx.cur_tick();
        const track_idx_t saved_track = ctx.cur_track();
        ctx.set_cur_track(static_cast<track_idx_t>(placement.location.track()));
        TWrite::write_item(placement.spanner, xml, ctx);
        ctx.set_cur_tick(saved_tick);
        ctx.set_cur_track(saved_track);
    }
    xml.start_element(placement.start ? "next" : "prev");
    TWrite::write(&placement.relative_destination, xml, ctx);
    xml.end_element();
    xml.end_element();
}

void write_470_chordrest_connectors(const ChordRest *item, XmlWriter &xml, WriteContext &ctx) {
    if (const auto *sp = score_plan_470(item->score(), ctx)) {
        if (const auto it = sp->chordrest_connectors.find(item); it != sp->chordrest_connectors.end()) {
            for (const Write470SpannerPlacement &placement : it->second) {
                write_spanner_connector(placement, xml, ctx);
            }
        }
    }
}

void write_470_note_connectors(const Note *item, XmlWriter &xml, WriteContext &ctx) {
    if (const auto *sp = score_plan_470(item->score(), ctx)) {
        if (const auto it = sp->note_connectors.find(item); it != sp->note_connectors.end()) {
            for (const Write470SpannerPlacement &placement : it->second) {
                write_spanner_connector(placement, xml, ctx);
            }
        }
    }
}

void write_property_value(XmlWriter &xml, Pid pid, PropertyValue p, PropertyValue d, double spatium, double point_unit) {
    if (pid == Pid::FONT_STYLE) {
        FontStyle ds = FontStyle(d.is_valid() ? d.to_int() : 0);
        FontStyle fs = FontStyle(p.to_int());
        if ((fs & FontStyle::BOLD) != (ds & FontStyle::BOLD)) {
            xml.tag("bold", fs & FontStyle::BOLD);
        }
        if ((fs & FontStyle::ITALIC) != (ds & FontStyle::ITALIC)) {
            xml.tag("italic", fs & FontStyle::ITALIC);
        }
        if ((fs & FontStyle::UNDERLINE) != (ds & FontStyle::UNDERLINE)) {
            xml.tag("underline", fs & FontStyle::UNDERLINE);
        }
        if ((fs & FontStyle::STRIKE) != (ds & FontStyle::STRIKE)) {
            xml.tag("strike", fs & FontStyle::STRIKE);
        }
        return;
    }

    PType type = property_type(pid);
    const bool round_trip = xml.round_trip_doubles();
    if (PType::ABSOLUTE == type) {
        double f1 = p.to_real();
        if (d.is_valid() && (round_trip ? f1 == d.to_real() : loia::abs(f1 - d.to_real()) < 0.0001)) {
            return;
        }
        p = PropertyValue(round_trip ? Spatium(f1) : Spatium::from_absolute(f1, spatium));
        d = PropertyValue();
    } else if (PType::POINT == type) {
        PointF p1 = p.value<PointF>();
        if (d.is_valid()) {
            PointF p2 = d.value<PointF>();
            if (round_trip ? (p1.x() == p2.x() && p1.y() == p2.y()) :
                             (loia::abs(p1.x() - p2.x()) < 0.0001 && loia::abs(p1.y() - p2.y()) < 0.0001)) {
                return;
            }
        }
        // Snapshot coordinates stay in native units to avoid a lossy divide/multiply round trip.
        double q = round_trip ? 1.0 : point_unit;
        p = PropertyValue(p1 / q);
        d = PropertyValue();
    }
    const auto real_of = [](const PropertyValue &v) { return v.type() == PType::SPATIUM ? v.value<Spatium>().val() : v.to_double(); };
    if (round_trip && d.is_valid() &&
        (((type == PType::REAL || type == PType::SPATIUM) && real_of(p) != real_of(d)) ||
         (type == PType::TEMPO && p.value<BeatsPerSecond>().val != d.value<BeatsPerSecond>().val)))
        d = PropertyValue();
    xml.tag_property(pid, p, d);
}

double source_spatium(const EngravingItem &item) {
    const auto *parent = item.ownership_parent_item();
    if (item.system_flag() || (parent && parent->system_flag())) return item.style().spatium();
    const auto *staff = item.staff();
    if (!staff) return item.style().spatium();
    const EngravingItem *at = &item;
    if (item.is_beam() && !to_beam(&item)->elements().empty()) at = to_beam(&item)->elements().front();
    for (const auto *node = at; node; node = node->ownership_parent_item()) {
        if (node->is_measure()) return staff->spatium(to_measure(node)->tick());
    }
    return staff->spatium(at->tick());
}

void write_authored_property(const EngravingItem *owner, AuthoredChildKey child, XmlWriter &xml, const WriteContext &ctx, Pid pid,
                             const AuthoredOverrideTable *table = nullptr) {
    if (!table) table = authored_override_table(owner);
    const auto *entry = table ? table->find(child, pid) : nullptr;
    if (!entry || entry->flags == PropertyFlags::STYLED || !entry->value.is_valid()) return;
    if (ctx.converts(Feature470Id::LEGACY_NEUTRAL_MASK_OMIT) && pid == Pid::MASK_SLURTIE &&
        is_neutral_mask_470(entry->value.value<AutoOnOff>(), false, owner->style()))
        return;
    PropertyValue value = entry->value;
    PropertyValue d;
    const double unit = entry->unit == AuthoredOverrideUnit::SPATIUM    ? owner->style().spatium() :
                        entry->unit == AuthoredOverrideUnit::MILLIMETRE ? ::engrave::score::dpmm :
                                                                          1.0;
    if (entry->unit != AuthoredOverrideUnit::NATIVE) {
        if (property_type(pid) == PType::POINT) {
            value = value.value<PointF>() * unit;
        } else {
            value = value.to_double() * unit;
        }
    }
    // Presence is authored, including explicit zero/default values.
    if (pid == Pid::FONT_STYLE) {
        const FontStyle style = FontStyle(value.to_int());
        xml.tag("bold", style & FontStyle::BOLD);
        xml.tag("italic", style & FontStyle::ITALIC);
        xml.tag("underline", style & FontStyle::UNDERLINE);
        xml.tag("strike", style & FontStyle::STRIKE);
        return;
    }
    double point_unit = entry->unit == AuthoredOverrideUnit::MILLIMETRE ? ::engrave::score::dpmm : owner->style().spatium();
    const auto *carrier = table->carrier(child);
    if (property_type(pid) == PType::POINT && child.role == AuthoredChildRole::SEGMENT_TEXT && carrier &&
        carrier->type == ElementType::GUITAR_BEND_TEXT && !table->find(child, Pid::SIZE_SPATIUM_DEPENDENT)) {
        const auto *text_style_entry = table->find(child, Pid::TEXT_STYLE);
        const auto type = text_style_entry ? text_style_entry->value.value<TextStyleType>() : TextStyleType::BEND;
        // The wire follows the current style; stored point units survive style edits.
        for (const auto &property : *text_style(type))
            if (property.pid == Pid::SIZE_SPATIUM_DEPENDENT)
                point_unit = owner->style().style_b(property.sid) ? owner->style().spatium() : ::engrave::score::dpmm;
    }
    if (ctx.is_470() && pid == Pid::OFFSET) {
        if (child.role == AuthoredChildRole::SPANNER_SEGMENT && !owner->has_voice_assignment_properties()) {
            value = PropertyValue::from_value(value.value<PointF>() + owner->default_pos());
        } else if (child.role == AuthoredChildRole::SEGMENT_TEXT && carrier) {
            const auto *text_style_entry = table->find(child, Pid::TEXT_STYLE);
            const auto type = text_style_entry ? text_style_entry->value.value<TextStyleType>() : TextStyleType::BEND;
            const auto *place_entry = table->find(child, Pid::PLACEMENT);
            const bool place_above = place_entry ? place_entry->value.value<PlacementV>() == PlacementV::ABOVE : owner->place_above();
            const OffsetSids offsets = text_style(type)->offset_sids;
            const Sid style_id = place_above ? offsets.above : offsets.below;
            if (style_id != Sid::NOSTYLE) {
                PointF default_pos = owner->style().value(style_id).value<PointF>();
                default_pos *= point_unit;
                value = PropertyValue::from_value(value.value<PointF>() + default_pos);
            }
        }
    }
    write_property_value(xml, pid, value, d, source_spatium(*owner), point_unit);
}

bool legacy_grip_property(Pid pid) {
    return pid == Pid::SLUR_UOFF1 || pid == Pid::SLUR_UOFF2 || pid == Pid::SLUR_UOFF3 || pid == Pid::SLUR_UOFF4;
}

bool common_authored_property(Pid pid) {
    switch (pid) {
        case Pid::AUTOPLACE:
        case Pid::COLOR:
        case Pid::VISIBLE:
        case Pid::Z:
        case Pid::OFFSET:
        case Pid::PLACEMENT:
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER: return true;
        default: return false;
    }
}

void write_authored_unit(const AuthoredOverrideTable &table, AuthoredChildKey child, XmlWriter &xml) {
    if (child.role == AuthoredChildRole::SEGMENT_TEXT && !table.find(child, Pid::SIZE_SPATIUM_DEPENDENT)) return;
    for (const auto &entry : table.entries()) {
        if (entry.child == child && property_type(entry.pid) == PType::POINT && entry.unit == AuthoredOverrideUnit::MILLIMETRE) {
            xml.tag_property(Pid::SIZE_SPATIUM_DEPENDENT, PropertyValue(false), PropertyValue());
            return;
        }
    }
}

EID resolve_authored_link(const EngravingItem *owner, AuthoredChildKey child, const AuthoredOverrideCarrier *carrier,
                          const WriteContext &ctx) {
    if (!owner->has_links() || ctx.clipboardmode() || ctx.standalone()) return EID::invalid();
    const auto *main = owner->main_linked_element();
    if (main == owner || !main->is_engraving_item()) return EID::invalid();
    const auto *main_table = authored_override_table(to_engraving_item(main));
    auto matching = child;
    if (owner->is_chord() && main->is_chord() && child.subordinal == 1 &&
        (child.role == AuthoredChildRole::PAREN_LEFT || child.role == AuthoredChildRole::PAREN_RIGHT)) {
        const auto &groups = to_chord(owner)->note_parentheses();
        matching.ordinal = loia::max_value<loia::u32>();
        if (child.ordinal < groups.size()) {
            const auto *main_chord = to_chord(main);
            matching.ordinal =
                static_cast<loia::u32>(main_chord->parenthesis_group_index(main_chord->matching_parenthesis_group(groups[child.ordinal])));
        }
    }
    const auto *target = main_table ? main_table->carrier(matching) : nullptr;
    bool emitted = true;
    if (main->is_chord()) {
        const auto *chord = to_chord(main);
        if (child.role == AuthoredChildRole::STEM)
            emitted = main_table && (main_table->has_entries(matching) || !chord->stem_user_length().is_zero());
        if (child.role == AuthoredChildRole::HOOK || child.role == AuthoredChildRole::STEM_SLASH)
            emitted = main_table && main_table->has_entries(matching);
    }
    if (!emitted || !target || !target->legacy_eid.is_valid()) return EID::invalid();
    const EID target_eid = resolve_parenthesis_alias(target->legacy_eid, main->score(), owner->score(), ctx);
    if (ctx.converts(Feature470Id::LEGACY_PARENTHESIS_LINKS) && carrier && carrier->legacy_eid.is_valid() &&
        target_eid == carrier->legacy_eid)
        return EID::invalid();
    return target_eid;
}

void tag_eid(XmlWriter &xml, loia::StrView name, const EID &eid) {
    loia::Array<char, EID::max_str_size> buf{};
    const char *last = eid.to_chars(buf.data(), buf.data() + buf.size());
    xml.tag(name, loia::StrView(buf.data(), static_cast<loia::usize>(last - buf.data())));
}

void write_authored_common(const EngravingItem *owner, AuthoredChildKey child, XmlWriter &xml, WriteContext &ctx) {
    const auto &table = *authored_override_table(owner);
    const auto *carrier = table.carrier(child);
    if (carrier && carrier->legacy_eid.is_valid()) tag_eid(xml, "eid", carrier->legacy_eid);
    write_authored_property(owner, child, xml, ctx, Pid::AUTOPLACE);
    if (const EID linked = resolve_authored_link(owner, child, carrier, ctx); linked.is_valid()) {
        tag_eid(xml, "linkedTo", linked);
    }
    if (carrier) {
        const auto track = carrier->track == engrave::base::nidx ? owner->track() : carrier->track;
        if (track != ctx.cur_track() && track != engrave::base::nidx) xml.tag("track", static_cast<int>(track) + ctx.track_diff());
    }
    write_authored_unit(table, child, xml);
    const auto order = ctx.is_470() ? loia::Array{Pid::COLOR,
                                                  Pid::VISIBLE,
                                                  Pid::Z,
                                                  Pid::PLACEMENT,
                                                  Pid::OFFSET,
                                                  Pid::POSITION_LINKED_TO_MASTER,
                                                  Pid::APPEARANCE_LINKED_TO_MASTER} :
                                      loia::Array{Pid::COLOR,
                                                  Pid::VISIBLE,
                                                  Pid::Z,
                                                  Pid::OFFSET,
                                                  Pid::PLACEMENT,
                                                  Pid::POSITION_LINKED_TO_MASTER,
                                                  Pid::APPEARANCE_LINKED_TO_MASTER};
    for (auto pid : order)
        if (pid != Pid::OFFSET || child.role != AuthoredChildRole::SPANNER_SEGMENT ||
            (table.find(child, pid) && !table.find(child, pid)->value.value<PointF>().is_null()))
            write_authored_property(owner, child, xml, ctx, pid);
}

void write_authored_child(const EngravingItem *owner, AuthoredChildKey child, const char *tag, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(tag);
    const auto &table = *authored_override_table(owner);
    if (child.role == AuthoredChildRole::PAREN_LEFT || child.role == AuthoredChildRole::PAREN_RIGHT) {
        if (table.find(child, Pid::HORIZONTAL_DIRECTION))
            write_authored_property(owner, child, xml, ctx, Pid::HORIZONTAL_DIRECTION);
        else if (child.role == AuthoredChildRole::PAREN_RIGHT)
            xml.tag_property(Pid::HORIZONTAL_DIRECTION, PropertyValue::from_value(DirectionH::RIGHT),
                             PropertyValue::from_value(DirectionH::LEFT));
    }
    if (child.role == AuthoredChildRole::HOOK) {
        if (const auto *entry = table.find(child, Pid::SYMBOL)) xml.tag("name", SymNames::name_for_sym_id(entry->value.value<SymId>()));
        if (const auto *entry = table.find(child, Pid::SCORE_FONT)) xml.tag("font", entry->value.value<loia::String>());
    }
    write_authored_common(owner, child, xml, ctx);
    if (child.role == AuthoredChildRole::STEM) {
        const auto length = static_cast<const Chord *>(owner)->stem_user_length();
        if (!length.is_zero()) xml.tag("userLen", length.val());
        write_authored_property(owner, child, xml, ctx, Pid::LINE_WIDTH);
    }
    for (const auto &entry : table.entries()) {
        if (entry.child != child || common_authored_property(entry.pid) ||
            ((child.role == AuthoredChildRole::PAREN_LEFT || child.role == AuthoredChildRole::PAREN_RIGHT) &&
             entry.pid == Pid::HORIZONTAL_DIRECTION) ||
            (child.role == AuthoredChildRole::STEM && entry.pid == Pid::LINE_WIDTH) ||
            (child.role == AuthoredChildRole::HOOK && (entry.pid == Pid::SYMBOL || entry.pid == Pid::SCORE_FONT)))
            continue;
        write_authored_property(owner, child, xml, ctx, entry.pid);
    }
    xml.end_element();
}

void write_merged_authored_paren(const Chord *owner, AuthoredChildRole role, loia::Span<const unsigned> source_ordinals, XmlWriter &xml,
                                 WriteContext &ctx) {
    if (source_ordinals.empty()) return;
    if (source_ordinals.size() == 1) {
        write_authored_child(owner, {role, source_ordinals[0], 0, 1}, "Parenthesis", xml, ctx);
        return;
    }

    const auto &table = owner->authored_overrides;
    auto has_authored = [&](AuthoredChildKey key, Pid pid) {
        const auto *entry = table.find(key, pid);
        return entry && entry->flags != PropertyFlags::STYLED && entry->value.is_valid();
    };
    auto write_first_authored = [&](Pid pid) {
        for (unsigned ord : source_ordinals) {
            const AuthoredChildKey key{role, ord, 0, 1};
            if (has_authored(key, pid)) {
                write_authored_property(owner, key, xml, ctx, pid);
                return true;
            }
        }
        return false;
    };

    xml.start_element("Parenthesis");
    if (!write_first_authored(Pid::HORIZONTAL_DIRECTION) && role == AuthoredChildRole::PAREN_RIGHT) {
        xml.tag_property(Pid::HORIZONTAL_DIRECTION, PropertyValue::from_value(DirectionH::RIGHT),
                         PropertyValue::from_value(DirectionH::LEFT));
    }

    EID self_eid = EID::invalid();
    for (unsigned ord : source_ordinals) {
        if (const auto *carrier = table.carrier({role, ord, 0, 1}); carrier && carrier->legacy_eid.is_valid()) {
            self_eid = carrier->legacy_eid;
            tag_eid(xml, "eid", self_eid);
            break;
        }
    }

    write_first_authored(Pid::AUTOPLACE);

    for (unsigned ord : source_ordinals) {
        const AuthoredChildKey key{role, ord, 0, 1};
        const EID linked = resolve_authored_link(owner, key, table.carrier(key), ctx);
        if (linked.is_valid() && linked != self_eid) {
            tag_eid(xml, "linkedTo", linked);
            break;
        }
    }

    for (unsigned ord : source_ordinals) {
        if (const auto *carrier = table.carrier({role, ord, 0, 1})) {
            const auto track = carrier->track == engrave::base::nidx ? owner->track() : carrier->track;
            if (track != ctx.cur_track() && track != engrave::base::nidx) {
                xml.tag("track", static_cast<int>(track) + ctx.track_diff());
                break;
            }
        }
    }

    bool wrote_unit = false;
    for (unsigned ord : source_ordinals) {
        const AuthoredChildKey key{role, ord, 0, 1};
        for (const auto &entry : table.entries()) {
            if (entry.child == key && property_type(entry.pid) == PType::POINT && entry.unit == AuthoredOverrideUnit::MILLIMETRE) {
                xml.tag_property(Pid::SIZE_SPATIUM_DEPENDENT, PropertyValue(false), PropertyValue());
                wrote_unit = true;
                break;
            }
        }
        if (wrote_unit) break;
    }

    for (Pid pid : loia::Array{Pid::COLOR, Pid::VISIBLE, Pid::Z, Pid::OFFSET, Pid::PLACEMENT, Pid::POSITION_LINKED_TO_MASTER,
                               Pid::APPEARANCE_LINKED_TO_MASTER})
        write_first_authored(pid);

    loia::Vec<Pid> emitted;
    for (unsigned ord : source_ordinals) {
        const AuthoredChildKey key{role, ord, 0, 1};
        for (const auto &entry : table.entries()) {
            if (entry.child != key || entry.flags == PropertyFlags::STYLED || !entry.value.is_valid() ||
                common_authored_property(entry.pid) || entry.pid == Pid::HORIZONTAL_DIRECTION ||
                loia::find(emitted.begin(), emitted.end(), entry.pid) != emitted.end())
                continue;
            write_authored_property(owner, key, xml, ctx, entry.pid);
            emitted.push_back(entry.pid);
        }
    }
    xml.end_element();
}

void write_authored_segment_text(const EngravingItem *owner, const AuthoredOverrideCarrier &carrier, XmlWriter &xml, WriteContext &ctx) {
    const auto key = carrier.child;
    const auto &table = *authored_override_table(owner);
    const auto tag = TConv::to_xml(carrier.type);
    if (carrier.type == ElementType::HAMMER_ON_PULL_OFF_TEXT)
        xml.start_element(tag, {{"idx", key.subordinal}});
    else
        xml.start_element(tag);
    const auto *style = table.find(key, Pid::TEXT_STYLE);
    const auto text_style_type = style                                         ? style->value.value<TextStyleType>() :
                                 carrier.type == ElementType::GUITAR_BEND_TEXT ? TextStyleType::BEND :
                                                                                 TextStyleType::HAMMER_ON_PULL_OFF;
    xml.tag_property(Pid::TEXT_STYLE, PropertyValue::from_value(text_style_type), PropertyValue::from_value(TextStyleType::DEFAULT));
    write_authored_common(owner, key, xml, ctx);
    loia::Vec<Pid> written;
    for (const auto &property : *text_style(text_style_type)) {
        if (common_authored_property(property.pid) || property.pid == Pid::TEXT_STYLE) continue;
        write_authored_property(owner, key, xml, ctx, property.pid);
        written.push_back(property.pid);
    }
    for (const auto &entry : table.entries()) {
        if (entry.child != key || common_authored_property(entry.pid) || entry.pid == Pid::TEXT_STYLE || entry.pid == Pid::TEXT ||
            loia::find(written.begin(), written.end(), entry.pid) != written.end())
            continue;
        write_authored_property(owner, key, xml, ctx, entry.pid);
    }
    if (const auto *text = table.find(key, Pid::TEXT)) {
        if (const auto *value = text->value.string_value())
            xml.write_xml("text", *value, true);
        else
            xml.write_xml("text", text->value.value<loia::String>(), true);
    }
    xml.end_element();
}

void write_authored_segments(const EngravingItem *owner, bool slur, XmlWriter &xml, WriteContext &ctx,
                             AuthoredChildRole role = AuthoredChildRole::SPANNER_SEGMENT) {
    const auto &table = *authored_override_table(owner);
    loia::u32 highest = 0;
    for (const auto &carrier : table.carriers())
        if (carrier.child.role == role && (!nested_spanner_role(role) || carrier.child.subordinal == 1))
            highest = loia::max(highest, carrier.child.ordinal);
    auto segment_subtype = [&](loia::u32 ordinal) {
        const AuthoredChildKey key{role, ordinal, 0, nested_spanner_role(role) ? 1u : 0u};
        if (const auto *entry = table.find(key, Pid::SUBTYPE)) return SpannerSegmentType(entry->value.to_int());
        if (!ordinal) return highest ? SpannerSegmentType::BEGIN : SpannerSegmentType::SINGLE;
        return ordinal == highest ? SpannerSegmentType::END : SpannerSegmentType::MIDDLE;
    };
    loia::u32 next = 0;
    for (const auto &carrier : table.carriers()) {
        const auto key = carrier.child;
        if (key.role != role || (nested_spanner_role(role) && key.subordinal != 1)) continue;
        if (ctx.converts(Feature470Id::LEGACY_SPANNER_SEGMENTS) && !slur) {
            for (; next < key.ordinal; ++next) {
                xml.start_element("Segment");
                xml.tag("subtype", static_cast<int>(segment_subtype(next)));
                xml.end_element();
            }
            xml.start_element("Segment");
        } else if (slur)
            xml.start_element(TConv::to_xml(carrier.type), {{"no", key.ordinal}});
        else if (key.ordinal != next)
            xml.start_element("Segment", {{"no", key.ordinal}});
        else
            xml.start_element("Segment");
        next = key.ordinal + 1;
        if (!slur) {
            const auto *subtype = table.find(key, Pid::SUBTYPE);
            if (subtype || ctx.converts(Feature470Id::LEGACY_SPANNER_SEGMENTS))
                xml.tag("subtype", static_cast<int>(segment_subtype(key.ordinal)));
            for (auto pid : loia::Array{Pid::OFFSET, Pid::OFFSET2}) {
                const auto *entry = table.find(key, pid);
                if (!entry) continue;
                PointF point = entry->value.value<PointF>();
                if (entry && entry->unit == AuthoredOverrideUnit::MILLIMETRE) point *= ::engrave::score::dpmm / owner->style().spatium();
                if (ctx.transaction_snapshot() || xml.round_trip_doubles()) point *= owner->style().spatium();
                xml.tag_point(pid == Pid::OFFSET ? "offset" : "off2", point);
            }
            write_authored_property(owner, key, xml, ctx, Pid::BEND_VERTEX_OFF);
        } else {
            for (auto pid : loia::Array{Pid::SLUR_UOFF1, Pid::SLUR_UOFF2, Pid::SLUR_UOFF3, Pid::SLUR_UOFF4})
                write_authored_property(owner, key, xml, ctx, pid);
        }
        write_authored_property(owner, key, xml, ctx, Pid::MIN_DISTANCE);
        for (const auto &text : table.carriers())
            if (role == AuthoredChildRole::SPANNER_SEGMENT && text.child.role == AuthoredChildRole::SEGMENT_TEXT &&
                text.child.ordinal == key.ordinal)
                write_authored_segment_text(owner, text, xml, ctx);
        write_authored_common(owner, key, xml, ctx);
        for (const auto &entry : table.entries()) {
            if (entry.child != key || common_authored_property(entry.pid) || entry.pid == Pid::SUBTYPE || entry.pid == Pid::OFFSET2 ||
                entry.pid == Pid::MIN_DISTANCE || entry.pid == Pid::BEND_VERTEX_OFF || legacy_grip_property(entry.pid))
                continue;
            write_authored_property(owner, key, xml, ctx, entry.pid);
        }
        xml.end_element();
    }
}

void write_authored_spanner(const EngravingItem *owner, AuthoredChildRole role, const char *tag, bool slur, XmlWriter &xml,
                            WriteContext &ctx) {
    const auto &table = *authored_override_table(owner);
    const AuthoredChildKey key{role};
    if (!table.carrier(key)) return;
    xml.start_element(tag);
    if (slur) xml.tag("isHalfSlurAbove", role == AuthoredChildRole::TAPPING_SLUR_ABOVE);
    write_authored_common(owner, key, xml, ctx);
    for (const auto &entry : table.entries()) {
        if (entry.child == key && !common_authored_property(entry.pid)) write_authored_property(owner, key, xml, ctx, entry.pid);
    }
    write_authored_segments(owner, slur, xml, ctx, role);
    xml.end_element();
}
} // namespace

void TWrite::write_property(const EngravingItem *item, XmlWriter &xml, Pid pid, bool force) {
    if (item->is_styled(pid)) {
        return;
    }
    const double spatium = source_spatium(*item);
    PropertyValue p, d;
    if (item->is_image() && pid == Pid::SIZE) {
        const auto *image = to_image(item);
        p = PropertyValue::from_value(image->source_size(spatium));
        if (!force) d = PropertyValue::from_value(image->image_size() / (image->size_is_spatium() ? spatium : ::engrave::score::dpmm));
    } else {
        p = pid == Pid::AUTOPLACE ? PropertyValue(!item->flag(ElementFlag::NO_AUTOPLACE)) : item->get_property(pid);
        if (!force) d = item->property_default(pid);
    }
    if (!p.is_valid()) {
        LOGD("%s invalid property %d <%s>", item->type_name(), int(pid), property_name(pid));
        return;
    }

    write_property_value(xml, pid, p, d, spatium, item->offset_is_spatium_dependent() ? item->style().spatium() : ::engrave::score::dpmm);
}

void TWrite::write_page_locks(const Score *score, XmlWriter &xml) {
    if (xml.has_error()) return;
    loia::Vec<RangeLock> locks = score->page_locks()->all_locks();
    if (locks.empty()) {
        return;
    }

    xml.start_element("PageLocks");
    for (const RangeLock &sl : locks) {
        if (xml.has_error()) return;
        write_page_lock(&sl, xml);
    }
    xml.end_element();
}

void TWrite::write_system_locks(const Score *score, XmlWriter &xml) {
    if (xml.has_error()) return;
    loia::Vec<RangeLock> locks = score->system_locks()->all_locks();
    if (locks.empty()) {
        return;
    }

    xml.start_element("SystemLocks");
    for (const RangeLock &sl : locks) {
        if (xml.has_error()) return;
        write_system_lock(&sl, xml);
    }
    xml.end_element();
}

void TWrite::write_system_dividers(const Score *score, XmlWriter &xml, WriteContext &ctx) {
    if (xml.has_error()) return;
    if (score->system_dividers().empty()) return;
    xml.start_element("SystemDividers");
    for (const auto &[index, dividers] : score->system_dividers()) {
        if (xml.has_error()) return;
        xml.start_element("system", {{"idx", index}});
        for (const SystemDividerId divider_id : dividers) {
            if (xml.has_error()) return;
            if (const SystemDivider *divider = score->resolve(divider_id)) write(divider, xml, ctx);
        }
        xml.end_element();
    }
    xml.end_element();
}

void TWrite::write_score_spanners(const Score *score, XmlWriter &xml, WriteContext &ctx) {
    if (xml.has_error()) return;
    if (score->spanner_map().empty()) {
        return;
    }
    loia::HashSet<const Spanner *> pending;
    for (const auto &i : score->spanner_map().map()) {
        const Spanner *s = i.second;
        if (!s->generated()) {
            pending.insert(s);
        }
    }
    xml.start_element("SpannerMap");
    for (const auto &i : score->spanner_map().map()) {
        if (xml.has_error()) return;
        const Spanner *s = i.second;
        if (!pending.count(s)) {
            continue;
        }
        if (s->has_links()) {
            // The reader resolves linkedTo immediately, so write the eligible main first.
            const Spanner *main = to_spanner(s->main_linked_element());
            if (pending.erase(main)) {
                TWrite::write_item(main, xml, ctx);
            }
        }
        if (pending.erase(s)) {
            TWrite::write_item(s, xml, ctx);
        }
    }
    xml.end_element();
}

void TWrite::write_score_spanners(const Score *score, track_idx_t start_track, track_idx_t end_track, Segment *start_segment,
                                  Segment *end_segment, XmlWriter &xml, WriteContext &ctx) {
    if (xml.has_error()) return;
    IF_ASSERT_FAILED(ctx.clipboardmode()) { LOGD() << "Should only be used in clipboard mode"; }

    loia::Vec<const Spanner *> spanners_to_write;
    Fraction start_tick = start_segment->tick();
    Fraction end_tick = end_segment ? end_segment->tick() : score->end_tick();
    const auto spanners = score->spanner_map().find_contained(start_tick.ticks(), end_tick.ticks());
    for (const auto &i : spanners) {
        const Spanner *s = i.value;
        if (s->generated() || s->track() < start_track || s->effective_track2() >= end_track) {
            continue;
        }
        // Do not write chordrest anchored spanners ending on the final tick of the region to the clipboard
        // The chordrest they are anchored to is outside of the selected region
        if (s->tick2() == end_tick && s->anchor() == Spanner::Anchor::CHORDREST) {
            continue;
        }
        // Don't write voltas to clipboard
        if (s->is_volta() && s->system_flag()) {
            continue;
        }
        spanners_to_write.push_back(s);
    }

    if (spanners_to_write.empty()) {
        return;
    }

    xml.start_element("SpannerMap");
    for (const Spanner *s : spanners_to_write) {
        if (xml.has_error()) return;
        TWrite::write_item(s, xml, ctx);
    }
    xml.end_element();
}

void TWrite::write_item_eid(const EngravingObject *item, XmlWriter &xml) {
    if (xml.has_error()) return;
    const EID eid = item->eid();
    if (!eid.is_valid()) {
        xml.fail(loia::String("native writer: missing EID for ") + item->type_name());
        return;
    }

    tag_eid(xml, "eid", eid);
}

void TWrite::write_item_link(const EngravingObject *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->link_count() <= 1 || ctx.clipboardmode()) {
        return;
    }

    if (ctx.converts(Feature470Id::LEGACY_SPANNER_LINKS) && item->is_spanner() && !item->is_partial_tie() && !item->is_laissez_vib() &&
        item->type() != ElementType::LYRICSLINE) {
        const EID first = ctx.first_emitted_spanner_link(item->link_group_id(), item->type(), item->eid());
        if (first != item->eid()) tag_eid(xml, "linkedTo", first);
        return;
    }

    if (ctx.standalone()) {
        const EID first = ctx.standalone_link(item->link_group_id(), item->eid());
        if (first != item->eid()) tag_eid(xml, "linkedTo", first);
        return;
    }

    EngravingItem *main_element = static_cast<EngravingItem *>(item->main_linked_element());
    if (main_element != item) {
        EID eid_of_main_element = main_element->eid();
        DO_ASSERT(eid_of_main_element.is_valid());
        if (ctx.converts(Feature470Id::LEGACY_PARENTHESIS_LINKS) && item->is_parenthesis()) {
            eid_of_main_element = resolve_parenthesis_alias(eid_of_main_element, main_element->score(), item->score(), ctx);
            if (eid_of_main_element == item->eid()) return;
        }
        tag_eid(xml, "linkedTo", eid_of_main_element);
    }
}

void TWrite::write_page_lock(const RangeLock *page_lock, XmlWriter &xml) {
    xml.start_element("pageLock");

    tag_eid(xml, "startMeasure", page_lock->start_mb()->eid());
    tag_eid(xml, "endMeasure", page_lock->end_mb()->eid());

    xml.end_element();
}

void TWrite::write_system_lock(const RangeLock *system_lock, XmlWriter &xml) {
    xml.start_element("systemLock");

    tag_eid(xml, "startMeasure", system_lock->start_mb()->eid());
    tag_eid(xml, "endMeasure", system_lock->end_mb()->eid());

    xml.end_element();
}

void TWrite::write_styled_properties(const EngravingItem *item, XmlWriter &xml) {
    for (const StyledProperty &spp : *item->styled_properties()) {
        write_property(item, xml, spp.pid, (item->is_fingering() && spp.pid == Pid::PLACEMENT) || spp.pid == Pid::GLISS_STYLE);
    }
}

void TWrite::write_item_properties(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx) {
    write_item_eid(item, xml);

    write_property(item, xml, Pid::AUTOPLACE);

    write_item_link(item, xml, ctx);

    const bool write_spanner_track = !ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS) && item->is_spanner() &&
                                     (to_spanner(item)->anchor() == Spanner::Anchor::NOTE ||
                                      (to_spanner(item)->anchor() == Spanner::Anchor::SEGMENT && ctx.clipboardmode()));
    const bool suppress_470_lyrics_line_track =
        ctx.converts(Feature470Id::LEGACY_LYRICS_LINE_TRACK) && item->type() == ElementType::LYRICSLINE;
    if (!suppress_470_lyrics_line_track &&
        ((item->track() != ctx.cur_track() && item->track() != engrave::base::nidx && !item->is_beam() && !item->is_tuplet()) ||
         write_spanner_track)) {
        // Writing track number for beams and tuplets is redundant as it is calculated
        // during layout.
        int t = static_cast<int>(item->track()) + ctx.track_diff();
        xml.tag("track", t);
    }

    for (Pid pid : loia::Array{Pid::COLOR, Pid::VISIBLE, Pid::Z}) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }

    if (ctx.is_470() && !item->has_voice_assignment_properties() && item->property_flags(Pid::PLACEMENT) == PropertyFlags::NOSTYLE) {
        write_property(item, xml, Pid::PLACEMENT, item->is_fingering());
    }

    if (!item->offset().is_null()) {
        if (ctx.is_470() && (item->is_text_base() || item->is_spanner()) && !item->has_voice_assignment_properties()) {
            const PointF legacy_offset = item->offset() + item->default_pos();
            const double point_unit = item->offset_is_spatium_dependent() ? item->style().spatium() : ::engrave::score::dpmm;
            write_property_value(xml, Pid::OFFSET, PropertyValue::from_value(legacy_offset), PropertyValue(), source_spatium(*item),
                                 point_unit);
        } else {
            write_property(item, xml, Pid::OFFSET);
        }
    }

    if (!ctx.is_470() && !item->has_voice_assignment_properties() && item->property_flags(Pid::PLACEMENT) == PropertyFlags::NOSTYLE) {
        write_property(item, xml, Pid::PLACEMENT, item->is_fingering());
    }

    write_property(item, xml, Pid::POSITION_LINKED_TO_MASTER);
    write_property(item, xml, Pid::APPEARANCE_LINKED_TO_MASTER);
    write_property(item, xml, Pid::EXCLUDE_FROM_OTHER_PARTS);

    write_property(item, xml, Pid::HAS_PARENTHESES);
    if (item->left_paren() && !item->left_paren()->generated()) write_item(item->left_paren(), xml, ctx);
    if (item->right_paren() && !item->right_paren()->generated()) write_item(item->right_paren(), xml, ctx);
}

void TWrite::write(const Accidental *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::ACCIDENTAL_BRACKET);
    write_property(item, xml, Pid::ACCIDENTAL_ROLE);
    write_property(item, xml, Pid::SMALL);
    write_property(item, xml, Pid::ACCIDENTAL_TYPE);
    write_property(item, xml, Pid::ACCIDENTAL_STACKING_ORDER_OFFSET);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Ambitus *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag_property(Pid::HEAD_GROUP, item->note_head_group(), Ambitus::noteheadgroup_default);
    xml.tag_property(Pid::HEAD_TYPE, item->note_head_type(), Ambitus::noteheadtype_default);
    xml.tag_property(Pid::MIRROR_HEAD, item->direction(), Ambitus::direction_default);
    xml.tag("hasLine", item->has_line(), true);
    xml.tag_property(Pid::LINE_WIDTH, item->line_width(), Ambitus::linewidth_default);
    xml.tag("topPitch", item->top_pitch());
    xml.tag("topTpc", item->top_tpc());
    xml.tag("bottomPitch", item->bottom_pitch());
    xml.tag("bottomTpc", item->bottom_tpc());
    if (item->top_accidental()->accidental_type() != AccidentalType::NONE) {
        xml.start_element("topAccidental");
        write(item->top_accidental(), xml, ctx);
        xml.end_element();
    }
    if (item->bottom_accidental()->accidental_type() != AccidentalType::NONE) {
        xml.start_element("bottomAccidental");
        write(item->bottom_accidental(), xml, ctx);
        xml.end_element();
    }
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::ARPEGGIO_TYPE);
    write_properties(item, xml, ctx);

    xml.end_element();
}

void TWrite::write(const ChordBracket *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::BRACKET_HOOK_LEN);
    write_property(item, xml, Pid::BRACKET_HOOK_POS);
    write_property(item, xml, Pid::BRACKET_RIGHT_SIDE);

    write_properties(item, xml, ctx);

    xml.end_element();
}

void TWrite::write_properties(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx) {
    write_item_properties(item, xml, ctx);
    const double sp = (ctx.transaction_snapshot() || xml.round_trip_doubles()) ? 1.0 : source_spatium(*item);
    if (!real_is_null(item->user_len1())) {
        xml.tag("userLen1", item->user_len1() / sp);
    }
    if (!real_is_null(item->user_len2())) {
        xml.tag("userLen2", item->user_len2() / sp);
    }
    if (item->span() != 1) {
        xml.tag("span", item->span());
    }
    write_property(item, xml, Pid::PLAY);
    write_property(item, xml, Pid::TIME_STRETCH);
}

void TWrite::write(const Articulation *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->is_ornament()) {
        write(to_ornament(item), xml, ctx);
        return;
    }
    xml.start_element(item);
    write_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const Articulation *item, XmlWriter &xml, WriteContext &ctx) {
    if (!item->channel_name().empty()) {
        xml.tag("channe", {{"name", item->channel_name()}});
    }

    write_property(item, xml, Pid::DIRECTION);
    if (item->text_type() != ArticulationTextType::NO_TEXT) {
        xml.tag("subtype", TConv::to_xml(item->text_type()));
    } else if (!item->is_tapping()) {
        xml.tag("subtype", SymNames::name_for_sym_id(item->sym_id()));
    }

    write_property(item, xml, Pid::PLAY);
    write_property(item, xml, Pid::ORNAMENT_STYLE);
    write_styled_properties(item, xml);
    write_item_properties(item, xml, ctx);
}

void TWrite::write(const Ornament *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    if (item->cue_note_chord()) {
        write(item->cue_note_chord(), xml, ctx);
    } else {
        if (item->accidental_above()) {
            write(item->accidental_above(), xml, ctx);
        }
        if (item->accidental_below()) {
            write(item->accidental_below(), xml, ctx);
        }
    }

    write_property(item, xml, Pid::INTERVAL_ABOVE);
    write_property(item, xml, Pid::INTERVAL_BELOW);
    write_property(item, xml, Pid::ORNAMENT_SHOW_ACCIDENTAL);
    write_property(item, xml, Pid::ORNAMENT_SHOW_CUE_NOTE);
    write_property(item, xml, Pid::START_ON_UPPER_NOTE);
    write_properties(static_cast<const Articulation *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const BagpipeEmbellishment *item, XmlWriter &xml, WriteContext &) {
    xml.start_element(item);
    xml.tag("subtype", TConv::to_xml(item->embel_type()));
    xml.end_element();
}

void TWrite::write(const BarLine *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::BARLINE_TYPE);
    write_property(item, xml, Pid::BARLINE_SPAN);
    write_property(item, xml, Pid::BARLINE_SPAN_FROM);
    write_property(item, xml, Pid::BARLINE_SPAN_TO);

    for (const EngravingItem *e : item->el()) {
        write_item(e, xml, ctx);
    }

    if (ctx.clipboardmode() && item->measure()) {
        xml.tag("playCount", item->measure()->repeat_count());
    }

    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Beam *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->generated() || item->elements().empty()) {
        return;
    }
    xml.start_element(item);
    write_item_properties(item, xml, ctx);

    write_property(item, xml, Pid::STEM_DIRECTION);
    write_property(item, xml, Pid::BEAM_NO_SLOPE);
    write_property(item, xml, Pid::GROW_LEFT);
    write_property(item, xml, Pid::GROW_RIGHT);
    write_property(item, xml, Pid::BEAM_CROSS_STAFF_MOVE);

    int idx = item->direction_idx();
    for (int direction : loia::Array{idx, 1 - idx}) {
        loia::u32 next = 0;
        for (const auto &entry : item->authored_overrides.entries()) {
            if (entry.child.role != AuthoredChildRole::BEAM_FRAGMENT || entry.child.direction != direction || entry.pid != Pid::BEAM_POS)
                continue;
            if (ctx.converts(Feature470Id::LEGACY_BEAM_FRAGMENT) && direction == idx)
                xml.start_element("Fragment");
            else if (direction != idx)
                xml.start_element("Fragment", {{"no", entry.child.ordinal}, {"direction", direction}});
            else if (entry.child.ordinal != next)
                xml.start_element("Fragment", {{"no", entry.child.ordinal}});
            else
                xml.start_element("Fragment");
            const auto endpoints = entry.value.value<PairF>();
            xml.tag("y1", endpoints.first);
            xml.tag("y2", endpoints.second);
            xml.end_element();
            next = entry.child.ordinal + 1;
        }
    }

    xml.end_element();
}

void TWrite::write(const Bend *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    for (const PitchValue &v : item->points()) {
        xml.tag("point", {{"time", v.time}, {"pitch", v.pitch}, {"vibrato", v.vibrato}});
    }
    write_styled_properties(item, xml);
    write_property(item, xml, Pid::PLAY);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Box *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_box_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write_box_properties(const Box *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->is_h_box()) {
        return write_properties(static_cast<const HBox *>(item), xml, ctx);
    }
    return write_properties(item, xml, ctx);
}

void TWrite::write_properties(const Box *item, XmlWriter &xml, WriteContext &ctx) {
    for (Pid id : loia::Array{Pid::BOX_HEIGHT, Pid::BOX_WIDTH, Pid::TOP_GAP, Pid::BOTTOM_GAP, Pid::LEFT_MARGIN, Pid::RIGHT_MARGIN,
                              Pid::TOP_MARGIN, Pid::BOTTOM_MARGIN, Pid::BOX_AUTOSIZE, Pid::SIZE_SPATIUM_DEPENDENT}) {
        bool force = ((item->is_v_box() || item->is_f_box()) && id == Pid::BOX_HEIGHT) || (item->is_h_box() && id == Pid::BOX_WIDTH);
        write_property(item, xml, id, force);
    }
    if (item->is_v_box_base()) {
        write_property(item, xml, Pid::PADDING_TO_NOTATION_ABOVE);
        write_property(item, xml, Pid::PADDING_TO_NOTATION_BELOW);
    }
    write_item_properties(item, xml, ctx);
    for (const EngravingItem *e : item->el()) {
        write_item(e, xml, ctx);
    }
}

void TWrite::write(const HBox *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const HBox *item, XmlWriter &xml, WriteContext &ctx) {
    write_property(item, xml, Pid::CREATE_SYSTEM_HEADER);
    write_properties(static_cast<const Box *>(item), xml, ctx);
}

void TWrite::write(const VBox *item, XmlWriter &xml, WriteContext &ctx) { write(static_cast<const Box *>(item), xml, ctx); }

void TWrite::write(const FBox *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::FRET_FRAME_TEXT_SCALE);
    write_property(item, xml, Pid::FRET_FRAME_DIAGRAM_SCALE);
    write_property(item, xml, Pid::FRET_FRAME_COLUMN_GAP);
    write_property(item, xml, Pid::FRET_FRAME_ROW_GAP);
    write_property(item, xml, Pid::FRET_FRAME_CHORDS_PER_ROW);
    write_property(item, xml, Pid::FRET_FRAME_H_ALIGN);

    write_properties(static_cast<const Box *>(item), xml, ctx);

    xml.end_element();
}

void TWrite::write(const TBox *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const Box *>(item), xml, ctx);
    write(item->text(), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Breath *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::SYMBOL);
    write_property(item, xml, Pid::PAUSE);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Chord *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->notes().empty()) {
        if (item->tuplet()) {
            write_chord_rest_beam(item, xml, ctx);
            xml.start_element("Rest");
            write_properties(to_chord_rest(item), xml, ctx);
            xml.end_element();
        } else {
            // No notes found, write a Location instead (skip this chord)...

            const Fraction tick = item->tick();
            const track_idx_t track = item->track();

            Location curr = Location::absolute();
            curr.set_frac(ctx.cur_tick());
            curr.set_track(static_cast<int>(ctx.cur_track()));

            Location dest = Location::absolute();
            dest.set_frac(tick);
            dest.set_track(static_cast<int>(track));

            dest.to_relative(curr);
            TWrite::write(&dest, xml, ctx);

            ctx.set_cur_tick(tick);
            ctx.set_cur_track(track);
        }
        return;
    }

    for (Chord *ch : item->grace_notes()) {
        write(ch, xml, ctx);
    }
    write_chord_rest_beam(item, xml, ctx);
    xml.start_element(item);
    write_properties(to_chord_rest(item), xml, ctx);
    for (const Articulation *a : item->articulations()) {
        write_item(a, xml, ctx);
    }
    switch (item->note_type()) {
        case NoteType::NORMAL: break;
        case NoteType::ACCIACCATURA: xml.tag("acciaccatura"); break;
        case NoteType::APPOGGIATURA: xml.tag("appoggiatura"); break;
        case NoteType::GRACE4: xml.tag("grace4"); break;
        case NoteType::GRACE16: xml.tag("grace16"); break;
        case NoteType::GRACE32: xml.tag("grace32"); break;
        case NoteType::GRACE8_AFTER: xml.tag("grace8after"); break;
        case NoteType::GRACE16_AFTER: xml.tag("grace16after"); break;
        case NoteType::GRACE32_AFTER: xml.tag("grace32after"); break;
        default: break;
    }

    const auto &overrides = item->authored_overrides;
    if (item->no_stem()) {
        xml.tag("noStem", item->no_stem());
    }
    if (overrides.has_entries({AuthoredChildRole::STEM}) || !item->stem_user_length().is_zero()) {
        write_authored_child(item, {AuthoredChildRole::STEM}, "Stem", xml, ctx);
    }
    if (overrides.has_entries({AuthoredChildRole::HOOK})) {
        write_authored_child(item, {AuthoredChildRole::HOOK}, "Hook", xml, ctx);
    }
    if (item->show_stem_slash() != item->property_default(Pid::SHOW_STEM_SLASH).to_bool()) {
        xml.tag("showStemSlash", item->show_stem_slash());
    }
    if (overrides.has_entries({AuthoredChildRole::STEM_SLASH})) {
        write_authored_child(item, {AuthoredChildRole::STEM_SLASH}, "StemSlash", xml, ctx);
    }
    write_property(item, xml, Pid::STEM_DIRECTION);

    for (const Note *note : item->notes()) {
        write(note, xml, ctx);
    }

    if (ctx.converts(Feature470Id::LEGACY_NOTE_PAREN_GROUP)) {
        if (const auto *sp = score_plan_470(item->score(), ctx)) {
            if (const auto it = sp->note_paren_groups.find(item); it != sp->note_paren_groups.end()) {
                for (const Write470NoteParenMerge &group : it->second) {
                    xml.start_element("NoteParenGroup");
                    for (auto role : loia::Array{AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
                        write_merged_authored_paren(item, role, group.source_ordinals, xml, ctx);
                    }
                    xml.start_element("Notes");
                    for (int idx : group.note_indices) {
                        xml.tag("NoteIdx", idx);
                    }
                    xml.end_element();
                    xml.end_element();
                }
            }
        }
    } else {
        loia::u32 paren_ordinal = 0;
        for (const NoteParenthesisInfo &paren_pair : item->note_parentheses()) {
            xml.start_element("NoteParenGroup");

            for (auto role : loia::Array{AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
                const AuthoredChildKey key{role, paren_ordinal, 0, 1};
                write_authored_child(item, key, "Parenthesis", xml, ctx);
            }
            ++paren_ordinal;

            xml.start_element("Notes");
            for (const Note *note : paren_pair.notes()) {
                const EID note_eid = note->eid();
                if (!note_eid.is_valid()) {
                    xml.fail("native writer: missing parenthesized note EID");
                    return;
                }
                tag_eid(xml, "NoteEID", note_eid);
            }
            xml.end_element();
            xml.end_element();
        }
    }

    if (item->arpeggio()) {
        write_item(item->arpeggio(), xml, ctx);
    }

    if (item->tremolo_single_chord()) {
        write(item->tremolo_single_chord(), xml, ctx);
    } else if (item->tremolo_two_chord() && item->tremolo_chord_type() != TremoloChordType::TREMOLO_SECOND_CHORD) {
        write(item->tremolo_two_chord(), xml, ctx);
    }

    write_property(item, xml, Pid::COMBINE_VOICE);

    for (EngravingItem *e : item->el()) {
        if (e->is_chord_line() && to_chord_line(e)->note()) { // this is now written by Note
            continue;
        }
        write_item(e, xml, ctx);
    }
    if (ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        write_470_chordrest_connectors(item, xml, ctx);
    }
    xml.end_element();
}

void TWrite::write_chord_rest_beam(const ChordRest *item, XmlWriter &xml, WriteContext &ctx) {
    Beam *b = item->authored_beam();
    if (b && !b->generated() && !b->elements().empty() && b->elements().front() == item) {
        write(b, xml, ctx);
    }
}

void TWrite::write_properties(const ChordRest *item, XmlWriter &xml, WriteContext &ctx) {
    write_item_properties(item, xml, ctx);

    //
    // BeamMode default:
    //    REST  - BeamMode::NONE
    //    CHORD - BeamMode::AUTO
    //
    if ((item->is_rest() && item->beam_mode() != BeamMode::NONE) || (item->is_chord() && item->beam_mode() != BeamMode::AUTO)) {
        xml.tag("BeamMode", TConv::to_xml(item->beam_mode()));
    }
    write_property(item, xml, Pid::SMALL);
    if (item->actual_duration_type().dots()) {
        xml.tag("dots", item->actual_duration_type().dots());
    }
    write_property(item, xml, Pid::STAFF_MOVE);

    if (item->actual_duration_type().is_valid()) {
        xml.tag("durationType", TConv::to_xml(item->actual_duration_type().type()));
    }

    if (!item->ticks().is_zero() &&
        (!item->actual_duration_type().fraction().is_valid() || (item->actual_duration_type().fraction() != item->ticks()))) {
        xml.tag_fraction("duration", item->ticks());
        //xml.tagE("duration z=\"%d\" n=\"%d\"", ticks().numerator(), ticks().denominator());
    }

    for (Lyrics *lyrics : item->lyrics()) {
        write(lyrics, xml, ctx);
    }

    if (!item->is_grace()) {
        if (ctx.converts(Feature470Id::LEGACY_MEASURE_REPEAT_TICK) && item->is_measure_repeat() && item->measure()) {
            ctx.inc_cur_tick(item->measure()->ticks());
        } else {
            Fraction t(item->global_ticks());
            if (item->staff()) {
                t /= item->staff()->time_stretch(ctx.cur_tick());
            }
            ctx.inc_cur_tick(t);
        }
    }
}

void TWrite::write_tuplet_start(DurationElement *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->tuplet() && item->tuplet()->elements().front() == item) {
        write_tuplet_start(item->tuplet(), xml, ctx); // recursion
        TWrite::write(item->tuplet(), xml, ctx);
    }
}

void TWrite::write_tuplet_end(DurationElement *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->tuplet() && item->tuplet()->elements().back() == item) {
        xml.tag("endTuplet");
        write_tuplet_end(item->tuplet(), xml, ctx); // recursion
    }
}

static loia::Optional<loia::String> chord_line_number_text(double value) {
    char buffer[64];
    const auto written = loia::to_chars(loia::Span<char>(buffer), value, loia::FloatFormat::General, 17);
    if (!written) {
        return loia::nullopt;
    }
    return engrave::base::text_ops::from_ascii(written->data(), written->size());
}

void TWrite::write(const ChordLine *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::CHORD_LINE_TYPE);
    write_property(item, xml, Pid::CHORD_LINE_STRAIGHT);
    write_property(item, xml, Pid::CHORD_LINE_WAVY);
    write_property(item, xml, Pid::PLAY);
    xml.tag("lengthX", item->length_x(), 0.0);
    xml.tag("lengthY", item->length_y(), 0.0);
    // Policy precedes generic point properties, including the user position.
    if (!item->size_is_spatium_dependent()) {
        xml.tag("sizeIsSpatiumDependent", false);
    }
    write_item_properties(item, xml, ctx);
    if (item->has_source_offsets()) {
        loia::Array<PointF, 4> offsets{};
        if (ctx.transaction_snapshot() || xml.round_trip_doubles()) {
            offsets = item->source_offsets();
        } else {
            const auto offsets_res = item->xml_source_offsets();
            if (!offsets_res) {
                xml.fail(loia::String(offsets_res.error()));
                return;
            }
            offsets = *offsets_res;
        }
        // Emit all four in 5.00, including zeros and dormant straight/wavy controls.
        // In 4.70, omit inactive or zero controls.
        static constexpr const char *names[4]{"o1", "o2", "o3", "o4"};
        for (loia::usize i = 0; i < 4; ++i) {
            if (ctx.converts(Feature470Id::LEGACY_CHORDLINE_OFFSETS) &&
                (item->chord_line_type() == ChordLineType::NOTYPE || item->is_wavy() || (item->is_straight() && (i == 1 || i == 2)) ||
                 (offsets[i].x() == 0.0 && offsets[i].y() == 0.0))) {
                continue;
            }
            const auto x_text = chord_line_number_text(offsets[i].x());
            const auto y_text = chord_line_number_text(offsets[i].y());
            if (!x_text || !y_text) {
                xml.fail("Native coordinate serialization failed");
                return;
            }
            xml.tag(names[i], {{"x", *x_text}, {"y", *y_text}});
        }
    } else if (item->modified()) {
        const PainterPath &path = item->legacy_absolute_path();
        loia::usize n = path.element_count();
        const double spatium = (ctx.transaction_snapshot() || xml.round_trip_doubles()) ? 1.0 : item->style().spatium();
        xml.start_element("Path");
        for (loia::usize i = 0; i < n; ++i) {
            const PainterPath::Element &e = path.element_at(i);
            double x = e.x / spatium;
            double y = e.y / spatium;
            xml.tag("Element", {{"type", int(e.type)}, {"x", x}, {"y", y}});
        }
        xml.end_element();
    }
    xml.end_element();
}

void TWrite::write(const Clef *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::CLEF_TYPE_CONCERT);
    write_property(item, xml, Pid::CLEF_TYPE_TRANSPOSING);
    write_property(item, xml, Pid::CLEF_TO_BARLINE_POS);
    if (item->is_header()) {
        xml.tag("isHeader", true);
    }
    write_property(item, xml, Pid::IS_COURTESY);
    if (!item->show_courtesy()) {
        xml.tag("showCourtesyClef", item->show_courtesy());
    }
    if (item->for_instrument_change()) {
        xml.tag("forInstrumentChange", item->for_instrument_change());
    }
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Capo *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::ACTIVE);
    write_property(item, xml, Pid::CAPO_FRET_POSITION);
    write_property(item, xml, Pid::CAPO_GENERATE_TEXT);
    write_property(item, xml, Pid::CAPO_TRANSPOSE_MODE);

    for (string_idx_t idx : item->params().ignored_strings) {
        xml.start_element("string", {{"no", idx}});
        xml.tag("apply", false);
        xml.end_element();
    }

    write_properties(static_cast<const StaffTextBase *>(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Dynamic *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::DYNAMIC_TYPE);
    write_property(item, xml, Pid::VELOCITY);
    write_property(item, xml, Pid::AVOID_BARLINES);
    write_property(item, xml, Pid::CENTER_ON_NOTEHEAD);
    write_property(item, xml, Pid::PLAY);
    write_property(item, xml, Pid::ANCHOR_TO_END_OF_PREVIOUS);

    if (item->is_velocity_change_available()) {
        write_property(item, xml, Pid::VELO_CHANGE);
        write_property(item, xml, Pid::VELO_CHANGE_SPEED);
    }

    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Expression *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write_properties(const TextBase *item, XmlWriter &xml, WriteContext &ctx, bool write_text) {
    if (item->has_voice_assignment_properties()) {
        write_property(item, xml, Pid::VOICE_ASSIGNMENT);
        write_property(item, xml, Pid::DIRECTION);
        write_property(item, xml, Pid::CENTER_BETWEEN_STAVES);
    }

    write_property(item, xml, Pid::TEXT_STYLE);
    const bool wrote_470_placement = ctx.is_470() && !item->has_voice_assignment_properties() && !item->is_styled(Pid::PLACEMENT) &&
                                     !item->offset().is_null() &&
                                     loia::any_of(item->styled_properties()->begin(), item->styled_properties()->end(),
                                                  [](const StyledProperty &spp) { return spp.pid == Pid::PLACEMENT; });
    if (wrote_470_placement) {
        write_property(item, xml, Pid::PLACEMENT, item->is_fingering());
    }
    write_item_properties(item, xml, ctx);

    for (const StyledProperty &spp : *item->styled_properties()) {
        if (wrote_470_placement && spp.pid == Pid::PLACEMENT) continue;
        write_property(item, xml, spp.pid, (item->is_fingering() && spp.pid == Pid::PLACEMENT) || spp.pid == Pid::GLISS_STYLE);
    }

    for (const auto &spp : *text_style(item->text_style_type())) {
        if (item->is_styled(spp.pid) ||
            (spp.pid == Pid::FONT_SIZE && item->get_property(spp.pid).to_double() == TextBase::undefined_font_size) ||
            (spp.pid == Pid::FONT_FACE && item->get_property(spp.pid).value<loia::String>() == TextBase::undefined_font_family)) {
            continue;
        }
        write_property(item, xml, spp.pid);
    }
    if (write_text && (!item->is_dynamic() || to_dynamic(item)->has_custom_text())) {
        xml.write_xml("text", item->xml_text(), true);
    }

    write_property(item, xml, Pid::TEXT_LINKED_TO_MASTER);
}

void TWrite::write(const Fermata *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", SymNames::name_for_sym_id(item->sym_id()));
    write_property(item, xml, Pid::TIME_STRETCH);
    write_property(item, xml, Pid::PLAY);
    write_property(item, xml, Pid::MIN_DISTANCE);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const FiguredBass *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    if (!item->on_note()) {
        xml.tag("onNote", item->on_note());
    }
    if (item->ticks().is_not_zero()) {
        xml.tag_fraction("ticks", item->ticks());
    }
    // if unparseable items, write full text data
    if (item->items().size() < 1) {
        write_properties(to_text_base(item), xml, ctx, true);
    } else {
        //            if (textStyleType() != StyledPropertyListIdx::FIGURED_BASS)
        //                  // if all items parsed and not unstiled, we simply have a special style: write it
        //                  xml.tag("style", textStyle().name());
        for (FiguredBassItem *f_b_item : item->items()) {
            write(f_b_item, xml, ctx);
        }
        write_styled_properties(item, xml);
        write_item_properties(item, xml, ctx);
    }
    xml.end_element();
}

void TWrite::write(const FiguredBassItem *item, XmlWriter &xml, WriteContext &) {
    xml.start_element("FiguredBassItem", item);
    xml.tag("brackets", {{"b0", int(item->parenth1())},
                         {"b1", int(item->parenth2())},
                         {"b2", int(item->parenth3())},
                         {"b3", int(item->parenth4())},
                         {"b4", int(item->parenth5())}});

    if (item->prefix() != FiguredBassItem::Modifier::NONE) {
        xml.tag("prefix", int(item->prefix()));
    }
    if (item->digit() != ::engrave::score::fbi_digit_none) {
        xml.tag("digit", item->digit());
    }
    if (item->suffix() != FiguredBassItem::Modifier::NONE) {
        xml.tag("suffix", int(item->suffix()));
    }
    if (item->cont_line() != FiguredBassItem::ContLine::NONE) {
        xml.tag("continuationLine", int(item->cont_line()));
    }
    xml.end_element();
}

void TWrite::write(const Fingering *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const FretDiagram *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    static constexpr loia::Array<Pid, 10> pids{{Pid::MIN_DISTANCE, Pid::FRET_OFFSET, Pid::FRET_FRETS, Pid::FRET_STRINGS, Pid::FRET_NUT,
                                                Pid::MAG, Pid::ORIENTATION, Pid::FRET_SHOW_FINGERINGS, Pid::FRET_FINGERING,
                                                Pid::EXCLUDE_VERTICAL_ALIGN}};

    // Write properties first and only once
    for (Pid p : pids) {
        write_property(item, xml, p);
    }
    write_item_properties(item, xml, ctx);

    if (item->harmony()) {
        write(item->harmony(), xml, ctx);
    }

    xml.start_element("fretDiagram");
    {
        for (int i = 0; i < item->strings(); ++i) {
            FretItem::Marker m = item->marker(i);
            loia::Vec<FretItem::Dot> all_dots = item->dot(i);

            bool dot_exists = false;
            for (auto const &d : all_dots) {
                if (d.exists()) {
                    dot_exists = true;
                    break;
                }
            }

            // Only write a string if we have anything to write
            if (!dot_exists && !m.exists()) {
                continue;
            }

            // Start the string writing
            xml.start_element("string", {{"no", i}});

            // Write marker
            if (m.exists()) {
                xml.tag("marker", FretItem::marker_type_to_name(m.mtype));
            }

            // Write any dots
            for (auto const &d : all_dots) {
                if (d.exists()) {
                    // TODO: write fingering
                    xml.tag("dot", {{"fret", d.fret}}, FretItem::dot_type_to_name(d.dtype));
                }
            }

            xml.end_element();
        }

        for (int fi = 1; fi <= item->frets(); ++fi) {
            FretItem::Barre b = item->barre(fi);
            if (!b.exists()) {
                continue;
            }

            xml.tag("barre", {{"start", b.start_string}, {"end", b.end_string}}, fi);
        }
    }
    xml.end_element();
    xml.end_element();
}

void TWrite::write(const Glissando *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    xml.tag_property("text", item->text(), item->property_default(Pid::GLISS_TEXT));

    if (ctx.clipboardmode() && item->is_harp_gliss()) {
        xml.tag_property("isHarpGliss", PropertyValue(true));
    }

    for (auto id : loia::Array{Pid::GLISS_SHIFT, Pid::GLISS_EASEIN, Pid::GLISS_EASEOUT}) {
        write_property(item, xml, id);
    }

    write_properties(static_cast<const SLine *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const GuitarBend *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    if (ctx.converts(Feature470Id::LEGACY_GUITAR_BEND_TYPE)) {
        xml.tag("guitarBendType", legacy_guitar_bend_type(item->bend_type()));
    } else {
        xml.tag("guitarBendType", TConv::to_xml(item->bend_type()));
    }
    xml.tag("bendStartTimeFactor", item->start_time_factor());
    xml.tag("bendEndTimeFactor", item->end_time_factor());

    if (item->target_time_factor().has_value()) {
        xml.tag("bendTargetTimeFactor", item->target_time_factor().value());
    }

    write_property(item, xml, Pid::DIRECTION);
    write_property(item, xml, Pid::BEND_SHOW_HOLD_LINE);
    if (item->is_dive()) {
        write_property(item, xml, Pid::GUITAR_DIVE_TAB_POS);
        write_property(item, xml, Pid::VIBRATO_LINE_TYPE);
        write_property(item, xml, Pid::GUITAR_DIVE_IS_SLACK);
        if (item->bend_type() == GuitarBendType::DIP || item->overlapping_bend_or_dive()) {
            write_property(item, xml, Pid::GUITAR_BEND_AMOUNT);
        }
    }

    write_properties(static_cast<const SLine *>(item), xml, ctx);

    write_authored_spanner(item, AuthoredChildRole::HOLD_LINE, "GuitarBendHold", false, xml, ctx);

    xml.end_element();
}

void TWrite::write_properties(const SLine *item, XmlWriter &xml, WriteContext &ctx) {
    const bool wrote_470_placement = ctx.is_470() && !item->has_voice_assignment_properties() && !item->is_styled(Pid::PLACEMENT) &&
                                     !item->offset().is_null() &&
                                     loia::any_of(item->styled_properties()->begin(), item->styled_properties()->end(),
                                                  [](const StyledProperty &spp) { return spp.pid == Pid::PLACEMENT; });
    if (wrote_470_placement) {
        write_property(item, xml, Pid::PLACEMENT);
    }
    write_properties(static_cast<const Spanner *>(item), xml, ctx);
    if (item->diagonal()) {
        xml.tag("diagonal", item->diagonal());
    }

    for (Pid pid : loia::Array{Pid::LINE_WIDTH, Pid::LINE_STYLE, Pid::DASH_LINE_LEN, Pid::DASH_GAP_LEN}) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }

    for (const StyledProperty &spp : *item->styled_properties()) {
        if (wrote_470_placement && spp.pid == Pid::PLACEMENT) continue;
        write_property(item, xml, spp.pid, (item->is_fingering() && spp.pid == Pid::PLACEMENT) || spp.pid == Pid::GLISS_STYLE);
    }

    write_authored_segments(item, false, xml, ctx);
}

void TWrite::write_properties(const Spanner *item, XmlWriter &xml, WriteContext &ctx) {
    write_property(item, xml, Pid::PLAY);
    if (!ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        if (item->anchor() == Spanner::Anchor::SEGMENT) {
            int t2 = static_cast<int>(item->track2()) + ctx.track_diff();
            xml.tag("track2", t2);
            xml.tag_fraction("startTick", item->tick(),
                             /* default = */ Fraction(-1, 0)); // Need to be able to write start of score, so a different default is needed
            xml.tag_fraction("ticks", item->ticks());
        } else {
            const bool is_partial_tie_or_lv = item->is_partial_tie() || item->is_laissez_vib();
            const bool has_start_end_elements = item->start_element() && item->end_element();
            IF_ASSERT_FAILED(is_partial_tie_or_lv || has_start_end_elements) {
                write_item_properties(item, xml, ctx);
                return;
            }
            if (EngravingItem *start_el = item->start_element()) {
                const EID start_el_eid = start_el->eid();
                if (!start_el_eid.is_valid()) {
                    xml.fail("native writer: missing spanner start EID");
                    return;
                }
                tag_eid(xml, "startElement", start_el_eid);
            }
            if (EngravingItem *end_el = item->end_element()) {
                const EID end_el_eid = end_el->eid();
                if (!end_el_eid.is_valid()) {
                    xml.fail("native writer: missing spanner end EID");
                    return;
                }
                tag_eid(xml, "endElement", end_el_eid);
            }
        }
    }
    write_item_properties(item, xml, ctx);
}

void TWrite::write(const GradualTempoChange *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    for (Pid pid : loia::Array{Pid::TEMPO_CHANGE_TYPE, Pid::TEMPO_EASING_METHOD, Pid::TEMPO_CHANGE_FACTOR, Pid::SNAP_AFTER}) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const TextLineBase *item, XmlWriter &xml, WriteContext &ctx) {
    for (Pid pid : TextLineBase::text_line_base_property_ids()) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }

    write_properties(static_cast<const SLine *>(item), xml, ctx);
}

void TWrite::write(const Groups *item, XmlWriter &xml, WriteContext &) {
    xml.start_element("Groups");
    for (const GroupNode &n : item->nodes()) {
        xml.tag("Node", {{"pos", n.pos}, {"action", n.action}});
    }
    xml.end_element();
}

void TWrite::write(const Hairpin *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", int(item->hairpin_type()));

    for (Pid pid : loia::Array{Pid::VELO_CHANGE, Pid::HAIRPIN_CIRCLEDTIP, Pid::SINGLE_NOTE_DYNAMICS, Pid::VELO_CHANGE_METHOD,
                               Pid::VOICE_ASSIGNMENT, Pid::DIRECTION, Pid::CENTER_BETWEEN_STAVES, Pid::SNAP_BEFORE, Pid::SNAP_AFTER,
                               Pid::HAIRPIN_HEIGHT, Pid::HAIRPIN_CONT_HEIGHT}) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }

    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const HammerOnPullOff *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::PARTIAL_SPANNER_DIRECTION);

    write_properties(to_slur(item), xml, ctx);

    xml.end_element();
}

static void write_harmony_info(const HarmonyInfo *item, const Harmony *h, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element("harmonyInfo");
    if (item->root_tpc() != Tpc::TPC_INVALID || item->bass_tpc() != Tpc::TPC_INVALID) {
        int r_root_tpc = item->root_tpc();
        int r_bass_tpc = item->bass_tpc();
        if (h->staff()) {
            // parent can be a fret diagram
            const Segment *segment = h->get_parent_seg();
            Fraction tick = segment ? segment->tick() : Fraction(-1, 1);
            const Interval &interval = h->staff()->transpose(tick);
            if (ctx.clipboardmode() && !h->score()->style().style_b(Sid::CONCERT_PITCH) && interval.chromatic) {
                r_root_tpc = Transpose::transpose_tpc(item->root_tpc(), interval, true);
                r_bass_tpc = Transpose::transpose_tpc(item->bass_tpc(), interval, true);
            }
        }

        if (item->id() > 0) {
            xml.tag("extension", item->id());
        }
        // parser uses leading "=" as a hidden specifier for minor
        // this may or may not currently be incorporated into _textName
        loia::String write_name = item->text_name();
        if (item->parsed_chord() && item->parsed_chord()->name().starts_with('=') && !write_name.starts_with('=')) {
            write_name = "=" + write_name;
        }
        if (!write_name.empty()) {
            xml.tag("name", write_name);
        }
        if (r_root_tpc != Tpc::TPC_INVALID) {
            xml.tag("root", r_root_tpc);
        }
        if (r_bass_tpc != Tpc::TPC_INVALID) {
            xml.tag("bass", r_bass_tpc);
        }
    } else {
        xml.tag("name", item->text_name());
    }

    xml.end_element();
}

void TWrite::write(const Harmony *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->chords().empty()) {
        return;
    }
    xml.start_element(item);
    write_property(item, xml, Pid::HARMONY_TYPE);
    write_property(item, xml, Pid::PLAY);

    //! needed to genarate harmony_to_diagram.xml
    // xml.tag("name", item->harmonyName());

    // check tpcs valid?
    if (item->root_case() != NoteCaseType::CAPITAL) {
        if (ctx.converts(Feature470Id::LEGACY_HARMONY_CASE)) {
            xml.tag("rootCase", legacy_note_case(item->root_case()));
        } else {
            xml.tag("rootCase", TConv::to_xml(item->root_case()));
        }
    }

    if (item->bass_case() != NoteCaseType::CAPITAL) {
        if (ctx.converts(Feature470Id::LEGACY_HARMONY_CASE)) {
            xml.tag("bassCase", legacy_note_case(item->bass_case()));
        } else {
            xml.tag("bassCase", TConv::to_xml(item->bass_case()));
        }
    }

    for (const auto &entry : item->chords()) {
        const HarmonyInfo *info = entry.get();
        write_harmony_info(info, item, xml, ctx);
    }

    for (const HDegree &hd : item->degree_list()) { // Do we really still need this?
        HDegreeType tp = hd.type();
        if (tp == HDegreeType::ADD || tp == HDegreeType::ALTER || tp == HDegreeType::SUBTRACT) {
            xml.start_element("degree");
            xml.tag("degree-value", hd.value());
            xml.tag("degree-alter", hd.alter());
            switch (tp) {
                case HDegreeType::ADD: xml.tag("degree-type", "add"); break;
                case HDegreeType::ALTER: xml.tag("degree-type", "alter"); break;
                case HDegreeType::SUBTRACT: xml.tag("degree-type", "subtract"); break;
                default: break;
            }
            xml.end_element();
        }
    }

    write_property(item, xml, Pid::HARMONY_DO_NOT_STACK_MODIFIERS);
    if (!ctx.converts(Feature470Id::LEGACY_NEUTRAL_EXCLUDE_V_ALIGN) || item->get_property(Pid::EXCLUDE_VERTICAL_ALIGN).to_bool()) {
        write_property(item, xml, Pid::EXCLUDE_VERTICAL_ALIGN);
    }
    write_properties(to_text_base(item), xml, ctx, false);
    //Pid::HARMONY_VOICE_LITERAL, Pid::HARMONY_VOICING, Pid::HARMONY_DURATION
    //written by the above function call because they are part of element style
    xml.end_element();
}

void TWrite::write(const HarmonicMark *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const HarpPedalDiagram *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::HARP_IS_DIAGRAM);

    // Write vector of harp strings.  Order is always D, C, B, E, F, G, A
    xml.start_element("pedalState");
    for (loia::usize idx = 0; idx < item->get_pedal_state().size(); idx++) {
        xml.tag("string", {{"name", idx}}, static_cast<int>(item->get_pedal_state()[idx]));
    }
    xml.end_element();

    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write_properties(const BSymbol *item, XmlWriter &xml, WriteContext &ctx) {
    for (const EngravingItem *e : item->leafs()) {
        write_item(e, xml, ctx);
    }
    write_item_properties(item, xml, ctx);
}

void TWrite::write(const Image *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const BSymbol *>(item), xml, ctx);

    if (const ImageStoreItem *store_item = item->store_item()) {
        const loia::String hash_name = store_item->hash_name();
        xml.tag("path", hash_name.view());
    } else {
        xml.tag("path", loia::StrView{});
    }

    write_property(item, xml, Pid::AUTOSCALE);
    write_property(item, xml, Pid::SIZE);
    write_property(item, xml, Pid::LOCK_ASPECT_RATIO);
    write_property(item, xml, Pid::SIZE_IS_SPATIUM);

    xml.end_element();
}

void TWrite::write(const Instrument *item, XmlWriter &xml, WriteContext &ctx, const Part *part, const EngravingObject *owner) {
    if (item->id().empty()) {
        xml.start_element("Instrument");
    } else {
        xml.start_element("Instrument", {{"id", item->id()}});
    }

    if (!item->sound_id().empty()) {
        xml.tag("soundId", item->sound_id());
    }

    if (ctx.converts(Feature470Id::LEGACY_INSTRUMENT_NAMES)) {
        const EngravingObject *name_owner = owner ? owner : static_cast<const EngravingObject *>(part);
        if (const auto *sp = name_owner ? score_plan_470(name_owner->score(), ctx) : nullptr) {
            if (const auto it = sp->legacy_instrument_names.find(name_owner); it != sp->legacy_instrument_names.end()) {
                for (const Write470InstrumentName &name : it->second) {
                    const char *tag = name.long_name ? "longName" : "shortName";
                    const loia::String text(name.xml_text.view());
                    if (name.position) {
                        xml.write_xml(tag, {{"pos", name.position}}, text);
                    } else {
                        xml.write_xml(tag, text);
                    }
                }
            }
        }
    } else if (!item->instrument_label().empty()) {
        write(item->instrument_label(), xml);
    }

    //      if (!_trackName.empty())
    xml.tag("trackName", item->track_name());
    if (item->min_pitch_p() > ::engrave::score::min_pitch) {
        xml.tag("minPitchP", item->min_pitch_p());
    }
    if (item->max_pitch_p() < ::engrave::score::max_pitch) {
        xml.tag("maxPitchP", item->max_pitch_p());
    }
    if (item->min_pitch_a() > ::engrave::score::min_pitch) {
        xml.tag("minPitchA", item->min_pitch_a());
    }
    if (item->max_pitch_a() < ::engrave::score::max_pitch) {
        xml.tag("maxPitchA", item->max_pitch_a());
    }
    if (item->transpose().diatonic) {
        xml.tag("transposeDiatonic", item->transpose().diatonic);
    }
    if (item->transpose().chromatic) {
        xml.tag("transposeChromatic", item->transpose().chromatic);
    }
    if (!item->music_xml_id().empty()) {
        xml.tag("instrumentId", item->music_xml_id());
    }
    if (item->use_drumset()) {
        xml.tag("useDrumset", item->use_drumset());
        item->drumset()->save(xml);
    }
    for (loia::usize i = 0; i < item->cleff_type_count(); ++i) {
        ClefTypeList ct = item->clef_type(i);
        if (ct.concert_clef == ct.transposing_clef) {
            if (ct.concert_clef != ClefType::G) {
                if (i) {
                    xml.tag("clef", {{"staff", i + 1}}, TConv::to_xml(ct.concert_clef));
                } else {
                    xml.tag("clef", TConv::to_xml(ct.concert_clef));
                }
            }
        } else {
            if (i) {
                xml.tag("concertClef", {{"staff", i + 1}}, TConv::to_xml(ct.concert_clef));
                xml.tag("transposingClef", {{"staff", i + 1}}, TConv::to_xml(ct.transposing_clef));
            } else {
                xml.tag("concertClef", TConv::to_xml(ct.concert_clef));
                xml.tag("transposingClef", TConv::to_xml(ct.transposing_clef));
            }
        }
    }

    if (item->single_note_dynamics() != item->get_single_note_dynamics_from_template()) {
        xml.tag("singleNoteDynamics", item->single_note_dynamics());
    }

    if (item->glissando_style() != GlissandoStyle::CHROMATIC) {
        xml.tag("glissandoStyle", TConv::to_xml(item->glissando_style()));
    }

    if (!item->string_data()->is_null()) {
        write(item->string_data(), xml);
    }

    for (const NamedEventList &a : item->midi_actions()) {
        write(&a, xml, "MidiAction");
    }
    for (const MidiArticulation &a : item->articulation()) {
        write(&a, xml);
    }
    for (const InstrChannel *a : item->channel()) {
        write(a, xml, part, ctx.omit_environment);
    }
    xml.end_element();
}

static void midi_event_write(const MidiCoreEvent &e, XmlWriter &xml) {
    switch (e.type()) {
        case ME_NOTEON: xml.tag("note-on", {{"channel", e.channel()}, {"pitch", e.pitch()}, {"velo", e.velo()}}); break;

        case ME_NOTEOFF: xml.tag("note-off", {{"channel", e.channel()}, {"pitch", e.pitch()}, {"velo", e.velo()}}); break;

        case ME_CONTROLLER:
            if (e.controller() == CTRL_PROGRAM) {
                if (e.channel() == 0) {
                    xml.tag("program", {{"value", e.value()}});
                } else {
                    xml.tag("program", {{"channel", e.channel()}, {"value", e.value()}});
                }
            } else {
                if (e.channel() == 0) {
                    xml.tag("controller", {{"ctrl", e.controller()}, {"value", e.value()}});
                } else {
                    xml.tag("controller", {{"channel", e.channel()}, {"ctrl", e.controller()}, {"value", e.value()}});
                }
            }
            break;
        default: LOGD("MidiCoreEvent::write: unknown type"); break;
    }
}

void TWrite::write(const InstrChannel *item, XmlWriter &xml, const Part *part, bool omit_environment) {
    if (item->name().empty() || item->name() == InstrChannel::default_name) {
        xml.start_element("Channel");
    } else {
        xml.start_element("Channel", {{"name", item->name()}});
    }
    if (item->color() != InstrChannel::default_color) {
        xml.tag("color", item->color());
    }

    for (const MidiCoreEvent &e : item->init_list()) {
        if (e.type() == ME_INVALID) {
            continue;
        }
        if (e.type() == ME_CONTROLLER) {
            // Don't write bank if automatically switched, but always write if switched by the user
            if (e.data_a() == CTRL_HBANK && e.data_b() == 0 && !item->user_bank_controller()) {
                continue;
            }
            if (e.data_a() == CTRL_LBANK && e.data_b() == 0 && !item->user_bank_controller()) {
                continue;
            }
            if (e.data_a() == CTRL_VOLUME && e.data_b() == 100) {
                continue;
            }
            if (e.data_a() == CTRL_PANPOT && e.data_b() == 64) {
                continue;
            }
            if (e.data_a() == CTRL_REVERB_SEND && e.data_b() == 0) {
                continue;
            }
            if (e.data_a() == CTRL_CHORUS_SEND && e.data_b() == 0) {
                continue;
            }
        }

        midi_event_write(e, xml);
    }
    if (!omit_environment) xml.tag("synti", item->synti());

    if (part && part->master_score()->export_midi_mapping() && part->score() == part->master_score()) {
        xml.tag("midiPort", part->master_score()->midi_mapping(item->channel())->port());
        xml.tag("midiChannel", part->master_score()->midi_mapping(item->channel())->channel());
    }
    for (const NamedEventList &a : item->midi_actions) {
        write(&a, xml, "MidiAction");
    }
    for (const MidiArticulation &a : item->articulation) {
        write(&a, xml);
    }
    xml.end_element();
}

void TWrite::write(const MidiArticulation *item, XmlWriter &xml) {
    if (item->name.empty()) {
        xml.start_element("Articulation");
    } else {
        xml.start_element("Articulation", {{"name", item->name}});
    }
    if (!item->descr.empty()) {
        xml.tag("descr", item->descr);
    }
    xml.tag("velocity", item->velocity);
    xml.tag("gateTime", item->gate_time);
    xml.end_element();
}

void TWrite::write(const StaffLabel &item, XmlWriter &xml) {
    xml.start_element("StaffLabel");
    write_properties(item, xml);
    xml.end_element();
}

void TWrite::write_properties(const StaffLabel &item, XmlWriter &xml) {
    loia::String long_name = item.long_name();
    if (!long_name.empty()) {
        xml.write_xml("longName", long_name, true);
    }

    loia::String short_name = item.short_name();
    if (!short_name.empty()) {
        xml.write_xml("shortName", short_name, true);
    }
}

void TWrite::write(const InstrumentLabel &item, XmlWriter &xml) {
    xml.start_element("InstrumentLabel");
    write_properties(item, xml);
    xml.end_element();
}

void TWrite::write_properties(const InstrumentLabel &item, XmlWriter &xml) {
    write_properties(static_cast<StaffLabel>(item), xml);

    loia::String transposition = item.transposition();
    if (!transposition.empty()) {
        xml.write_xml("transposition", transposition, true);
    }

    if (!item.show_transposition_long()) {
        xml.tag("showTranspositionLong", item.show_transposition_long());
    }

    if (!item.show_transposition_short()) {
        xml.tag("showTranspositionShort", item.show_transposition_short());
    }

    if (item.number() != 0) {
        xml.tag("number", item.number());
    }

    if (!item.show_number_long()) {
        xml.tag("showNumberLong", item.show_number_long());
    }

    if (!item.show_number_short()) {
        xml.tag("showNumberShort", item.show_number_short());
    }

    if (item.use_custom_name()) {
        xml.tag("useCustomName", item.use_custom_name());
    }

    if (!item.custom_name_long().empty()) {
        xml.write_xml("customNameLong", item.custom_name_long());
    }

    if (!item.custom_name_short().empty()) {
        xml.write_xml("customNameShort", item.custom_name_short());
    }

    if (!item.allow_group_name()) {
        xml.tag("allowGroupName", item.allow_group_name());
    }

    if (!item.custom_name_long_group().empty()) {
        xml.write_xml("customNameLongGroup", item.custom_name_long_group());
    }

    if (!item.custom_name_short_group().empty()) {
        xml.write_xml("customNameShortGroup", item.custom_name_short_group());
    }

    if (item.use_custom_group_name()) {
        xml.tag("useCustomGroupName", item.use_custom_group_name());
    }

    if (!item.custom_name_long_individual().empty()) {
        xml.write_xml("customNameLongIndividual", item.custom_name_long_individual());
    }

    if (!item.custom_name_short_individual().empty()) {
        xml.write_xml("customNameShortIndividual", item.custom_name_short_individual());
    }

    if (item.use_custom_individual_name()) {
        xml.tag("useCustomIndividualName", item.use_custom_individual_name());
    }
}

void TWrite::write(const NamedEventList *item, XmlWriter &xml, loia::StrView n) {
    xml.start_element(n, {{"name", item->name}});
    if (!item->descr.empty()) {
        xml.tag("descr", item->descr);
    }
    for (const MidiCoreEvent &e : item->events) {
        midi_event_write(e, xml);
    }
    xml.end_element();
}

void TWrite::write(const InstrumentChange *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write(item->instrument(), xml, ctx, item->part(), item);
    if (item->init()) {
        xml.tag("init", item->init());
    }
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Jump *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.tag("jumpTo", item->jump_to());
    xml.tag("playUntil", item->play_until());
    xml.tag("continueAt", item->continue_at());
    write_property(item, xml, Pid::PLAY_REPEATS);
    xml.end_element();
}

void TWrite::write(const KeySig *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_item_properties(item, xml, ctx);
    if (item->is_atonal()) {
        xml.tag("custom", 1);
    } else {
        xml.tag("concertKey", int(item->concert_key()));
        if (item->concert_key() != item->key()) {
            xml.tag("actualKey", int(item->key()));
        }
        if (item->is_custom()) {
            xml.tag("custom", 1);
            for (const CustDef &cd : item->custom_key_defs()) {
                xml.start_element("CustDef");
                xml.tag("sym", SymNames::name_for_sym_id(cd.sym));
                xml.tag("def", {{"degree", cd.degree}, {"xAlt", cd.x_alt.val()}, {"octAlt", cd.oct_alt}});
                xml.end_element();
            }
        }
    }

    if (item->mode() != KeyMode::UNKNOWN) {
        xml.tag("mode", TConv::to_xml(item->mode()));
    }

    // A custom numbering writes its whole tonic. Under the score key the tonic is
    // inactive, but an authored one is kept for a later switch back to custom.
    const bool custom_numbering = item->jianpu_numbering() != JianpuNumbering::FOLLOW_SCORE_KEY;
    if (custom_numbering) {
        xml.tag("jianpuNumbering", TConv::to_xml(item->jianpu_numbering()));
    }
    if (custom_numbering || (!ctx.converts(Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG) && item->jianpu_tonic_key() != Key::C)) {
        xml.tag("jianpuTonicKey", TConv::to_xml(item->jianpu_tonic_key()));
    }
    if (custom_numbering || (!ctx.converts(Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG) && item->jianpu_tonic_mode() != KeyMode::MAJOR)) {
        xml.tag("jianpuTonicMode", TConv::to_xml(item->jianpu_tonic_mode()));
    }

    write_property(item, xml, Pid::SHOW_COURTESY);
    write_property(item, xml, Pid::IS_COURTESY);

    if (item->for_instrument_change()) {
        xml.tag("forInstrumentChange", true);
    }
    xml.end_element();
}

void TWrite::write(const LaissezVib *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::MIN_LENGTH);
    write_property(item, xml, Pid::TIE_PLACEMENT);
    write_properties(static_cast<const SlurTie *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const LayoutBreak *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_item_properties(item, xml, ctx);

    for (auto id : loia::Array{Pid::LAYOUT_BREAK, Pid::PAUSE, Pid::START_WITH_LONG_NAMES, Pid::START_WITH_MEASURE_ONE,
                               Pid::FIRST_SYSTEM_INDENTATION, Pid::SHOW_COURTESY}) {
        write_property(item, xml, id);
    }

    xml.end_element();
}

void TWrite::write(const LetRing *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Location *item, XmlWriter &xml, WriteContext &) {
    static constexpr Location rel_defaults = Location::relative();

    DO_ASSERT(item->is_relative());
    xml.start_element("location");
    xml.tag("staves", item->staff(), rel_defaults.staff());
    xml.tag("voices", item->voice(), rel_defaults.voice());
    xml.tag("measures", item->measure(), rel_defaults.measure());
    xml.tag_fraction("fractions", item->frac().reduced(), rel_defaults.frac());
    xml.tag("grace", item->grace_index(), rel_defaults.grace_index());
    xml.tag("notes", item->note(), rel_defaults.note());
    xml.tag("timeTick", item->is_time_tick(), false);
    xml.end_element();
}

void TWrite::write(const Lyrics *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::VERSE);
    if (item->syllabic() != LyricsSyllabic::SINGLE) {
        xml.tag("syllabic", TConv::to_xml(item->syllabic()));
    }
    write_property(item, xml, Pid::LYRIC_TICKS);
    write_property(item, xml, Pid::CENTER_BETWEEN_STAVES);

    write_properties(to_text_base(item), xml, ctx, true);
    if (item->separator() && !item->separator()->generated()) {
        write(item->separator(), xml, ctx);
    }
    xml.end_element();
}

void TWrite::write(const LyricsLine *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const SLine *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Marker *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.tag("label", item->label());
    write_property(item, xml, Pid::MARKER_TYPE);
    write_property(item, xml, Pid::MARKER_CENTER_ON_SYMBOL);
    xml.end_element();
}

void TWrite::write(const MeasureNumber *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const MeasureRepeat *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::SUBTYPE);
    write_properties(to_rest(item), xml, ctx);
    if (!ctx.converts(Feature470Id::LEGACY_NEUTRAL_REPEAT_OFFSET) || !item->number_offset().is_zero()) {
        write_property(item, xml, Pid::MEASURE_REPEAT_NUMBER_OFFSET);
    }
    write_items(item->el(), xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const Rest *item, XmlWriter &xml, WriteContext &ctx) { write_properties(to_chord_rest(item), xml, ctx); }

void TWrite::write(const MMRest *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element("Rest"); // for compatibility, see also Measure::readVoice()
    write_properties(to_chord_rest(item), xml, ctx);
    write_property(item, xml, Pid::MMREST_NUMBER_OFFSET);
    write_property(item, xml, Pid::MMREST_NUMBER_VISIBLE);
    for (const auto &carrier : item->authored_overrides.carriers())
        if (carrier.child.role == AuthoredChildRole::DOT) write_authored_child(item, carrier.child, "NoteDot", xml, ctx);
    write_items(item->el(), xml, ctx);
    xml.end_element();
}

void TWrite::write_decoration(const Measure &first, const MMRestDecoration &record, XmlWriter &xml, WriteContext &ctx) {
    auto *last = first.score()->resolve(record.last);
    if (!last || record.empty()) return;
    xml.start_element("MMRestDecoration", {{"last", last->eid().to_string()}});
    xml.start_element("Rest");
    const auto &table = record.authored;
    auto write_entries = [&](AuthoredChildKey key) {
        for (const auto &entry : table.entries())
            if (entry.child == key) write_authored_property(&first, key, xml, ctx, entry.pid, &table);
    };
    write_entries({});
    for (const auto &carrier : table.carriers()) {
        xml.start_element("NoteDot");
        if (carrier.legacy_eid.is_valid()) tag_eid(xml, "eid", carrier.legacy_eid);
        if (carrier.track != engrave::base::nidx && carrier.track != ctx.cur_track())
            xml.tag("track", static_cast<int>(carrier.track) + ctx.track_diff());
        write_authored_unit(table, carrier.child, xml);
        write_entries(carrier.child);
        xml.end_element();
    }
    for (auto id : record.children) write_item(first.score()->resolve(id), xml, ctx);
    xml.end_element();
    if (record.up) xml.tag("vspacerUp", record.up->val());
    if (record.down) xml.tag(record.fixed ? "vspacerFixed" : "vspacerDown", record.down->val());
    xml.end_element();
}

void TWrite::write(const MMRestRange *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Note *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_item_properties(item, xml, ctx);

    if (item->accidental()) {
        write(item->accidental(), xml, ctx);
    }
    write_items(item->el(), xml, ctx);
    const auto &dot_carriers = item->authored_overrides.carriers();
    for (const auto &carrier : dot_carriers) {
        if (carrier.child.role == AuthoredChildRole::DOT) write_authored_child(item, carrier.child, "NoteDot", xml, ctx);
    }

    if (item->laissez_vib()) {
        write(item->laissez_vib(), xml, ctx);
    }

    if (item->incoming_partial_tie()) {
        write(item->incoming_partial_tie(), xml, ctx);
    }

    if (item->outgoing_partial_tie()) {
        write(item->outgoing_partial_tie(), xml, ctx);
    }

    if (!ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        if (Tie *tie_back = item->tie_back_non_partial()) {
            TWrite::write_item(tie_back, xml, ctx);
        }
    }

    if ((item->chord() == 0 || item->chord()->play_event_type() != PlayEventType::AUTO) && !item->play_events().empty()) {
        xml.start_element("Events");
        for (const NoteEvent &e : item->play_events()) {
            write(&e, xml, ctx);
        }
        xml.end_element();
    }
    for (Pid id : loia::Array{Pid::PITCH, Pid::CENT_OFFSET, Pid::TPC1, Pid::TPC2, Pid::SMALL, Pid::MIRROR_HEAD, Pid::DOT_POSITION,
                              Pid::HEAD_SCHEME, Pid::HEAD_GROUP, Pid::USER_VELOCITY, Pid::PLAY, Pid::TUNING, Pid::FRET, Pid::STRING,
                              Pid::GHOST, Pid::DEAD, Pid::HEAD_TYPE, Pid::FIXED, Pid::FIXED_LINE}) {
        if (id == Pid::HEAD_GROUP) {
            if (ctx.converts(Feature470Id::LEGACY_NOTE_DISPLAY))
                xml.tag_property(Pid::HEAD_GROUP, item->display_head_group(), NoteHeadGroup::HEAD_NORMAL);
            else if (const auto head = item->authored_head_group())
                xml.tag_property(Pid::HEAD_GROUP, *head);
        } else if (id == Pid::GHOST) {
            xml.tag_property(Pid::GHOST, item->ghost() || (ctx.converts(Feature470Id::LEGACY_NOTE_DISPLAY) && item->derived_bend_ghost()),
                             false);
        } else {
            write_property(item, xml, id);
        }
    }

    if (!ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        for (Spanner *e : item->spanner_back()) {
            TWrite::write_item(e, xml, ctx);
        }
    }

    for (EngravingItem *e : item->chord()->el()) {
        if (e->is_chord_line() && to_chord_line(e)->note() && to_chord_line(e)->note() == item) {
            write(to_chord_line(e), xml, ctx);
        }
    }

    if (item->override_bend_visibility_rules()) {
        xml.tag("overrideBendVisibilityRules", true);
    }

    write_property(item, xml, Pid::HIDE_GENERATED_PARENTHESES);

    if (ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        write_470_note_connectors(item, xml, ctx);
    }

    xml.end_element();
}

void TWrite::write(const NoteEvent *item, XmlWriter &xml, WriteContext &) {
    xml.start_element("Event");
    xml.tag("pitch", item->pitch(), 0);
    xml.tag("ontime", item->ontime(), 0);
    xml.tag("len", item->len(), NoteEvent::note_length);
    xml.end_element();
}

void TWrite::write(const NoteHead *item, XmlWriter &xml, WriteContext &ctx) { write(static_cast<const Symbol *>(item), xml, ctx); }

void TWrite::write(const NoteLine *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Ottava *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    for (Pid pid : loia::Array{Pid::OTTAVA_TYPE, Pid::NUMBERS_ONLY}) {
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Page *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    for (System *system : item->systems()) {
        write(system, xml, ctx);
    }
    xml.end_element();
}

void TWrite::write(const PalmMute *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Parenthesis *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::HORIZONTAL_DIRECTION);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Part *item, XmlWriter &xml, WriteContext &ctx) {
    if (!ctx.omits(Feature470Id::SHARED_PART) && item->is_shared_part()) {
        write(to_shared_part(item), xml, ctx);
        return;
    }

    if (ctx.omits(Feature470Id::SHARED_PART)) {
        xml.start_element("Part", item, {{"id", item->id().to_uint64()}});
    } else {
        xml.start_element(item, {{"id", item->id().to_uint64()}});
        write_item_eid(item, xml);
    }

    write_properties(item, xml, ctx);

    if (!ctx.omits(Feature470Id::SHARED_PART)) {
        if (SharedPart *shared_part = item->shared_part()) {
            DO_ASSERT(shared_part->eid().is_valid());
            tag_eid(xml, "sharedPart", shared_part->eid());
        }
    }

    xml.end_element();
}

void TWrite::write(const SharedPart *item, XmlWriter &xml, WriteContext &ctx) {
    if (ctx.omits(Feature470Id::SHARED_PART)) {
        write(static_cast<const Part *>(item), xml, ctx);
        return;
    }

    xml.start_element(item, {{"id", item->id().to_uint64()}});

    write_item_eid(item, xml);

    xml.tag(property_name(Pid::SHARED_PART_ENABLED), item->get_property(Pid::SHARED_PART_ENABLED).to_bool());
    const Fraction end_tick = item->score()->end_tick();
    for (const auto &[tick, state] : item->authored_states()) {
        if (tick >= end_tick) break;
        xml.start_element("StaveSharingState", {{"tick", tick.to_string()}});
        if (state.is_reset) xml.tag("isReset", true);
        for (const auto &[origin, shared] : state.user_track_map) {
            xml.tag("trackMap", {{"origin", origin}, {"shared", shared}});
        }
        xml.end_element();
    }

    write_properties(item, xml, ctx);

    xml.end_element();
}

void TWrite::write_properties(const Part *item, XmlWriter &xml, WriteContext &ctx) {
    auto should_write_staff = [&ctx](const Staff *staff) {
        if (!ctx.should_write_range()) {
            return true;
        }

        const WriteRange &range = ctx.range().value();
        const staff_idx_t idx = staff->idx();

        return idx >= range.start_staff_idx && idx < range.end_staff_idx;
    };

    for (const Staff *staff : item->staves()) {
        if (should_write_staff(staff)) {
            write(staff, xml, ctx);
        }
    }

    if (bool show = item->get_property(Pid::VISIBLE).to_bool(); !show) {
        xml.tag("show", show);
    }

    if (item->soloist()) {
        xml.tag("soloist", item->soloist());
    }

    if (item->hide_when_empty() != AutoOnOff::AUTO) {
        xml.tag("hideWhenEmpty", TConv::to_xml(item->hide_when_empty()));
    }

    if (item->hide_staves_when_individually_empty()) {
        xml.tag("hideStavesWhenIndividuallyEmpty", item->hide_staves_when_individually_empty());
    }

    if (item->prefer_sharp_flat() != PreferSharpFlat::AUTO) {
        switch (item->prefer_sharp_flat()) {
            case PreferSharpFlat::AUTO: break;
            case PreferSharpFlat::FLATS: xml.tag("preferSharpFlat", "flats"); break;
            case PreferSharpFlat::SHARPS: xml.tag("preferSharpFlat", "sharps"); break;
            case PreferSharpFlat::NONE: xml.tag("preferSharpFlat", "none"); break;
            default: break;
        }
    }

    if (ctx.converts(Feature470Id::LEGACY_PART_TRACK_NAME)) {
        xml.tag("trackName", item->part_name());
    }

    write(item->instrument(), xml, ctx, item, item);
}

void TWrite::write(const PartialTie *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::TIE_PLACEMENT);
    write_property(item, xml, Pid::PARTIAL_SPANNER_DIRECTION);
    write_properties(static_cast<const SlurTie *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const PartialLyricsLine *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    for (Pid pid : loia::Array{Pid::VERSE, Pid::CENTER_BETWEEN_STAVES}) {
        if (ctx.converts(Feature470Id::LEGACY_NEUTRAL_PARTIAL_LYRICS) && pid == Pid::CENTER_BETWEEN_STAVES &&
            (item->center_between_staves() != AutoOnOff::ON || item->score()->nstaves() < 2)) {
            continue;
        }
        if (item->property_flags(pid) == PropertyFlags::NOSTYLE) {
            write_property(item, xml, pid);
        }
    }
    xml.tag("isEndMelisma", item->is_end_melisma());
    write_properties(static_cast<const SLine *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Pedal *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const PickScrape *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const PlayCountText *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::PLAY_COUNT_TEXT_SETTING);
    write_property(item, xml, Pid::PLAY_COUNT_TEXT);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const PlayTechAnnotation *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::PLAY_TECH_TYPE);
    write_property(item, xml, Pid::PLAY);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Rasgueado *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const RehearsalMark *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Rest *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->is_gap()) {
        return;
    }
    write_chord_rest_beam(item, xml, ctx);
    xml.start_element(item);
    write_styled_properties(item, xml);
    write_property(item, xml, Pid::ALIGN_WITH_OTHER_RESTS);
    write_properties(to_chord_rest(item), xml, ctx);
    write_items(item->el(), xml, ctx);
    const auto &dot_carriers = item->authored_overrides.carriers();
    for (const auto &carrier : dot_carriers) {
        if (carrier.child.role == AuthoredChildRole::DOT) write_authored_child(item, carrier.child, "NoteDot", xml, ctx);
    }

    if (ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        write_470_chordrest_connectors(item, xml, ctx);
    }

    xml.end_element();
}

void TWrite::write(const Segment *item, XmlWriter &xml, WriteContext &ctx) {
    if (!ctx.written_segments.insert(item).second) {
        return;
    }
    if (item->extra_leading_space().is_zero()) {
        return;
    }
    xml.start_element(item);
    xml.tag("leadingSpace", item->extra_leading_space().val());
    xml.end_element();
}

void TWrite::write(const Slur *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::PARTIAL_SPANNER_DIRECTION);

    write_properties(static_cast<const SlurTie *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const SlurTie *item, XmlWriter &xml, WriteContext &ctx) {
    write_properties(static_cast<const Spanner *>(item), xml, ctx);
    write_authored_segments(item, true, xml, ctx);
    write_property(item, xml, Pid::SLUR_DIRECTION);
    write_property(item, xml, Pid::SLUR_STYLE_TYPE);
    if (!ctx.converts(Feature470Id::LEGACY_NEUTRAL_MASK_OMIT) ||
        !is_neutral_mask_470(item->mask_slur_tie(), item->is_slur(), item->score()->style())) {
        write_property(item, xml, Pid::MASK_SLURTIE);
    }
}

void TWrite::write(const Spacer *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", int(item->spacer_type()));
    write_item_properties(item, xml, ctx);
    xml.tag("space", item->gap().val());
    xml.end_element();
}

void TWrite::write(const Staff *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_item_eid(item, xml);
    write_item_link(item, xml, ctx);

    // for copy/paste we need to know the actual transposition
    if (ctx.clipboardmode()) {
        Interval v = item->part()->instrument()->transpose(); // TODO: tick?
        if (v.diatonic) {
            xml.tag("transposeDiatonic", v.diatonic);
        }
        if (v.chromatic) {
            xml.tag("transposeChromatic", v.chromatic);
        }
    }

    write(item->staff_type(Fraction(0, 1)), xml, ctx);
    ClefTypeList ct = item->default_clef_type();
    if (ct.concert_clef == ct.transposing_clef) {
        if (ct.concert_clef != ClefType::G) {
            xml.tag("defaultClef", TConv::to_xml(ct.concert_clef));
        }
    } else {
        xml.tag("defaultConcertClef", TConv::to_xml(ct.concert_clef));
        xml.tag("defaultTransposingClef", TConv::to_xml(ct.transposing_clef));
    }

    if (item->hide_when_empty() != AutoOnOff::AUTO) {
        xml.tag("hideWhenEmpty", TConv::to_xml(item->hide_when_empty()));
    }
    if (item->cutaway()) {
        xml.tag("cutaway", item->cutaway());
    }
    if (item->show_if_entire_system_empty()) {
        xml.tag("showIfSystemEmpty", item->show_if_entire_system_empty());
    }
    if (item->hide_system_bar_line()) {
        xml.tag("hideSystemBarLine", item->hide_system_bar_line());
    }
    if (item->merge_matching_rests() != AutoOnOff::AUTO) {
        xml.tag("mergeMatchingRests", TConv::to_xml(item->merge_matching_rests()));
    }
    if (!item->visible()) {
        xml.tag("isStaffVisible", item->visible());
    }

    for (const BracketItem *i : item->score()->brackets(item->idx())) {
        write(i, xml, ctx);
    }

    write_property(item, xml, Pid::STAFF_BARLINE_SPAN);
    write_property(item, xml, Pid::STAFF_BARLINE_SPAN_FROM);
    write_property(item, xml, Pid::STAFF_BARLINE_SPAN_TO);
    write_property(item, xml, Pid::STAFF_USERDIST);
    write_property(item, xml, Pid::PLAYBACK_VOICE1);
    write_property(item, xml, Pid::PLAYBACK_VOICE2);
    write_property(item, xml, Pid::PLAYBACK_VOICE3);
    write_property(item, xml, Pid::PLAYBACK_VOICE4);
    write_property(item, xml, Pid::SHOW_MEASURE_NUMBERS);

    xml.end_element();
}

void TWrite::write(const BracketItem *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->bracket_type() == BracketType::NO_BRACKET) {
        return;
    }

    if (ctx.converts(Feature470Id::LEGACY_BRACKET_ATTRIBUTES)) {
        if (item->bracket_type() == BracketType::GROUP && ctx.omits(Feature470Id::GROUP_BRACKET)) {
            return;
        }
        int type = -1;
        switch (item->bracket_type()) {
            case BracketType::NORMAL: type = 0; break;
            case BracketType::BRACE: type = 1; break;
            case BracketType::SQUARE: type = 2; break;
            case BracketType::LINE: type = 3; break;
            default: return;
        }
        XmlWriter::Attributes attrs({
            {"type", type},
            {"span", static_cast<int>(item->bracket_span())},
            {"col", static_cast<int>(item->column())},
            {"visible", item->visible() ? 1 : 0},
        });
        if (const auto *sp = score_plan_470(item->score(), ctx)) {
            if (const auto it = sp->bracket_colors.find(item); it != sp->bracket_colors.end()) {
                attrs.push_back({"color", loia::String(it->second.view())});
            }
        }
        xml.tag("bracket", attrs);
        return;
    }

    xml.start_element(item);

    write_item_eid(item, xml);
    write_property(item, xml, Pid::COLOR);
    xml.tag("type", TConv::to_xml(item->bracket_type()));
    write_property(item, xml, Pid::BRACKET_SPAN, /*force*/ true);
    write_property(item, xml, Pid::BRACKET_COLUMN, /*force*/ true);
    write_property(item, xml, Pid::VISIBLE);

    if (item->bracket_type() == BracketType::GROUP) {
        write_property(item, xml, Pid::GROUP_BRACKET_SHOW_TEXT);
        write_property(item, xml, Pid::GROUP_BRACKET_SHOW_BRACKET);
        write(item->label(), xml);
    }

    xml.end_element();
}

void TWrite::write(const StaffState *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", int(item->staff_state_type()));
    if (item->staff_state_type() == StaffStateType::INSTRUMENT) {
        write(item->instrument(), xml, ctx, nullptr, item);
    }
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const StaffText *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_properties(static_cast<const StaffTextBase *>(item), xml, ctx);

    if (const SoundFlag *flag = item->sound_flag()) {
        write_item(flag, xml, ctx);
    }

    xml.end_element();
}

void TWrite::write(const StaveSharingLabel *item, XmlWriter &xml, WriteContext &ctx) {
    if (ctx.omits(Feature470Id::STAVE_SHARING_LABEL)) {
        return;
    }
    xml.start_element(item);

    write_properties(static_cast<const StaffTextBase *>(item), xml, ctx);

    xml.end_element();
}

void TWrite::write(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write_properties(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx) {
    for (const ChannelActions &s : item->channel_actions()) {
        int channel = s.channel;
        for (const loia::String &name : s.midi_action_names) {
            xml.tag("MidiAction", {{"channel", channel}, {"name", name}});
        }
    }
    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
        if (!item->channel_name(voice).empty()) {
            xml.tag("channelSwitch", {{"voice", voice}, {"name", item->channel_name(voice)}});
        }
    }
    if (item->set_aeolus_stops()) {
        for (int i = 0; i < 4; ++i) {
            xml.tag("aeolus", {{"group", i}}, item->aeolus_stop(i));
        }
    }
    if (item->swing()) {
        DurationType swing_unit;
        if (item->swing_parameters().swing_unit == Constants::division / 2) {
            swing_unit = DurationType::V_EIGHTH;
        } else if (item->swing_parameters().swing_unit == Constants::division / 4) {
            swing_unit = DurationType::V_16TH;
        } else {
            swing_unit = DurationType::V_ZERO;
        }
        int swing_ratio = item->swing_parameters().swing_ratio;
        xml.tag("swing", {{"unit", TConv::to_xml(swing_unit)}, {"ratio", swing_ratio}});
    }

    write_properties(to_text_base(item), xml, ctx, true);
}

void TWrite::write(const StaffType *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element("StaffType", {{"group", TConv::to_xml(item->group())}});
    if (!item->xml_name().empty()) {
        xml.tag("name", item->xml_name());
    }
    if (!ctx.converts(Feature470Id::LEGACY_STAFF_LABEL_OMIT) && !item->staff_label().empty()) {
        write(item->staff_label(), xml);
    }
    if (item->lines() != 5) {
        xml.tag("lines", item->lines());
    }
    if (!real_is_equal(item->line_distance().val(), 1.0)) {
        xml.tag("lineDistance", item->line_distance().val());
    }
    if (!real_is_null(item->yoffset().val())) {
        xml.tag("yoffset", item->yoffset().val());
    }
    if (!real_is_equal(item->user_mag(), 1.0)) {
        xml.tag("mag", item->user_mag());
    }
    if (item->is_small()) {
        xml.tag("small", item->is_small());
    }
    if (item->step_offset()) {
        xml.tag("stepOffset", item->step_offset());
    }
    if (!item->gen_clef()) {
        xml.tag("clef", item->gen_clef());
    }
    if (item->stemless()) {
        xml.tag("stemless", item->stemless());
    }
    if (!item->show_barlines()) {
        xml.tag("barlines", item->show_barlines());
    }
    if (!item->gen_timesig()) {
        xml.tag("timesig", item->gen_timesig());
    }
    if (item->invisible()) {
        xml.tag("invisible", item->invisible());
    }
    if (item->color() != ctx.configuration()->default_color()) {
        xml.tag_property(Pid::COLOR, item->color());
    }
    if (item->group() == StaffGroup::STANDARD || item->group() == StaffGroup::JIANPU) {
        xml.tag("noteheadScheme", TConv::to_xml(item->note_head_scheme()), TConv::to_xml(NoteHeadScheme::HEAD_NORMAL));
        if (item->group() == StaffGroup::JIANPU) {
            xml.tag("jianpuTextStyle", TConv::to_xml(item->jianpu_text_style()));
        }
    }
    if (!ctx.converts(Feature470Id::LEGACY_STAFF_LABEL_OMIT)) {
        xml.tag("instrumentLabelVisibility", TConv::to_xml(item->instrument_label_visibility()),
                TConv::to_xml(InstrumentLabelVisibility::AUTO));
    }
    if (item->group() == StaffGroup::STANDARD || item->group() == StaffGroup::JIANPU || item->group() == StaffGroup::PERCUSSION) {
        if (!item->gen_keysig()) {
            xml.tag("keysig", item->gen_keysig());
        }
        if (!item->show_ledger_lines()) {
            xml.tag("ledgerlines", item->show_ledger_lines());
        }
    } else {
        xml.tag("durations", item->gen_durations());
        xml.tag("durationFontName", item->duration_font_name()); // write font names anyway for backward compatibility
        xml.tag("durationFontSize", item->duration_font_size());
        xml.tag("durationFontY", item->duration_font_user_y());
        if (item->sym_repeat() != TablatureSymbolRepeat::NEVER) {
            xml.tag("symbolRepeat", int(item->sym_repeat()));
        }
        xml.tag("fretUseTextStyle", item->fret_use_text_style());
        if (item->fret_use_text_style()) {
            xml.tag("fretTextStyle", TConv::to_xml(item->fret_text_style()));
        } else {
            xml.tag("fretPresetIdx", item->fret_preset_idx());
            xml.tag("fretFontSize", item->fret_font_size());
            xml.tag("fretFontY", item->fret_font_user_y());
        }
        xml.tag("linesThrough", item->lines_through());
        xml.tag("minimStyle", int(item->minim_style()));
        xml.tag("onLines", item->on_lines());
        xml.tag("showRests", item->show_rests());
        xml.tag("stemsDown", item->stems_down());
        xml.tag("stemsThrough", item->stem_through());
        xml.tag("upsideDown", item->upside_down());
        xml.tag("showTabFingering", item->show_tab_fingering(), false);
        xml.tag("useNumbers", item->use_numbers());
        // only output "showBackTied" if different from !"stemless"
        // to match the behaviour in 2.0.2 scores (or older)
        if (item->show_back_tied() != !item->stemless()) {
            xml.tag("showBackTied", item->show_back_tied());
        }
    }
    xml.end_element();
}

void TWrite::write(const StaffTypeChange *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    if (item->staff_type()) {
        write(item->staff_type(), xml, ctx);
    }
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Sticking *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const StringData *item, XmlWriter &xml) {
    xml.start_element("StringData");
    xml.tag("frets", item->frets());
    for (const InstrString &strg : item->string_list()) {
        XmlWriter::Attributes attrs;

        if (strg.open) {
            attrs.push_back({"open", "1"});
        }

        if (strg.use_flat) {
            attrs.push_back({"useFlat", "1"});
        }

        xml.tag("string", attrs, strg.pitch);
    }
    xml.end_element();
}

void TWrite::write(const StringTunings *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::STRINGTUNINGS_PRESET);

    xml.tag("visibleStrings", TConv::to_xml(item->visible_strings()));

    if (!item->string_data()->is_null()) {
        write(item->string_data(), xml);
    }

    write_properties(static_cast<const StaffTextBase *>(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Symbol *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("name", SymNames::name_for_sym_id(item->sym()));
    if (item->score_font()) {
        xml.tag("font", item->score_font()->name());
        write_property(item, xml, Pid::SYMBOLS_SIZE);
        write_property(item, xml, Pid::SYMBOL_ANGLE);
    }
    write_properties(static_cast<const BSymbol *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const FSymbol *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("font", item->font().family().id());
    xml.tag("fontsize", item->font().point_size_f());
    xml.tag("code", item->code());
    write_properties(static_cast<const BSymbol *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const System *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    const auto *score = item->score();
    const auto index = engrave::base::index_of(score->systems(), item);
    for (auto side : loia::Array{SystemDividerType::LEFT, SystemDividerType::RIGHT}) {
        if (const auto *authored = score->system_divider(index, side)) write(authored, xml, ctx);
    }
    xml.end_element();
}

void TWrite::write(const SystemDivider *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item, {{"type", (item->divider_type() == SystemDividerType::LEFT ? "left" : "right")}});
    if (item->authored_sym()) xml.tag("name", item->sym_name());

    write_property(item, xml, Pid::SCORE_FONT);
    write_property(item, xml, Pid::SYMBOLS_SIZE);
    write_property(item, xml, Pid::SYMBOL_ANGLE);

    write_properties(static_cast<const BSymbol *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const SystemText *item, XmlWriter &xml, WriteContext &ctx) { write(static_cast<const StaffTextBase *>(item), xml, ctx); }

void TWrite::write(const SoundFlag *item, XmlWriter &xml, WriteContext &) {
    if (item->sound_presets().empty() && item->playing_technique().empty()) {
        return;
    }

    xml.start_element(item);

    write_property(item, xml, Pid::PLAY);

    if (!item->sound_presets().empty()) {
        xml.tag("presets", engrave::base::text_ops::join(item->sound_presets(), ","));
    }

    if (!item->playing_technique().empty()) {
        xml.tag("playingTechnique", item->playing_technique());
    }

    write_property(item, xml, Pid::APPLY_TO_ALL_STAVES);

    xml.end_element();
}

void TWrite::write(const Tapping *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    xml.tag("hand", TConv::to_xml(item->hand()));

    write_authored_spanner(item, AuthoredChildRole::TAPPING_SLUR_ABOVE, "TappingHalfSlur", true, xml, ctx);
    write_authored_spanner(item, AuthoredChildRole::TAPPING_SLUR_BELOW, "TappingHalfSlur", true, xml, ctx);

    write_properties(to_articulation(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const TempoText *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::PLAY);
    xml.tag("tempo", TConv::to_xml(item->tempo(), Constants::tempo_precision));
    if (const auto &beat = item->authored_beat(); beat && !ctx.omits(Feature470Id::TEMPO_BEAT_UNIT))
        xml.tag("beatUnit", {{"dots", beat->dots()}}, TConv::to_xml(beat->type()));
    if (item->follow_text()) {
        xml.tag("followText", item->follow_text());
    }
    switch (item->tempo_text_type()) {
        case TempoTextType::NORMAL: break;
        case TempoTextType::A_TEMPO: xml.tag("type", "aTempo"); break;
        case TempoTextType::TEMPO_PRIMO: xml.tag("type", "tempoPrimo"); break;
    }
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const Text *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(to_text_base(item), xml, ctx, true);
    xml.end_element();
}

void TWrite::write(const TextLine *item, XmlWriter &xml, WriteContext &ctx) {
    if (item->system_flag()) {
        xml.start_element(item, {{"system", "1"}});
    } else {
        xml.start_element(item);
    }
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Tie *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::TIE_PLACEMENT);
    write_properties(static_cast<const SlurTie *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const TimeSig *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::TIMESIG_TYPE);
    write_item_properties(item, xml, ctx);

    xml.tag("sigN", item->numerator());
    xml.tag("sigD", item->denominator());
    if (item->stretch() != Fraction(1, 1)) {
        xml.tag("stretchN", item->stretch().numerator());
        xml.tag("stretchD", item->stretch().denominator());
    }
    write_property(item, xml, Pid::NUMERATOR_STRING);
    write_property(item, xml, Pid::DENOMINATOR_STRING);
    if (!item->groups().empty()) {
        write(&item->groups(), xml, ctx);
    }
    write_property(item, xml, Pid::SHOW_COURTESY);
    write_property(item, xml, Pid::IS_COURTESY);
    write_property(item, xml, Pid::SCALE);

    xml.end_element();
}

void TWrite::write(const TremoloSingleChord *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::TREMOLO_TYPE);
    write_property(item, xml, Pid::PLAY);
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const TremoloTwoChord *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);

    write_property(item, xml, Pid::TREMOLO_TYPE);
    write_property(item, xml, Pid::TREMOLO_STYLE);
    write_property(item, xml, Pid::PLAY);
    write_property(item, xml, Pid::STEM_DIRECTION);
    write_item_properties(item, xml, ctx);

    const int idx = item->direction_idx();
    for (int direction : loia::Array{idx, 1 - idx}) {
        const auto *entry =
            item->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 0, static_cast<loia::u8>(direction)}, Pid::BEAM_POS);
        if (!entry) continue;
        if (direction != idx)
            xml.start_element("Fragment", {{"direction", direction}});
        else
            xml.start_element("Fragment");
        const auto endpoints = entry->value.value<PairF>();
        xml.tag("y1", endpoints.first);
        xml.tag("y2", endpoints.second);
        xml.end_element();
    }

    xml.end_element();
}

void TWrite::write(const TremoloBar *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_property(item, xml, Pid::MAG);
    write_property(item, xml, Pid::LINE_WIDTH);
    write_property(item, xml, Pid::PLAY);
    for (const PitchValue &v : item->points()) {
        xml.tag("point", {{"time", v.time}, {"pitch", v.pitch}, {"vibrato", v.vibrato}});
    }
    write_item_properties(item, xml, ctx);
    xml.end_element();
}

void TWrite::write(const Trill *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", TConv::to_xml(item->trill_type()));

    if (item->property_flags(Pid::ORNAMENT_STYLE) == PropertyFlags::NOSTYLE) {
        write_property(item, xml, Pid::ORNAMENT_STYLE);
    }
    write_properties(static_cast<const SLine *>(item), xml, ctx);

    if (item->ornament()) {
        write(item->ornament(), xml, ctx);
    }
    xml.end_element();
}

void TWrite::write(const Tuplet *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_item_properties(item, xml, ctx);

    write_property(item, xml, Pid::NORMAL_NOTES);
    write_property(item, xml, Pid::ACTUAL_NOTES);
    write_property(item, xml, Pid::P1);
    write_property(item, xml, Pid::P2);

    xml.tag("baseNote", TConv::to_xml(item->base_len().type()));
    if (int dots = item->base_len().dots()) {
        xml.tag("baseDots", dots);
    }

    const AuthoredChildKey number_key{AuthoredChildRole::TUPLET_NUMBER};
    const auto &overrides = item->authored_overrides;
    if (overrides.carrier(number_key) || item->number_type() != TupletNumberType::NO_TEXT) {
        xml.start_element("Number");
        if (const auto *style = overrides.find(number_key, Pid::TEXT_STYLE)) {
            xml.tag_property(Pid::TEXT_STYLE, style->value, PropertyValue());
        } else {
            xml.tag_property(Pid::TEXT_STYLE, PropertyValue::from_value(TextStyleType::TUPLET), PropertyValue());
        }
        write_authored_common(item, number_key, xml, ctx);
        if (overrides.find(number_key, Pid::TEXT)) {
            write_authored_property(item, number_key, xml, ctx, Pid::TEXT);
        } else {
            loia::String text = item->number_type() == TupletNumberType::SHOW_NUMBER ?
                                    engrave::base::text_ops::arg("%1", item->ratio().numerator()) :
                                    engrave::base::text_ops::arg("%1:%2", item->ratio().numerator(), item->ratio().denominator());
            if (item->style().style_b(Sid::TUPLET_USE_SYMBOLS)) {
                loia::String symbols;
                for (const auto step : loia::utf8::codepoints(text.view())) {
                    symbols.append("<sym>tuplet");
                    engrave::base::text_ops::append_char(symbols, step.cp);
                    symbols.append("</sym>");
                }
                text = engrave::base::text_ops::replace_all(symbols, ":", "Colon");
            }
            xml.tag_property(Pid::TEXT, text, PropertyValue());
        }
        for (const auto &entry : overrides.entries()) {
            if (entry.child == number_key && entry.pid != Pid::TEXT && entry.pid != Pid::TEXT_STYLE && !common_authored_property(entry.pid))
                write_authored_property(item, number_key, xml, ctx, entry.pid);
        }
        xml.end_element();
    }

    write_styled_properties(item, xml);

    xml.end_element();
}

void TWrite::write(const Vibrato *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    xml.tag("subtype", TConv::to_xml(item->vibrato_type()));
    write_properties(static_cast<const SLine *>(item), xml, ctx);
    xml.end_element();
}

void TWrite::write(const Volta *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.tag("endings", TConv::to_xml(item->endings()));
    xml.end_element();
}

void TWrite::write(const WhammyBar *item, XmlWriter &xml, WriteContext &ctx) {
    xml.start_element(item);
    write_properties(static_cast<const TextLineBase *>(item), xml, ctx);
    xml.end_element();
}

//---------------------------------------------------------
//   writeVoiceMove
//    write <move> and starting <voice> tags to denote
//    change in position.
//    Returns true if <voice> tag was written.
//---------------------------------------------------------

static bool ensure_voice_open(XmlWriter &xml, WriteContext &ctx, const Fraction &start_tick, track_idx_t track,
                              int *last_track_written_ptr) {
    int &last_track_written = *last_track_written_ptr;
    if ((last_track_written < static_cast<int>(track)) && !ctx.clipboardmode()) {
        while (last_track_written < (static_cast<int>(track) - 1)) {
            xml.tag("voice");
            ++last_track_written;
        }
        xml.start_element("voice");
        ctx.set_cur_tick(start_tick);
        ctx.set_cur_track(track);
        ++last_track_written;
        return true;
    }
    return false;
}

static bool write_voice_move(XmlWriter &xml, WriteContext &ctx, Segment *seg, const Fraction &start_tick, track_idx_t track,
                             int *last_track_written_ptr) {
    const bool voice_tag_written = ensure_voice_open(xml, ctx, start_tick, track, last_track_written_ptr);

    if ((ctx.cur_tick() != seg->tick()) || (track != ctx.cur_track())) {
        Location curr = Location::absolute();
        Location dest = Location::absolute();
        curr.set_frac(ctx.cur_tick());
        dest.set_frac(seg->tick());
        curr.set_track(static_cast<int>(ctx.cur_track()));
        dest.set_track(static_cast<int>(track));

        dest.to_relative(curr);
        dest.set_is_time_tick(seg->is_time_tick_type());
        TWrite::write(&dest, xml, ctx);

        ctx.set_cur_tick(seg->tick());
        ctx.set_cur_track(track);
    }

    return voice_tag_written;
}

static void write_470_voice_location(XmlWriter &xml, WriteContext &ctx, const Fraction &target_tick, track_idx_t target_track,
                                     bool time_tick) {
    if (ctx.cur_tick() == target_tick && ctx.cur_track() == target_track && !time_tick) {
        return;
    }
    Location curr = Location::absolute();
    Location dest = Location::absolute();
    curr.set_frac(ctx.cur_tick());
    dest.set_frac(target_tick);
    curr.set_track(static_cast<int>(ctx.cur_track()));
    dest.set_track(static_cast<int>(target_track));

    dest.to_relative(curr);
    dest.set_is_time_tick(time_tick);
    TWrite::write(&dest, xml, ctx);

    ctx.set_cur_tick(target_tick);
    ctx.set_cur_track(target_track);
}

static bool is_emitted_duration_item(const EngravingItem *e) {
    if (!e || e->generated() || !e->is_chord_rest()) return false;
    if (e->is_rest() && to_rest(e)->is_gap()) return false;
    if (e->is_chord() && to_chord(e)->notes().empty() && !to_chord(e)->tuplet()) return false;
    return true;
}

static void write_time_sig(Score *score, const Fraction &tick, XmlWriter &xml, WriteContext &ctx) {
    Fraction tsf = score->sigmap()->timesig(tick).nominal();
    OwnedPtr<TimeSig> ts(Factory::create_time_sig(score->dummy()));
    ts->set_sig(tsf);
    TWrite::write(ts.get(), xml, ctx);
    ts->master_score()->eid_register()->remove_item(ts.get());
}

//---------------------------------------------------------
//   writeSegments
//    ls  - write upto this segment (excluding)
//          can be zero
//---------------------------------------------------------
void TWrite::write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t strack, track_idx_t etrack, Segment *sseg, Segment *eseg,
                            bool write_system_elements, bool force_time_sig) {
    bool clip = ctx.clipboardmode();

    // in clipboard mode, ls might be in an mmrest
    // since we are traversing regular measures,
    // force them out of mmRest
    if (clip) {
        Measure *lm = eseg ? eseg->measure() : 0;
        Measure *fm = sseg ? sseg->measure() : 0;
        if (lm && lm->is_mm_rest()) {
            lm = lm->mm_rest_last();
            if (lm) {
                eseg = lm->next_measure() ? lm->next_measure()->first() : nullptr;
            } else {
                LOGD("writeSegments: no measure for end segment in mmrest");
            }
        }
        if (fm && fm->is_mm_rest()) {
            fm = fm->mm_rest_first();
            if (fm) {
                sseg = fm->first(SegmentType::CHORD_REST);
            }
        }
    }

    loia::Vec<Segment *> segments;
    for (Segment *segment = sseg; segment && segment != eseg; segment = segment->next1()) {
        segments.push_back(segment);
    }

    write_segments(xml, ctx, strack, etrack, segments, write_system_elements, force_time_sig);
}

void TWrite::write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t strack, track_idx_t etrack, const loia::Vec<Segment *> &segments,
                            bool write_system_elements, bool force_time_sig) {
    if (xml.has_error() || segments.empty()) {
        return;
    }

    Segment *sseg = segments.front();
    Score *score = sseg->score();
    Fraction start_tick = ctx.cur_tick();
    const Measure *measure = sseg->measure();
    const Write470ScorePlan *sp = (!ctx.clipboardmode() && measure) ? score_plan_470(score, ctx) : nullptr;

    int last_track_written = static_cast<int>(strack - 1); // for counting necessary <voice> tags
    for (track_idx_t track = strack; track < etrack; ++track) {
        if (xml.has_error()) return;
        bool voice_tag_written = false;
        bool time_sig_written = false; // for forceTimeSig
        bool cr_written = false;       // for forceTimeSig
        bool key_sig_written = false;  // for forceTimeSig

        const loia::Vec<Write470SpannerPlacement> *voice_events = nullptr;
        if (sp) {
            if (const auto it = sp->voice_events.find({measure, track}); it != sp->voice_events.end()) {
                voice_events = &it->second;
            }
        }
        loia::usize event_idx = 0;

        auto flush_unanchored_events = [&](const Fraction &before_tick, bool flush_all) -> bool {
            if (!voice_events) return false;
            bool emitted = false;
            while (event_idx < voice_events->size()) {
                const Fraction target_tick = measure->tick() + (*voice_events)[event_idx].location.frac();
                if (!flush_all && !(target_tick < before_tick)) break;
                voice_tag_written |= ensure_voice_open(xml, ctx, start_tick, track, &last_track_written);
                write_470_voice_location(xml, ctx, target_tick, track, /*time_tick=*/true);
                while (event_idx < voice_events->size() && measure->tick() + (*voice_events)[event_idx].location.frac() == target_tick) {
                    write_spanner_connector((*voice_events)[event_idx], xml, ctx);
                    ++event_idx;
                }
                emitted = true;
            }
            return emitted;
        };

        for (Segment *segment : segments) {
            if (xml.has_error()) return;
            if (track == 0) {
                ctx.written_segments.erase(segment);
            }
            EngravingItem *e = segment->element(track);

            //
            // special case: - barline span > 1
            //               - part (excerpt) staff starts after
            //                 barline element
            bool need_move = (segment->tick() != ctx.cur_tick() || (static_cast<int>(track) > last_track_written));
            if ((segment->is_end_bar_line_type()) && !e && write_system_elements && ((track % ::engrave::score::voices) == 0)) {
                // search barline:
                for (int idx = static_cast<int>(track - ::engrave::score::voices); idx >= 0;
                     idx -= static_cast<int>(::engrave::score::voices)) {
                    if (segment->element(idx)) {
                        int o_diff = ctx.track_diff();
                        ctx.set_track_diff(idx); // staffIdx should be zero
                        TWrite::write_item(segment->element(idx), xml, ctx);
                        ctx.set_track_diff(o_diff);
                        break;
                    }
                }
            }
            for (EngravingItem *e1 : segment->annotations()) {
                if (e1->generated()) {
                    continue;
                }
                if (ctx.omits(Feature470Id::STAVE_SHARING_LABEL) && e1->is_stave_sharing_label()) {
                    continue;
                }
                bool write_system = write_system_elements;
                if (!write_system) {
                    ElementType et = e1->type();
                    if ((et == ElementType::REHEARSAL_MARK) || (et == ElementType::SYSTEM_TEXT) || (et == ElementType::TRIPLET_FEEL) ||
                        (et == ElementType::PLAYTECH_ANNOTATION) || (et == ElementType::CAPO) || (et == ElementType::STRING_TUNINGS) ||
                        (et == ElementType::JUMP) || (et == ElementType::MARKER) || (et == ElementType::TEMPO_TEXT) ||
                        (et == ElementType::VOLTA) || (et == ElementType::GRADUAL_TEMPO_CHANGE) || (et == ElementType::PLAY_COUNT_TEXT)) {
                        write_system = (e1->track() == track); // always show these on appropriate staves
                    }
                }
                if (e1->track() != track || (e1->system_flag() && !write_system)) {
                    continue;
                }
                if (flush_unanchored_events(segment->tick(), /*flush_all=*/false)) {
                    need_move = true;
                }
                if (need_move) {
                    voice_tag_written |= write_voice_move(xml, ctx, segment, start_tick, track, &last_track_written);
                    need_move = false;
                }
                TWrite::write_item(e1, xml, ctx);
            }

            if (!e) {
                continue;
            }
            if (e->generated()) {
                continue;
            }
            if (ctx.omits(Feature470Id::STAVE_SHARING_LABEL) && e->is_stave_sharing_label()) {
                continue;
            }
            if (force_time_sig && track2voice(track) == 0 && segment->segment_type() == SegmentType::CHORD_REST && !time_sig_written &&
                !cr_written) {
                // Ensure that <voice> tag is open
                voice_tag_written |= write_voice_move(xml, ctx, segment, start_tick, track, &last_track_written);
                // we will miss a key sig!
                if (!key_sig_written) {
                    Key ck = score->staff(track2staff(track))->concert_key(segment->tick());
                    Key tk = score->staff(track2staff(track))->key(segment->tick());
                    OwnedPtr<KeySig> ks(Factory::create_key_sig(score->dummy()));
                    ks->set_key(ck, tk);
                    TWrite::write(ks.get(), xml, ctx);
                    ks->master_score()->eid_register()->remove_item(ks.get());
                    key_sig_written = true;
                }
                // we will miss a time sig!
                write_time_sig(score, segment->tick(), xml, ctx);
                time_sig_written = true;
            }
            if (flush_unanchored_events(segment->tick(), /*flush_all=*/false)) {
                need_move = true;
            }
            if (need_move) {
                voice_tag_written |= write_voice_move(xml, ctx, segment, start_tick, track, &last_track_written);
                need_move = false;
            }
            if (voice_events && is_emitted_duration_item(e)) {
                while (event_idx < voice_events->size() &&
                       measure->tick() + (*voice_events)[event_idx].location.frac() == segment->tick()) {
                    write_spanner_connector((*voice_events)[event_idx], xml, ctx);
                    ++event_idx;
                }
            }
            if (e->is_chord_rest()) {
                ChordRest *cr = to_chord_rest(e);
                write_tuplet_start(cr, xml, ctx);
            }
            TWrite::write_item(e, xml, ctx);

            if (e->is_chord_rest()) {
                ChordRest *cr = to_chord_rest(e);
                write_tuplet_end(cr, xml, ctx);
            }

            if (!(e->is_rest() && to_rest(e)->is_gap())) {
                TWrite::write(segment, xml, ctx); // write only once
            }
            if (force_time_sig) {
                if (segment->segment_type() == SegmentType::KEY_SIG) {
                    key_sig_written = true;
                }
                if (segment->segment_type() == SegmentType::TIME_SIG) {
                    time_sig_written = true;
                }
                if (segment->segment_type() == SegmentType::CHORD_REST) {
                    cr_written = true;
                }
            }
        }

        flush_unanchored_events(Fraction{}, /*flush_all=*/true);

        if (!voice_tag_written && sp && sp->empty_voice_tracks.contains({measure, track})) {
            while (last_track_written < static_cast<int>(track)) {
                xml.tag("voice");
                ++last_track_written;
            }
        }

        if (voice_tag_written) {
            xml.end_element(); // </voice>
        }
    }
}
