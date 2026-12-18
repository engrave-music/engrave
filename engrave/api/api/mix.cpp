module engrave.api.internal;

import loia;
import engrave;
import engrave.score.dom;
import engrave.api.internal.audio;

namespace engrave {
Result<DocumentMix> DocumentState::mix_for(const ScoreSel &selection, loia::Span<const ScoreMix> edits) const {
    auto selected = select_score(*master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    auto tracks = runtime::score_audio_track_info(*selected);
    const DocumentMix *saved = nullptr;
    const DocumentMix *project = nullptr;
    for (const auto &entry : edits) {
        if (entry.score.excerpt == selection.excerpt) saved = &entry.mix;
        if (!entry.score.excerpt) project = &entry.mix;
    }
    const runtime::ExcerptMixOverrides empty;
    const runtime::ExcerptMixOverrides *overrides = nullptr;
    const runtime::ScoreAudioSettings &imported = audio_defaults;
    loia::Optional<runtime::ScoreAudioSettings> effective;
    if (selection.excerpt) {
        overrides = &empty;
        for (const auto &[id, settings] : audio_defaults.excerpts)
            if (id == *selection.excerpt) overrides = &settings;
        if (project && !saved) {
            effective.emplace(imported);
            effective->master = project->master;
            effective->reverb = project->reverb;
            effective->reverb_send = project->reverb_send;
            for (const auto &track : project->tracks) {
                const auto *part = find_published_item(*master, track.track.part);
                if (!part || !part->is_part()) continue;
                const auto id = score::to_part(part)->id().to_string();
                effective->tracks[{id, track.track.instrument_id}] = {track.gain_db, track.pan, track.mute, track.solo};
                if (track.soundfont && !track.soundfont->empty()) {
                    effective->track_soundfonts[{id, track.track.instrument_id}] = *track.soundfont;
                } else {
                    effective->track_soundfonts.erase({id, track.track.instrument_id});
                }
            }
        }
    }
    const auto defaults = runtime::score_audio_default_mix(effective ? *effective : imported, tracks.as_span(), overrides);
    DocumentMix result{.master = saved ? saved->master : defaults.master,
                       .reverb = saved ? saved->reverb : defaults.reverb,
                       .reverb_send = saved ? saved->reverb_send : defaults.reverb_send};
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        const auto &track = tracks[i];
        const auto &mix = defaults.tracks[i];
        TrackRef ref{from_engine((*selected)->parts()[track.part_index]->eid()), track.instrument_id, track.chord_symbols};
        TrackMix value{
            .track = ref,
            .gain_db = mix.volume_db,
            .pan = mix.balance,
            .mute = mix.mute,
            .solo = mix.solo,
            .soundfont = i < defaults.track_soundfonts.size() ? defaults.track_soundfonts[i] : loia::nullopt,
            .bank = track.bank,
            .program = track.program,
        };
        if (saved)
            for (const auto &item : saved->tracks)
                if (item.track == ref) {
                    value = item;
                    value.bank = track.bank;
                    value.program = track.program;
                    break;
                }
        result.tracks.push_back(loia::move(value));
    }
    return result;
}

namespace api {
namespace {
bool valid_levels(const auto &patch) {
    return (!patch.gain_db || (*patch.gain_db >= -120 && *patch.gain_db <= 24)) && (!patch.pan || (*patch.pan >= -1 && *patch.pan <= 1));
}
} // namespace

Result<Step> prepare(EditContext &context, const SetAudioMix &op) {
    auto selection = context.style_selection(op.score);
    if (!selection) return loia::Unexpected(selection.error());
    if ((op.master && !valid_levels(*op.master)) || (op.reverb_send && !(*op.reverb_send >= 0 && *op.reverb_send <= 1)) ||
        loia::any_of(op.tracks.begin(), op.tracks.end(), [](const auto &patch) { return !valid_levels(patch); }))
        return loia::Unexpected(Error{
            .code = ErrorCode::INVALID_ARGUMENT, .message = "mix gain, pan or reverb send is out of range", .reason = Reason::VALUE_RANGE});
    for (const auto &track : op.tracks) {
        if (!track.preset.empty()) return fail(ErrorCode::UNSUPPORTED, "choosing a preset is not supported");
        if (track.soundfont) {
            const auto *name = loia::get_if<loia::String>(&*track.soundfont);
            if (!name || !name->empty()) {
                if (!context.document_state()) return fail(ErrorCode::ENGINE_FAILURE, "audio engine state is unavailable");
                auto idx = context.document_state()->engine->soundfont_index(*track.soundfont);
                if (!idx) return loia::Unexpected(idx.error());
            }
        }
    }
    return [patch = op, score = *selection](EditContext &ctx) mutable -> Result<void> {
        patch.score = score;
        return ctx.stage_mix(patch);
    };
}

Result<void> EditContext::stage_mix(const SetAudioMix &patch) {
    auto selected = score(*patch.score);
    if (!selected) return loia::Unexpected(selected.error());
    const auto &current = mixes_ ? *mixes_ : document_->mixes;
    auto resolved = document_->mix_for(*patch.score, current.as_span());
    if (!resolved) return loia::Unexpected(resolved.error());
    loia::Vec<TrackRef> soundfonts;
    auto &mix = *resolved;
    if (patch.master) {
        const auto &m = *patch.master;
        mix.master = {m.gain_db.value_or(mix.master.volume_db), m.pan.value_or(mix.master.balance), m.mute.value_or(mix.master.mute),
                      m.solo.value_or(mix.master.solo)};
    }
    mix.reverb = patch.reverb.value_or(mix.reverb);
    mix.reverb_send = patch.reverb_send.value_or(mix.reverb_send);
    for (const auto &p : patch.tracks) {
        auto track = p.track;
        if (p.part) {
            auto operand = target(*p.part, "part", Selector::PART);
            if (!operand) return loia::Unexpected(operand.error());
            auto part = object(*operand, *selected);
            if (!part) return loia::Unexpected(part.error());
            if (!(*part)->is_part() || (*part)->score() != *selected)
                return fail(ErrorCode::INVALID_ARGUMENT, "the part must belong to the selected score");
            track.part = from_engine((*part)->eid());
        }
        auto it = loia::find_if(mix.tracks.begin(), mix.tracks.end(), [&](const auto &item) {
            return item.track.part == track.part && item.track.chord_symbols == track.chord_symbols &&
                   ((p.part && track.instrument_id.empty()) || item.track.instrument_id == track.instrument_id);
        });
        if (it == mix.tracks.end()) return fail(ErrorCode::INVALID_ARGUMENT, "the selected track does not belong to this score");
        it->gain_db = p.gain_db.value_or(it->gain_db);
        it->pan = p.pan.value_or(it->pan);
        it->mute = p.mute.value_or(it->mute);
        it->solo = p.solo.value_or(it->solo);
        if (p.soundfont) {
            soundfonts.push_back(it->track);
            const auto *name = loia::get_if<loia::String>(&*p.soundfont);
            if (name && name->empty()) {
                it->soundfont.reset();
            } else {
                auto idx = document_->engine->soundfont_index(*p.soundfont);
                if (!idx) return loia::Unexpected(idx.error());
                it->soundfont = document_->engine->soundfont_display_name(static_cast<loia::usize>(*idx));
            }
        }
    }
    if (!mixes_) mixes_ = document_->mixes;
    const auto saved =
        loia::find_if(mixes_->begin(), mixes_->end(), [&](const auto &item) { return item.score.excerpt == patch.score->excerpt; });
    auto &entry = saved == mixes_->end() ? mixes_->emplace_back(ScoreMix{*patch.score}) : *saved;
    entry.mix = loia::move(mix);
    entry.edits.reverb |= patch.reverb.has_value();
    entry.edits.reverb_send |= patch.reverb_send.has_value();
    auto &edited = entry.edits.soundfonts;
    for (auto &track : soundfonts)
        if (loia::find(edited.begin(), edited.end(), track) == edited.end()) edited.push_back(loia::move(track));
    return {};
}
} // namespace api
} // namespace engrave
