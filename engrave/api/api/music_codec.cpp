module engrave.internal;

import loia;
import engrave.engraving.dom;
import engrave.engraving.types;
import engrave.engraving.editing;

namespace engrave::api {

namespace {
loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

int effective_ottava_offset(const engrave::score::Staff &staff, const engrave::score::Fraction &tick, int linked_ottava,
                            bool use_staff_links) {
    if (staff.is_drum_staff(tick)) return 0;
    if (const int offset = staff.pitch_offset(tick); offset != 0) return offset;
    if (linked_ottava != 0) return linked_ottava;
    if (use_staff_links && staff.has_links()) {
        for (const auto *link : staff.link_list()) {
            if (!link || !link->is_staff()) continue;
            if (const int offset = engrave::score::to_staff(link)->pitch_offset(tick); offset != 0) return offset;
        }
    }
    return 0;
}
} // namespace

int sounding_pitch(const engrave::score::Note &note) {
    const auto &staff = *note.staff();
    const auto tick = note.chord()->tick();
    if (staff.is_drum_staff(tick)) return note.pitch();
    // Ottavas change the octave without respelling the pitch class. Playback-only capos do not.
    return note.pitch() + staff.pitch_offset(tick) + note.linked_ottava_pitch_offset();
}

SpelledPitch spelling(int pitch, int tpc) {
    if (!engrave::score::tpc_is_valid(tpc)) {
        tpc = engrave::score::pitch2tpc(pitch, engrave::score::Key::C, engrave::score::Prefer::NEAREST);
    }
    return {static_cast<StepName>(engrave::score::tpc2step(tpc)), static_cast<int>(engrave::score::tpc2alter(tpc)),
            (pitch - engrave::score::tpc2pitch(tpc)) / engrave::score::pitch_delta_octave - 1};
}

MarkScope annotation_scope(const engrave::score::EngravingItem &item) {
    using engrave::score::ElementType;
    using engrave::score::VoiceAssignment;
    const auto type = item.type();
    if (item.system_flag() || type == ElementType::TEMPO_TEXT || type == ElementType::SYSTEM_TEXT || type == ElementType::REHEARSAL_MARK)
        return MarkScope::SYSTEM;
    if (type == ElementType::DYNAMIC || type == ElementType::EXPRESSION) {
        switch (static_cast<const engrave::score::TextBase &>(item).voice_assignment()) {
            case VoiceAssignment::ALL_VOICE_IN_INSTRUMENT: return MarkScope::INSTRUMENT;
            case VoiceAssignment::CURRENT_VOICE_ONLY: return MarkScope::VOICE;
            case VoiceAssignment::ALL_VOICE_IN_STAFF: break;
        }
    }
    return MarkScope::STAFF;
}

TextMark::Kind text_kind(engrave::score::ElementType type) {
    using engrave::score::ElementType;
    if (type == ElementType::STAFF_TEXT) return TextMark::Kind::STAFF;
    if (type == ElementType::SYSTEM_TEXT) return TextMark::Kind::SYSTEM;
    if (type == ElementType::REHEARSAL_MARK) return TextMark::Kind::REHEARSAL;
    return TextMark::Kind::EXPRESSION;
}

Result<void> validate_pitch(const Pitch &pitch, PitchDomain domain) {
    if (domain != PitchDomain::Concert && domain != PitchDomain::Written) return invalid("unknown pitch domain");
    if (!pitch.spelled) {
        if (!engrave::score::pitch_is_valid(pitch.pitch)) return invalid(loia::format("{} is not a pitch", pitch.pitch));
        if (pitch.tpc && !engrave::score::tpc_is_valid(*pitch.tpc))
            return invalid(loia::format("{} is not a tonal pitch class", *pitch.tpc));
        if (pitch.tpc && (pitch.pitch - engrave::score::tpc2pitch(*pitch.tpc)) % engrave::score::pitch_delta_octave != 0)
            return invalid("the MIDI pitch and tonal pitch class disagree");
        return {};
    }
    if (pitch.tpc) return invalid("spelled and tpc are mutually exclusive");
    const auto &spelled = pitch.spelled;
    const auto step = static_cast<int>(spelled->step);
    if (step < 0 || step >= engrave::score::step_delta_octave || spelled->alter < -3 || spelled->alter > 3)
        return invalid("a pitch needs a step from C through B and an alteration from -3 through 3");
    return {};
}

Result<Pitch> entry_pitch(const Pitch &pitch, const engrave::score::Staff &staff, engrave::score::Fraction tick, PitchDomain domain,
                          int linked_ottava, bool use_staff_links) {
    using engrave::score::Transpose;
    if (auto valid = validate_pitch(pitch, domain); !valid) return loia::Unexpected(valid.error());
    const bool apply_ottava = !staff.is_drum_staff(tick) && (domain == PitchDomain::Concert || !pitch.spelled);
    const int ottava = apply_ottava ? effective_ottava_offset(staff, tick, linked_ottava, use_staff_links) : 0;
    if (!pitch.spelled) {
        const loia::i64 midi = static_cast<loia::i64>(pitch.pitch) - ottava;
        if (midi < engrave::score::min_pitch || midi > engrave::score::max_pitch) return invalid("the concert pitch is outside MIDI range");
        return Pitch{static_cast<int>(midi), pitch.tpc};
    }
    const auto &spelled = pitch.spelled;
    const auto step = static_cast<int>(spelled->step);
    const auto tpc = engrave::score::step2tpc(step, static_cast<engrave::score::AccidentalVal>(spelled->alter));
    const auto interval = staff.transpose(tick);
    const auto midi = (static_cast<loia::i64>(spelled->octave) + 1) * engrave::score::pitch_delta_octave + engrave::score::tpc2pitch(tpc) +
                      (domain == PitchDomain::Written ? interval.chromatic : -ottava);
    if (midi < engrave::score::min_pitch || midi > engrave::score::max_pitch) return invalid("the concert pitch is outside MIDI range");

    int concert_tpc = tpc;
    if (domain == PitchDomain::Written) {
        concert_tpc = Transpose::transpose_tpc(tpc, interval, true);
        auto inverse = interval;
        inverse.flip();
        if (Transpose::transpose_tpc(concert_tpc, inverse, true) != tpc)
            return invalid("the written pitch cannot retain its spelling under this transposition");
    }
    return Pitch{static_cast<int>(midi), concert_tpc};
}

loia::StrView barline_token(loia::StrView input) {
    if (input == "final") return "end";
    if (input == "reverse_end") return "reverse-end";
    if (input == "double_heavy") return "double-heavy";
    return input;
}

loia::StrView hairpin_token(engrave::score::HairpinType type) {
    using engrave::score::HairpinType;
    switch (type) {
        case HairpinType::CRESC_HAIRPIN: return "crescendo";
        case HairpinType::DIM_HAIRPIN: return "diminuendo";
        case HairpinType::CRESC_LINE: return "crescendo_line";
        case HairpinType::DIM_LINE: return "diminuendo_line";
        case HairpinType::INVALID: return {};
    }
    return {};
}

loia::StrView mark_symbol(loia::StrView symbol, bool fermata) {
    struct Alias {
        loia::StrView token, name;
    };

    static constexpr Alias articulations[] = {{"staccato", "articStaccatoAbove"},
                                              {"staccatissimo", "articStaccatissimoAbove"},
                                              {"accent", "articAccentAbove"},
                                              {"tenuto", "articTenutoAbove"},
                                              {"marcato", "articMarcatoAbove"},
                                              {"portato", "articTenutoStaccatoAbove"},
                                              {"upbow", "stringsUpBow"},
                                              {"downbow", "stringsDownBow"},
                                              {"harmonic", "stringsHarmonic"},
                                              {"snap_pizzicato", "pluckedSnapPizzicatoAbove"},
                                              {"trill", "ornamentTrill"},
                                              {"mordent", "ornamentMordent"},
                                              {"prall", "ornamentShortTrill"},
                                              {"turn", "ornamentTurn"},
                                              {"inverted_turn", "ornamentTurnInverted"},
                                              {"schleifer", "ornamentSchleifer"}};
    static constexpr Alias fermatas[] = {{"fermata", "fermataAbove"},
                                         {"short", "fermataShortAbove"},
                                         {"long", "fermataLongAbove"},
                                         {"very_short", "fermataVeryShortAbove"},
                                         {"very_long", "fermataVeryLongAbove"}};
    for (const auto &alias : fermata ? loia::Span<const Alias>(fermatas) : loia::Span<const Alias>(articulations))
        if (symbol == alias.token) return alias.name;
    return symbol;
}

loia::StrView spanner_name(loia::StrView type) {
    struct Alias {
        loia::StrView token, name;
    };

    static constexpr Alias lines[] = {{"slur", "Slur"},     {"hairpin", "HairPin"}, {"glissando", "Glissando"}, {"trill", "Trill"},
                                      {"ottava", "Ottava"}, {"pedal", "Pedal"},     {"text_line", "TextLine"}};
    for (const auto &line : lines)
        if (type == line.token || type == line.name) return line.name;
    return {};
}

loia::StrView arpeggio_token(engrave::score::ArpeggioType type) {
    using engrave::score::ArpeggioType;
    switch (type) {
        case ArpeggioType::NORMAL: return "normal";
        case ArpeggioType::UP: return "up";
        case ArpeggioType::DOWN: return "down";
        case ArpeggioType::BRACKET: return "bracket";
        case ArpeggioType::UP_STRAIGHT: return "up_straight";
        case ArpeggioType::DOWN_STRAIGHT: return "down_straight";
    }
    return {};
}

using engrave::score::Pid;
using engrave::score::PropertyFlags;
using engrave::score::EngravingItem;
using engrave::score::DirectionV;
using engrave::score::PlacementV;

// Preserve only entities decoded by TextBase's rich-text parser.
loia::String escape_text_ampersands(loia::StrView text) {
    const auto entity = [](loia::StrView tail) {
        return tail.starts_with("amp;") || tail.starts_with("lt;") || tail.starts_with("gt;") || tail.starts_with("quot;");
    };
    loia::String result;
    loia::usize start = 0;
    for (loia::usize i = 0; i < text.size(); ++i) {
        if (text[i] != '&' || entity(text.substr(i + 1))) continue;
        result += text.substr(start, i - start);
        result += "&amp;";
        start = i + 1;
    }
    result += text.substr(start);
    return result;
}

Result<PropertyValue> property_value(Pid pid, const Value &value) {
    if (pid == Pid::BEGIN_TEXT || pid == Pid::CONTINUE_TEXT || pid == Pid::END_TEXT) {
        if (const auto *text = loia::get_if<loia::String>(&value)) return PropertyValue(escape_text_ampersands(*text));
    }
    if (const auto *fraction = loia::get_if<Fraction>(&value); fraction && fraction->den <= 0)
        return invalid(loia::format("{} requires a positive denominator", name_of(pid)));
    // Check the catalogue before invoking legacy enum readers. Some accept
    // arbitrary integers as barline bitmasks or assert on unknown dynamics.
    const auto type = engrave::score::property_type(pid);
    if (pid == Pid::BARLINE_TYPE || pid == Pid::DYNAMIC_TYPE || pid == Pid::GLISS_TYPE) {
        if (const auto *token = loia::get_if<Enum>(&value)) {
            const auto name = pid == Pid::BARLINE_TYPE ? barline_token(token->token) : token->token.view();
            const auto tokens = enum_tokens(type);
            if (loia::find(tokens.begin(), tokens.end(), name) == tokens.end())
                return invalid(loia::format("invalid {} token '{}'", name_of(pid), name));
        }
    }
    return from_value(type, value);
}

Result<void> validate_setting(loia::StrView type, const Setting &setting, const engrave::score::EngravingObject *target) {
    using engrave::score::TremoloType;
    const auto &[pid, value] = setting;
    auto in_range = [&](int low, int high) { return value.to_int() >= low && value.to_int() <= high; };
    bool valid = true;
    switch (pid) {
        case Pid::TREMOLO_TYPE:
            valid = type == "TremoloTwoChord" ? in_range(int(TremoloType::C8), int(TremoloType::C256)) :
                                                type == "TremoloSingleChord" && in_range(int(TremoloType::R8), int(TremoloType::BUZZ_ROLL));
            break;
        case Pid::TREMOLO_STYLE: valid = in_range(0, int(engrave::score::TremoloStyle::TRADITIONAL_ALTERNATE)); break;
        case Pid::ARPEGGIO_TYPE: valid = in_range(0, int(engrave::score::ArpeggioType::DOWN_STRAIGHT)); break;
        case Pid::OTTAVA_TYPE: valid = in_range(0, int(engrave::score::OttavaType::OTTAVA_22MB)); break;
        case Pid::TRILL_TYPE: valid = in_range(0, int(engrave::score::TrillType::PRALLPRALL_LINE)); break;
        case Pid::HAIRPIN_TYPE: valid = in_range(0, int(engrave::score::HairpinType::DIM_LINE)); break;
        case Pid::SYLLABIC: valid = in_range(0, int(engrave::score::LyricsSyllabic::MIDDLE)); break;
        case Pid::VERSE: valid = in_range(0, lyric_verse_count - 1); break;
        case Pid::LYRIC_TICKS: valid = value.value<engrave::score::Fraction>().numerator64() >= 0; break;
        case Pid::ARPEGGIO_SPAN:
            if (value.to_int() < 1) return invalid("arpeggioSpan must be at least one track");
            // During creation the live target is the anchor chord. SetProperty
            // supplies the arpeggio itself. Check every linked part before writing.
            if (target) {
                for (const auto *peer : target->link_list()) {
                    if (!peer->is_engraving_item()) return invalid("an arpeggio requires a track");
                    const auto *item = engrave::score::to_engraving_item(peer);
                    const auto *part = item->part();
                    if (!part) return invalid("an arpeggio requires a part");
                    const auto limit = loia::min(part->track_range().end_track, item->score()->ntracks());
                    if (item->track() >= limit || static_cast<loia::usize>(value.to_int()) > limit - item->track())
                        return invalid("arpeggioSpan exceeds the remaining tracks in the part");
                }
            }
            break;
        default: break;
    }
    if (!valid) return invalid(loia::format("invalid {} for {}", name_of(pid), type));
    return {};
}

// The properties of an operation, resolved against the type the new item will have
// and checked against the catalogue, as SetProperty checks them.
Result<loia::Vec<Setting>> settings(const Props &props, loia::StrView type) {
    loia::Vec<Setting> settings;
    settings.reserve(props.size());
    loia::FlatSet<Pid> seen;
    for (const auto &[name, value] : props) {
        const Pid pid = pid_of(name);
        if (pid == Pid::VOICE || pid == Pid::TRACK || name == "track" || name == "VOICE")
            return invalid(loia::format("cannot set '{}' in props, set voice on the anchor, start or end selector instead", name));
        if (pid == Pid::END) return invalid(loia::format("no property '{}'", name));
        if (!seen.insert(pid).second) return invalid(loia::format("duplicate property '{}'", name));
        const loia::Optional<bool> listed = settable(type, pid);
        if (!listed.has_value()) return invalid(loia::format("a {} has no property '{}'", type, name_of(pid)));
        if (!*listed) {
            return invalid(loia::format("'{}' of a {} is changed by structural operations only", name_of(pid), type));
        }
        auto checked = property_value(pid, value);
        if (!checked) return loia::Unexpected(checked.error());
        if (auto valid = validate_setting(type, {pid, *checked}); !valid) return loia::Unexpected(valid.error());
        settings.push_back({pid, *checked});
    }
    return settings;
}

void set_setting(EngravingItem &item, const Setting &setting) {
    auto [pid, value] = setting;
    if (pid == Pid::PLACEMENT && item.has_voice_assignment_properties()) {
        pid = Pid::DIRECTION;
        value = value.value<PlacementV>() == PlacementV::ABOVE ? DirectionV::UP : DirectionV::DOWN;
    }
    const PropertyFlags flags = item.property_flags(pid);
    if (pid == Pid::TEXT && !item.is_harmony()) value = PropertyValue(escape_text_ampersands(value.value<loia::String>()));
    item.set_property(pid, value);
    item.set_property_flags(pid, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
}

void change_settings(EngravingItem &item, const loia::Vec<Setting> &props) {
    for (const auto &[pid, value] : props) {
        const auto flags = item.property_flags(pid);
        item.change_property(pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
    }
}
} // namespace engrave::api
