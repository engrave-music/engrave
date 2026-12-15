module;
#include "engrave/base/macros/global.h"

module engrave.engraving.dom;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.rw;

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

using namespace engrave::base::io;
using namespace engrave::score;

const PropertyValue &MStyle::value(Sid idx) const {
    if (idx == Sid::NOSTYLE) {
        static PropertyValue dummy;
        return dummy;
    }

    const PropertyValue &val = values_[loia::usize(idx)];
    if (val.is_valid()) {
        return val;
    }

    return StyleDef::style_values[loia::usize(idx)].default_value;
}

double MStyle::value_absolute(Sid idx) const {
    if (idx == Sid::NOSTYLE) {
        return 0.0;
    }

    return precomputed_values_[loia::usize(idx)];
}

loia::u64 engrave::score::next_content_revision() noexcept {
    static loia::Atomic<loia::u64> next{1};
    return next.fetch_add(1, loia::MemoryOrder::Relaxed);
}

void MStyle::set(const Sid t, const PropertyValue &val) {
    if (t == Sid::NOSTYLE) {
        return;
    }

    revision_ = next_content_revision();
    const loia::usize idx = loia::usize(t);
    values_[idx] = val;
    if (t == Sid::SPATIUM) {
        precompute_values();
    } else {
        if (StyleDef::style_values[idx].value_type() == PType::SPATIUM) {
            double spatium_value = value(Sid::SPATIUM).to_real();
            precomputed_values_[idx] = value(t).value<Spatium>().val() * spatium_value;
        }
    }
}

void MStyle::clear(const Sid idx) { set(idx, PropertyValue{}); }

double MStyle::default_spatium() const { return StyleDef::style_values[static_cast<loia::usize>(Sid::SPATIUM)].default_value.to_double(); }

void MStyle::precompute_values() {
    revision_ = next_content_revision();
    double spatium_value = value(Sid::SPATIUM).to_real();
    for (const StyleDef::StyleValue &t : StyleDef::style_values) {
        if (t.value_type() == PType::SPATIUM) {
            precomputed_values_[t.idx()] = value(t.sid).value<Spatium>().val() * spatium_value;
        }
    }
}

bool MStyle::is_default(Sid idx) const { return value(idx) == DefaultStyle::resolve_style_defaults(default_style_version()).value(idx); }

void MStyle::set_default_style_version(const int defaults_version) { set(Sid::DEFAULTS_VERSION, defaults_version); }

int MStyle::default_style_version() const { return style_i(Sid::DEFAULTS_VERSION); }

