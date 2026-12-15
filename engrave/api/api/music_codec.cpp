module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.types;
import engrave.score.editing;
import engrave.score.semantic;

namespace engrave::api {

namespace {
loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }
} // namespace

int sounding_pitch(const engrave::score::Note &note) { return engrave::score::semantic::pitch_view(note).sounding; }

SpelledPitch spelling(int pitch, int tpc) { return engrave::score::semantic::spell_pitch(pitch, tpc); }

MarkScope annotation_scope(const engrave::score::EngravingItem &item) { return engrave::score::semantic::mark_scope(item); }

TextMark::Kind text_kind(engrave::score::ElementType type) { return engrave::score::semantic::mark_text_kind(type); }

Result<void> validate_pitch(const Pitch &pitch, PitchDomain domain) {
    return engrave::score::semantic::validate_pitch_input(pitch, domain);
}

Result<Pitch> entry_pitch(const Pitch &pitch, const engrave::score::Staff &staff, engrave::score::Fraction tick, PitchDomain domain,
                          int linked_ottava, bool use_staff_links) {
    auto resolved = engrave::score::semantic::resolve_stored_pitch(staff, tick, pitch, domain, linked_ottava, use_staff_links);
    if (!resolved) return loia::Unexpected(loia::move(resolved.error()));
    return Pitch{resolved->stored, resolved->tpc_concert};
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

Result<PropertyValue> property_value(Pid pid, const Value &value) {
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
        case Pid::TEXT:
        case Pid::BEGIN_TEXT:
        case Pid::CONTINUE_TEXT:
        case Pid::END_TEXT:
        case Pid::GLISS_TEXT:
            if (!engrave::base::is_valid_xml_fragment(value.value<loia::String>().view()))
                return invalid(loia::format("'{}' must be a valid XML fragment", name_of(pid)));
            break;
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
