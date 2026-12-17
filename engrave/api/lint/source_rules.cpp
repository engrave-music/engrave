module engrave.api.internal;

import loia;
import engrave;
import engrave.score.dom;
import engrave.score.types;

namespace engrave::api {
loia::Vec<LintFinding> source_findings(const engrave::score::Score &score, int first, int last) {
    engrave::score::LayoutReadBarrier barrier;
    loia::Vec<LintFinding> result;
    int index = -1;
    loia::i32 printed = 0;
    for (const auto *measure : score.measures_view()) {
        const loia::i32 printed_num = measure->exclude_from_numbering() ? 0 : ++printed;
        if (++index > last) break;
        if (index < first) continue;
        const auto report = [&](LintRule rule, const engrave::score::EngravingItem &item, loia::StrView message,
                                const engrave::score::EngravingItem *other = nullptr) {
            auto offset = item.tick() - measure->tick();
            offset.reduce();
            engrave::Position at{from_engine(measure->eid()),
                                 {offset.numerator64(), offset.denominator64()},
                                 static_cast<int>(engrave::score::track2staff(item.track())),
                                 static_cast<int>(engrave::score::track2voice(item.track())),
                                 index,
                                 printed_num};
            LintFinding finding{.rule = rule, .severity = Severity::WARNING, .at = at, .message = loia::String(message)};
            if (other && other->eid().is_valid()) finding.elements.push_back(from_engine(other->eid()));
            if (item.eid().is_valid()) finding.elements.push_back(from_engine(item.eid()));
            result.push_back(loia::move(finding));
        };
        // A primary voice's full-measure rest is normal. A secondary voice
        // containing only rests often leaves an unintended extra rest visible.
        const auto tracks = score.nstaves() * engrave::score::voices;
        auto occupied = loia::Vec<loia::u8>::filled(tracks, 0);
        loia::Vec<const engrave::score::EngravingItem *> rests;
        for (auto *segment : measure->segments_view(engrave::score::SegmentType::CHORD_REST)) {
            for (loia::usize track = 0; track < tracks; ++track) {
                const auto *item = segment->element(track);
                if (!item) continue;
                if (engrave::score::track2voice(track)) {
                    if (!item->is_rest())
                        occupied[track] = 1;
                    else if (item->visible() && !engrave::score::to_rest(item)->is_gap())
                        rests.push_back(item);
                }
                if (item->is_chord()) {
                    const auto *chord = engrave::score::to_chord(item);
                    const auto notes = chord->notes();
                    if (!notes.empty() && !chord->lyrics().empty() &&
                        loia::all_of(notes.begin(), notes.end(),
                                     [](const engrave::score::Note *n) { return n && n->tie_back() != nullptr; })) {
                        for (const auto *lyric : chord->lyrics()) {
                            if (!lyric || lyric->generated()) continue;
                            const auto plain = lyric->plain_text();
                            const auto trimmed = plain.view().trim();
                            if (trimmed.empty() || trimmed == "_") continue;
                            report(LintRule::LYRIC_ON_TIED_NOTE, *lyric,
                                   loia::format("Lyric '{}' (verse {}) is attached to a chord whose notes are all tied in from a previous "
                                                "chord.",
                                                trimmed, lyric->verse() + 1),
                                   chord);
                        }
                    }
                }
            }
            loia::HashMap<loia::u64, const engrave::score::Harmony *> harmonies;
            for (const auto *item : segment->annotations()) {
                if (!item->is_harmony()) continue;
                const auto *harmony = engrave::score::to_harmony(item);
                if (harmony->harmony_type() == engrave::score::HarmonyType::STANDARD && !engrave::score::tpc_is_valid(harmony->root_tpc()))
                    report(LintRule::CHORD_SYMBOL_UNPARSED, *item, "The chord symbol has no recognized root.");
                const auto key = (loia::u64(engrave::score::track2staff(item->track())) << 32) | loia::u32(harmony->harmony_type());
                const auto [prior, inserted] = harmonies.emplace(key, harmony);
                if (!inserted)
                    report(LintRule::CHORD_SYMBOL_DUPLICATE, *item, "Multiple chord symbols share this position.", prior->second);
            }
        }
        for (const auto *rest : rests)
            if (!occupied[rest->track()])
                report(LintRule::VISIBLE_REST_IN_EMPTY_VOICE, *rest, "A visible rest is the only music in this secondary voice.");
    }
    return result;
}
} // namespace engrave::api