bool MStyle::read_properties(XmlReader &e) {
    const loia::StrView tag(e.name());

    for (const StyleDef::StyleValue &t : StyleDef::style_values) {
        Sid idx = t.sid;
        if (t.xml_name == tag) {
            PType type = t.value_type();
            switch (type) {
                case PType::SPATIUM: set(idx, Spatium(e.read_double())); break;
                case PType::REAL: {
                    const double val = e.read_double();
                    if (idx == Sid::SMALL_NOTE_MAG && (!loia::is_finite(val) || val <= 0.0)) {
                        break;
                    }
                    set(idx, val);
                } break;
                case PType::BOOL: set(idx, bool(e.read_int())); break;
                case PType::INT: set(idx, e.read_int()); break;
                case PType::DIRECTION_V: set(idx, DirectionV(e.read_int())); break;
                case PType::STRING: set(idx, e.read_text()); break;
                case PType::ALIGN: {
                    Align align = TConv::from_xml(e.read_text(), Align());
                    set(idx, align);
                } break;
                case PType::ALIGN_H: {
                    AlignH align = TConv::from_xml(e.read_ascii_text(), AlignH::HCENTER);
                    set(idx, align);
                } break;
                case PType::POINT: {
                    double x = e.double_attribute("x", 0.0);
                    double y = e.double_attribute("y", 0.0);
                    set(idx, PointF(x, y));
                    e.read_text();
                } break;
                case PType::SIZE: {
                    double x = e.double_attribute("w", 0.0);
                    double y = e.double_attribute("h", 0.0);
                    set(idx, SizeF(x, y));
                    e.read_text();
                } break;
                case PType::SCALE: {
                    double sx = e.double_attribute("w", 0.0);
                    double sy = e.double_attribute("h", 0.0);
                    set(idx, ScaleF(sx, sy));
                    e.read_text();
                } break;
                case PType::COLOR: {
                    Color c;
                    c.set_red(e.int_attribute("r"));
                    c.set_green(e.int_attribute("g"));
                    c.set_blue(e.int_attribute("b"));
                    c.set_alpha(e.int_attribute("a", 255));
                    set(idx, c);
                    e.read_text();
                } break;
                case PType::PLACEMENT_V: set(idx, PlacementV(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::PLACEMENT_H: set(idx, PlacementH(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::DIRECTION_H: set(idx, DirectionH(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::ORIENTATION: set(idx, TConv::from_xml(e.read_ascii_text(), Orientation::HORIZONTAL)); break;
                case PType::SHARED_LABEL_ORIENTATION:
                    set(idx, TConv::from_xml(e.read_ascii_text(), SharedLabelOrientation::HORIZONTAL));
                    break;
                case PType::HOOK_TYPE: set(idx, HookType(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::LINE_TYPE: set(idx, TConv::from_xml(e.read_ascii_text(), LineType::SOLID)); break;
                case PType::CLEF_TO_BARLINE_POS: set(idx, ClefToBarlinePosition(e.read_int())); break;
                case PType::TIE_PLACEMENT: set(idx, TConv::from_xml(e.read_ascii_text(), TiePlacement::AUTO)); break;
                case PType::TIE_DOTS_PLACEMENT: set(idx, TConv::from_xml(e.read_ascii_text(), TieDotsPlacement::AUTO)); break;
                case PType::GLISS_STYLE: set(idx, GlissandoStyle(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::GLISS_TYPE: set(idx, GlissandoType(engrave::base::text_ops::to_int(e.read_text()))); break;
                case PType::TIMESIG_PLACEMENT: set(idx, TConv::from_xml(e.read_ascii_text(), TimeSigPlacement::NORMAL)); break;
                case PType::TIMESIG_STYLE: set(idx, TConv::from_xml(e.read_ascii_text(), TimeSigStyle::NORMAL)); break;
                case PType::TIMESIG_MARGIN: set(idx, TConv::from_xml(e.read_ascii_text(), TimeSigVSMargin::RIGHT_ALIGN_TO_BARLINE)); break;
                case PType::NOTE_SPELLING_TYPE: set(idx, TConv::from_xml(e.read_ascii_text(), NoteSpellingType::STANDARD)); break;
                case PType::CHORD_PRESET_TYPE: set(idx, TConv::from_xml(e.read_ascii_text(), ChordStylePreset::STANDARD)); break;
                case PType::PARENTHESES_MODE: set(idx, TConv::from_xml(e.read_ascii_text(), ParenthesesMode::NONE)); break;
                case PType::LH_TAPPING_SYMBOL: set(idx, TConv::from_xml(e.read_ascii_text(), LHTappingSymbol::DOT)); break;
                case PType::RH_TAPPING_SYMBOL: set(idx, TConv::from_xml(e.read_ascii_text(), RHTappingSymbol::T)); break;
                case PType::TEXT_STYLE: set(idx, TConv::from_xml(e.read_ascii_text(), TextStyleType::DEFAULT)); break;
                case PType::PLAY_COUNT_PRESET: set(idx, TConv::from_xml(e.read_ascii_text(), RepeatPlayCountPreset::X_N)); break;
                case PType::MEASURE_NUMBER_PLACEMENT:
                    set(idx, TConv::from_xml(e.read_ascii_text(), MeasureNumberPlacement::ABOVE_SYSTEM));
                    break;
                case PType::INSTRUMENT_NAMES_ALIGN:
                    set(idx, TConv::from_xml(e.read_ascii_text(), InstrumentNamesAlign::RIGHT_RIGHT));
                    break;
                case PType::INSTRUMENT_NAMES_FORMAT:
                    set(idx, TConv::from_xml(e.read_ascii_text(), InstrumentNamesFormat::NAME_IN_TRANSP_NUM));
                    break;
                case PType::AUTO_ON_OFF: set(idx, TConv::from_xml(e.read_ascii_text(), AutoOnOff::AUTO)); break;
                default: ASSERT_X("unhandled type " + engrave::base::text_ops::number(int(type)));
            }
            return true;
        }
    }
    return false;
}

void MStyle::apply_compat_style_vals(int msc_version) {
    if (msc_version < 500) {
        set(Sid::WINDS_NAME_BY_GROUP, false);
        set(Sid::VOCALS_NAME_BY_GROUP, false);
        set(Sid::MASK_SLURS, false);
        set(Sid::MASK_TIES, false);
        set(Sid::DASH_BAR_WIDTH, value(Sid::BAR_WIDTH));
        set(Sid::LYRICS_STACKING_ORDER, int(LyricsStackingOrder::LYRICS_AFTER_PEDALS));
    }

    if (msc_version < 470) {
        set(Sid::DIVIDER_LEFT_ALIGN_TO_SYSTEM_BARLINE, false);
        set(Sid::DIVIDER_RIGHT_ALIGN_TO_SYSTEM_BARLINE, false);

        // Musical symbol size
        compat::CompatUtils::set_music_symbol_size470(*this);

        // Make sure new position styles are initially the same as align values
        // Exclude text styles which had align & position separated in 4.6
        compat::CompatUtils::set_position_styles_from_align(this, loia::Vec<Sid>::of(Sid::CHORD_SYMBOL_A_ALIGN, Sid::CHORD_SYMBOL_B_ALIGN,
                                                                                     Sid::ROMAN_NUMERAL_ALIGN, Sid::NASHVILLE_NUMBER_ALIGN,
                                                                                     Sid::REPEAT_LEFT_ALIGN, Sid::REPEAT_RIGHT_ALIGN));

        if (value(Sid::CHORD_STYLE).value<ChordStylePreset>() == ChordStylePreset::JAZZ) {
            set(Sid::HARMONY_PAREN_USE_SMUFL_SYM, true);
        }
    }
}

bool MStyle::read(IODevice *device, [[maybe_unused]] bool ign) {
    XmlReader e(device);
    while (e.read_next_start_element()) {
        if (e.name() == "museScore") {
            loia::String version_tag = e.attribute("version");
            engrave::base::text_ops::remove_first_char(version_tag, U'.');
            const int msc_version = engrave::base::text_ops::to_int(version_tag);
            while (e.read_next_start_element()) {
                if (e.name() == "Style") {
                    read(e, nullptr, msc_version);
                } else {
                    e.unknown();
                }
            }
        }
    }
    return true;
}

bool MStyle::is_valid(IODevice *device) {
    XmlReader e(device);
    while (!e.is_error() && e.read_next_start_element()) {
        if (e.name() == "museScore") {
            while (e.read_next_start_element()) {
                if (e.name() == "Style") {
                    return true;
                }
            }
        }
    }
    return false;
}

void MStyle::read(XmlReader &e, compat::ReadChordListHook *read_chord_list_hook, int msc_version) {
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());

        if (tag == "Spatium" || tag == "spatium") {
            set(Sid::SPATIUM, e.read_double() * ::engrave::score::dpmm);
        } else if (tag == "ChordList") {
            if (read_chord_list_hook) {
                read_chord_list_hook->read(e);
            }
        } else if (msc_version < 470 && tag.contains("FrameRound")) {
            auto i = loia::find_if(StyleDef::style_values.begin(), StyleDef::style_values.end(),
                                   [&](const StyleDef::StyleValue &s) noexcept { return s.xml_name == tag; });
            if (i != StyleDef::style_values.end()) {
                const StyleDef::StyleValue &s = *i;
                set(s.sid, compat::CompatUtils::convert_pre470_frame_radius(e.read_double()));
            }
        } else if (!read_properties(e)) {
            e.unknown();
        }
    }

    apply_compat_style_vals(msc_version);

    if (read_chord_list_hook) {
        read_chord_list_hook->validate();
    }
}

bool MStyle::write(IODevice *device, bool transaction_snapshot) {
    XmlWriter xml(device);
    if (transaction_snapshot) {
        xml.set_indent(false);
        xml.set_round_trip_doubles(true);
    }
    xml.start_document();
    xml.start_element("museScore", {{"version", Constants::msc_version_str}});
    save(xml, false);
    xml.end_element();
    xml.flush();
    return !xml.has_error();
}

void MStyle::save(XmlWriter &xml, bool optimize) {
    if (xml.has_error()) return;
    xml.start_element("Style");

    for (const StyleDef::StyleValue &st : StyleDef::style_values) {
        if (xml.has_error()) return;
        Sid idx = st.sid;
        if (idx == Sid::SPATIUM) { // special handling for spatium
            continue;
        }
        if (optimize && is_default(idx)) {
            continue;
        }
        PType type = st.value_type();
        if (PType::SPATIUM == type) {
            xml.tag(st.xml_name, value(idx).value<Spatium>().val());
        } else if (PType::DIRECTION_V == type) {
            xml.tag(st.xml_name, int(value(idx).value<DirectionV>()));
        } else if (PType::ORIENTATION == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<Orientation>()));
        } else if (PType::SHARED_LABEL_ORIENTATION == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<SharedLabelOrientation>()));
        } else if (PType::ALIGN == type) {
            Align a = value(idx).value<Align>();
            // Don't write if it's the default value
            if (optimize && a == st.default_value.value<Align>()) {
                continue;
            }
            xml.tag(st.xml_name, TConv::to_xml(a));
        } else if (PType::ALIGN_H == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<AlignH>()));
        } else if (PType::LINE_TYPE == type) {
            xml.tag_property(st.xml_name, value(idx));
        } else if (PType::TIE_PLACEMENT == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TiePlacement>()));
        } else if (PType::TIE_DOTS_PLACEMENT == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TieDotsPlacement>()));
        } else if (PType::TIMESIG_PLACEMENT == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TimeSigPlacement>()));
        } else if (PType::TIMESIG_STYLE == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TimeSigStyle>()));
        } else if (PType::TIMESIG_MARGIN == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TimeSigVSMargin>()));
        } else if (PType::CHORD_PRESET_TYPE == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<ChordStylePreset>()));
        } else if (PType::NOTE_SPELLING_TYPE == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<NoteSpellingType>()));
        } else if (PType::LH_TAPPING_SYMBOL == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<LHTappingSymbol>()));
        } else if (PType::RH_TAPPING_SYMBOL == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<RHTappingSymbol>()));
        } else if (PType::TEXT_STYLE == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<TextStyleType>()));
        } else if (PType::PARENTHESES_MODE == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<ParenthesesMode>()));
        } else if (PType::PLAY_COUNT_PRESET == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<RepeatPlayCountPreset>()));
        } else if (PType::MEASURE_NUMBER_PLACEMENT == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<MeasureNumberPlacement>()));
        } else if (PType::INSTRUMENT_NAMES_ALIGN == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<InstrumentNamesAlign>()));
        } else if (PType::INSTRUMENT_NAMES_FORMAT == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<InstrumentNamesFormat>()));
        } else if (PType::AUTO_ON_OFF == type) {
            xml.tag(st.xml_name, TConv::to_xml(value(idx).value<AutoOnOff>()));
        } else {
            PropertyValue val = value(idx);
            //! NOTE for compatibility
            if (val.is_enum()) {
                val = val.enum_int();
            }
            xml.tag_property(st.xml_name, val);
        }
    }

    xml.tag("spatium", value(Sid::SPATIUM).to_real() / ::engrave::score::dpmm);
    xml.end_element();
}

