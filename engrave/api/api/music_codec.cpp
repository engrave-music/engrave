module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.types;
import engrave.score.editing;
import engrave.score.semantic;

namespace engrave::api {

namespace {
loia::Unexpected<Error> invalid(loia::String message, Reason reason = Reason::VALUE_RANGE) {
    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT, .message = loia::move(message), .reason = reason});
}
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

namespace {
loia::Span<const loia::StrView> mark_tokens(loia::StrView kind, loia::StrView field) {
    for (const auto &spec : mark_vocabulary()) {
        if (spec.kind != kind) continue;
        for (const auto &entry : spec.fields)
            if (entry.name == field) return entry.tokens;
    }
    return {};
}

loia::StrView token_at(loia::Span<const loia::StrView> tokens, int index) {
    return index >= 0 && static_cast<loia::usize>(index) < tokens.size() ? tokens[index] : loia::StrView{};
}
} // namespace

loia::StrView barline_token(loia::StrView input) { return mark_token("barline", "subtype", input).value_or(input); }

loia::StrView hairpin_token(engrave::score::HairpinType type) { return token_at(mark_tokens("hairpin", "subtype"), int(type)); }

loia::StrView mark_symbol(loia::StrView symbol, bool fermata) {
    if (fermata) return mark_token("fermata", "symbol", symbol).value_or(symbol);
    if (const auto articulation = mark_token("articulation", "symbol", symbol)) return *articulation;
    return mark_token("ornament", "symbol", symbol).value_or(symbol);
}

loia::StrView spanner_name(loia::StrView type) {
    for (const auto &spec : mark_vocabulary())
        if (spec.line && !spec.element.empty() && (type == spec.kind || type == spec.element)) return spec.element;
    return {};
}

loia::StrView arpeggio_token(engrave::score::ArpeggioType type) { return token_at(mark_tokens("arpeggio", "subtype"), int(type)); }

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
                return invalid(loia::format("invalid {} token '{}'", name_of(pid), name), Reason::VALUE_TOKEN);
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
        if (pid == Pid::END) return invalid(loia::format("no property '{}'", name), Reason::PROPERTY_UNKNOWN);
        if (!seen.insert(pid).second) return invalid(loia::format("duplicate property '{}'", name));
        const loia::Optional<bool> listed = settable(type, pid);
        if (!listed.has_value())
            return invalid(loia::format("a {} has no property '{}'", type, name_of(pid)), Reason::PROPERTY_NOT_ON_TYPE);
        if (!*listed) {
            return invalid(loia::format("'{}' of a {} is changed by structural operations only", name_of(pid), type),
                           Reason::PROPERTY_STRUCTURAL);
        }
        auto checked = property_value(pid, value);
        if (!checked) return loia::Unexpected(checked.error());
        if (auto valid = validate_setting(type, {pid, *checked}); !valid) return loia::Unexpected(valid.error());
        settings.push_back({pid, *checked});
    }
    return settings;
}

bool tempo_appearance_setting(const Setting &setting) {
    return setting.pid == Pid::PLACEMENT || setting.pid == Pid::OFFSET || setting.pid == Pid::COLOR || setting.pid == Pid::VISIBLE;
}

bool arpeggio_span_setting(const Setting &setting) { return setting.pid == Pid::ARPEGGIO_SPAN; }

void apply_glissando_type(engrave::score::Glissando &line, const Setting &setting) {
    if (setting.pid != Pid::GLISS_TYPE) return;
    const auto flags = line.property_flags(setting.pid);
    line.set_glissando_type(setting.value.value<engrave::score::GlissandoType>());
    line.trigger_layout();
    if (flags == PropertyFlags::STYLED) line.set_property_flags(setting.pid, PropertyFlags::UNSTYLED);
}

void apply_linked_trill_type(engrave::score::Trill &trill, const Setting &setting) {
    if (setting.pid == Pid::TRILL_TYPE) mutate_trill_type(trill, engrave::score::TrillType(setting.value.to_int()));
}

Result<engrave::score::BarLineType> parse_barline_type(const loia::String &subtype) {
    auto parsed = property_value(Pid::BARLINE_TYPE, Enum{subtype.empty() ? loia::String("normal") : subtype});
    if (!parsed) return loia::Unexpected(parsed.error());
    return parsed->value<engrave::score::BarLineType>();
}

loia::Optional<engrave::score::BarLineType> take_barline_type(loia::Vec<Setting> &settings) {
    for (auto it = settings.begin(); it != settings.end(); ++it) {
        if (it->pid != Pid::BARLINE_TYPE) continue;
        const auto type = it->value.value<engrave::score::BarLineType>();
        settings.erase(it);
        return type;
    }
    return loia::nullopt;
}

void set_setting(EngravingItem &item, const Setting &setting) {
    if (setting.pid == Pid::PLACEMENT && item.has_voice_assignment_properties()) {
        const auto direction = setting.value.value<PlacementV>() == PlacementV::ABOVE ? DirectionV::UP : DirectionV::DOWN;
        Setting{Pid::DIRECTION, direction}.apply_initial(item);
    } else {
        setting.apply_initial(item);
    }
}

void change_settings(EngravingItem &item, const loia::Vec<Setting> &props) {
    for (const auto &[pid, value] : props) {
        const auto flags = item.property_flags(pid);
        item.change_property(pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
    }
}
} // namespace engrave::api
