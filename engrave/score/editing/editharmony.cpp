// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {

engrave::Result<void> EditHarmony::validate_initial_text(loia::StrView raw_text) {
    // Parsing creates authored parentheses, so reject empty tokens before running setters.
    loia::String text(engrave::base::text_ops::trim_unicode(raw_text));
    if (text.starts_with('(')) engrave::base::text_ops::remove_range(text, 0, 1);
    if (text.ends_with(')') && engrave::base::text_ops::count(text, U'(') < engrave::base::text_ops::count(text, U')')) {
        engrave::base::text_ops::remove_range(text, text.size() - 1, 1);
    }
    for (const auto step : loia::utf8::codepoints(text.view())) {
        if (step.cp != U'|' && !engrave::base::text_ops::is_unicode_space(step.cp)) return {};
    }
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "a harmony requires nonempty initial text"});
}

engrave::Result<HarmonyAdded> EditHarmony::create(Measure &measure, Fraction rtick, track_idx_t track, const HarmonySpec &spec) {
    const PropertySetting *last_text = nullptr;
    for (loia::usize i = spec.props.size(); i-- > 0;) {
        if (spec.props[i].pid == Pid::TEXT) {
            last_text = &spec.props[i];
            break;
        }
    }
    if (!last_text)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "a harmony requires nonempty initial text"});
    if (auto valid = validate_initial_text(last_text->value.value<loia::String>()); !valid) return loia::Unexpected(valid.error());

    Segment *pending = nullptr;
    auto discard_segment = loia::make_defer([&] { delete pending; });
    Segment *segment = spec.existing_segment;
    if (!segment) {
        segment = measure.find_segment_r(SegmentType::CHORD_REST, rtick);
        if (!segment) {
            if (!spec.create_missing_segment) {
                return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "anchor: a ChordRest segment is required"});
            }
            // Parse against the correct tick and key, but publish the segment only
            // after the Harmony has passed every check, including in prefix mode.
            pending = Factory::create_segment(&measure, SegmentType::CHORD_REST, rtick);
            segment = pending;
        }
    }
    if (!segment->is_chord_rest_type()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "anchor: a ChordRest segment is required"});
    }

    Harmony *harmony = Factory::create_harmony(segment);
    auto guard = loia::make_defer([harmony] { delete harmony; });
    if (!harmony) return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "the engine does not create a Harmony"});
    harmony->set_track(track);

    auto apply_prop = [&](const PropertySetting &setting) {
        const PropertyFlags flags = harmony->property_flags(setting.pid);
        harmony->set_property(setting.pid, setting.value);
        harmony->set_property_flags(setting.pid, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
    };

    // The parser's meaning depends on the type, independently of property order.
    for (const PropertySetting &setting : spec.props)
        if (setting.pid == Pid::HARMONY_TYPE) apply_prop(setting);
    for (const PropertySetting &setting : spec.props)
        if (setting.pid != Pid::HARMONY_TYPE) apply_prop(setting);

    if (harmony->chords().empty() || engrave::base::text_ops::trim_unicode(harmony->xml_text()).empty() ||
        (harmony->xml_text().contains('<') && engrave::base::text_ops::trim_unicode(harmony->plain_text()).empty()))
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "a harmony requires nonempty initial text"});

    loia::Vec<engrave::Diagnostic> warnings;
    if (harmony->harmony_type() != HarmonyType::ROMAN) {
        for (const auto &chord : harmony->chords()) {
            if (tpc_is_valid(chord->root_tpc()) || tpc_is_valid(chord->bass_tpc())) continue;
            warnings.push_back(
                {engrave::Severity::WARNING, loia::format("Unrecognized harmony '{}', retained as custom text", harmony->plain_text())});
            break;
        }
    }
    for (const auto &other : segment->measure()->segments()) {
        if (other.rtick() != segment->rtick()) continue;
        for (const auto *item : other.annotations()) {
            if (item->staff_idx() == harmony->staff_idx() &&
                (item->is_harmony() || (item->is_fret_diagram() && to_fret_diagram(item)->harmony()))) {
                warnings.push_back({engrave::Severity::WARNING, "Duplicate harmony at the same tick and staff"});
                break;
            }
        }
    }

    Score *score = harmony->score();
    if (pending) {
        discard_segment.dismiss();
        score->add_element_linked(pending);
    }
    guard.dismiss();
    score->add_element_linked(harmony);
    return HarmonyAdded{harmony, pending, loia::move(warnings)};
}

} // namespace engrave::score