namespace {
static_assert(StyleDef::style_values.size() == style470_dispositions.size());
static_assert(loia::is_constructible_v<write::Write470Validator, decltype(&validate_style_470)>);
static_assert(loia::is_constructible_v<write::Write470Validator, decltype(validate_style_470) &>);
static_assert(loia::is_constructible_v<loia::Optional<write::Write470Validator>, decltype(&validate_style_470)>);
static_assert(loia::is_constructible_v<loia::Optional<write::Write470Validator>, decltype(validate_style_470) &>);

bool poll_write_budget() {
    auto *budget = engrave::base::io::active_write_budget;
    return !budget || budget->poll();
}

bool is_active_five_only(Style470Disposition disposition, const MStyle &style, const write::Write470Features &features) noexcept {
    switch (disposition) {
        case Style470Disposition::LEGACY:
        case Style470Disposition::DROP_ALWAYS: return false;
        case Style470Disposition::CHECK_IF_JIANPU: return features.jianpu;
        case Style470Disposition::CHECK_IF_NAMES: return features.names;
        case Style470Disposition::CHECK_IF_DASHED_BARS: return features.dashed_bars;
        case Style470Disposition::CHECK_IF_LYRICS: return features.lyrics;
        case Style470Disposition::CHECK_IF_LYRICS_AND_GRAND_STAFF: return features.lyrics && features.grand_staff;
        case Style470Disposition::CHECK_IF_LYRICS_AND_VOCAL_STAVES: return features.lyrics && features.vocal_staves;
        case Style470Disposition::CHECK_IF_DYNAMICS_AND_VOCAL_STAVES: return features.dynamics && features.vocal_staves;
        case Style470Disposition::CHECK_IF_SLURS_EXPLICIT: return features.slurs && style.has_explicit_value(Sid::MASK_SLURS);
        case Style470Disposition::CHECK_IF_TIES_EXPLICIT: return features.ties && style.has_explicit_value(Sid::MASK_TIES);
    }
    return false;
}

bool is_neutral_five_only(const MStyle &style, Sid sid) {
    const PropertyValue &actual = style.value(sid);
    switch (sid) {
        case Sid::MASK_SLURS:
        case Sid::MASK_TIES: return !actual.to_bool();
        case Sid::LYRICS_STACKING_ORDER: return actual.to_int() == int(LyricsStackingOrder::LYRICS_AFTER_PEDALS);
        // 4.70 draws dashed barlines with barWidth; compat load mirrors BAR_WIDTH into DASH_BAR_WIDTH.
        case Sid::DASH_BAR_WIDTH: return actual == style.value(Sid::BAR_WIDTH);
        default: return actual == StyleDef::style_values[loia::usize(sid)].default_value;
    }
}

void write_style_tag_470(XmlWriter &xml, const StyleDef::StyleValue &st, const PropertyValue &val) {
    switch (st.value_type()) {
        case PType::SPATIUM: xml.tag(st.xml_name, val.value<Spatium>().val()); break;
        case PType::DIRECTION_V: xml.tag(st.xml_name, int(val.value<DirectionV>())); break;
        case PType::ORIENTATION: xml.tag(st.xml_name, TConv::to_xml(val.value<Orientation>())); break;
        case PType::SHARED_LABEL_ORIENTATION: xml.tag(st.xml_name, TConv::to_xml(val.value<SharedLabelOrientation>())); break;
        case PType::ALIGN: xml.tag(st.xml_name, TConv::to_xml(val.value<Align>())); break;
        case PType::ALIGN_H: xml.tag(st.xml_name, TConv::to_xml(val.value<AlignH>())); break;
        case PType::LINE_TYPE: xml.tag_property(st.xml_name, val); break;
        case PType::TIE_PLACEMENT: xml.tag(st.xml_name, TConv::to_xml(val.value<TiePlacement>())); break;
        case PType::TIE_DOTS_PLACEMENT: xml.tag(st.xml_name, TConv::to_xml(val.value<TieDotsPlacement>())); break;
        case PType::TIMESIG_PLACEMENT: xml.tag(st.xml_name, TConv::to_xml(val.value<TimeSigPlacement>())); break;
        case PType::TIMESIG_STYLE: xml.tag(st.xml_name, TConv::to_xml(val.value<TimeSigStyle>())); break;
        case PType::TIMESIG_MARGIN: xml.tag(st.xml_name, TConv::to_xml(val.value<TimeSigVSMargin>())); break;
        case PType::CHORD_PRESET_TYPE: xml.tag(st.xml_name, TConv::to_xml(val.value<ChordStylePreset>())); break;
        case PType::NOTE_SPELLING_TYPE: xml.tag(st.xml_name, TConv::to_xml(val.value<NoteSpellingType>())); break;
        case PType::LH_TAPPING_SYMBOL: xml.tag(st.xml_name, TConv::to_xml(val.value<LHTappingSymbol>())); break;
        case PType::RH_TAPPING_SYMBOL: xml.tag(st.xml_name, TConv::to_xml(val.value<RHTappingSymbol>())); break;
        case PType::TEXT_STYLE: xml.tag(st.xml_name, TConv::to_xml(val.value<TextStyleType>())); break;
        case PType::PARENTHESES_MODE: xml.tag(st.xml_name, TConv::to_xml(val.value<ParenthesesMode>())); break;
        case PType::PLAY_COUNT_PRESET: xml.tag(st.xml_name, TConv::to_xml(val.value<RepeatPlayCountPreset>())); break;
        case PType::MEASURE_NUMBER_PLACEMENT: xml.tag(st.xml_name, TConv::to_xml(val.value<MeasureNumberPlacement>())); break;
        case PType::INSTRUMENT_NAMES_ALIGN: xml.tag(st.xml_name, TConv::to_xml(val.value<InstrumentNamesAlign>())); break;
        case PType::INSTRUMENT_NAMES_FORMAT: xml.tag(st.xml_name, TConv::to_xml(val.value<InstrumentNamesFormat>())); break;
        case PType::AUTO_ON_OFF: xml.tag(st.xml_name, TConv::to_xml(val.value<AutoOnOff>())); break;
        default: {
            PropertyValue emitted = val;
            if (emitted.is_enum()) {
                emitted = emitted.enum_int();
            }
            xml.tag_property(st.xml_name, emitted);
        } break;
    }
}
} // namespace

void MStyle::save_470(XmlWriter &xml, [[maybe_unused]] const write::Write470Features &features, bool force_show_one_instrument,
                      loia::Optional<loia::FnRef<void(XmlWriter &)>> write_inline_chord_list) const {
    if (xml.has_error()) return;
    xml.start_element("Style");

    for (const StyleDef::StyleValue &st : StyleDef::style_values) {
        if (xml.has_error() || !poll_write_budget()) return;
        const Sid idx = st.sid;
        if (idx == Sid::SPATIUM || !is_legacy_style_470(idx)) {
            continue;
        }
        if (idx == Sid::DEFAULTS_VERSION) {
            xml.tag(st.xml_name, 470);
            continue;
        }
        if (idx == Sid::HIDE_INSTRUMENT_NAME_IF_ONE_INSTRUMENT && force_show_one_instrument) {
            xml.tag(st.xml_name, 0);
            continue;
        }
        write_style_tag_470(xml, st, value(idx));
    }

    if (xml.has_error()) return;
    xml.tag("spatium", value(Sid::SPATIUM).to_real() / ::engrave::score::dpmm);
    if (write_inline_chord_list) {
        (*write_inline_chord_list)(xml);
    }
    xml.end_element();
}

namespace engrave::score {
bool style_sid_is_470_compatible(const MStyle &style, Sid sid, const write::Write470Features &features) {
    const Style470Disposition disposition = style470_disposition(sid);
    if (!is_active_five_only(disposition, style, features)) {
        return true;
    }
    return is_neutral_five_only(style, sid);
}

bool is_style_470_compatible(const MStyle &style, const write::Write470Features &features) {
    for (loia::usize i = 0; i < loia::usize(Sid::STYLES); ++i) {
        if (!poll_write_budget()) return false;
        if (!style_sid_is_470_compatible(style, static_cast<Sid>(i), features)) {
            return false;
        }
    }
    return true;
}

loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features) {
    const MStyle &style = score.style();
    loia::String rejected;
    for (const StyleDef::StyleValue &st : StyleDef::style_values) {
        if (!poll_write_budget()) return loia::nullopt;
        // The export plan reports these score-level styles as defined visual losses.
        if (st.sid == Sid::MASK_SLURS || st.sid == Sid::MASK_TIES || st.sid == Sid::LYRICS_STACKING_ORDER) continue;
        if (!style_sid_is_470_compatible(style, st.sid, features)) {
            if (!rejected.empty()) {
                rejected += ", ";
            }
            rejected += "style ";
            rejected.append(st.xml_name);
        }
    }
    if (rejected.empty()) {
        return loia::nullopt;
    }
    return rejected;
}
} // namespace engrave::score

// ====================================================
// Static
// ====================================================

PType MStyle::value_type(const Sid i) { return StyleDef::style_values[loia::usize(i)].value_type(); }

const char *MStyle::value_name(const Sid i) {
    if (i == Sid::NOSTYLE) {
        static const char *no_style = "no style";
        return no_style;
    }
    const loia::StrView name = StyleDef::style_values[loia::usize(i)].xml_name;
    return name.empty() ? "" : name.data();
}

Sid MStyle::style_idx(loia::StrView name) {
    for (const StyleDef::StyleValue &st : StyleDef::style_values) {
        if (st.xml_name == name) {
            return st.sid;
        }
    }
    return Sid::NOSTYLE;
}
