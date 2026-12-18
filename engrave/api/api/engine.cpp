module;

#include <loia/macros/try.h>

module engrave;

import loia;
import engrave.base;
import engrave.draw;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.api.internal;
import engrave.api.internal.audio;

namespace engrave {
namespace {

const char *backend_name(Format format) {
    switch (format) {
        case Format::MSCZ: return "mscz";
        case Format::MSCX: return "mscx";
        case Format::MUSIC_XML: return "musicxml";
        case Format::MXL: return "mxl";
        case Format::MIDI: return "midi";
        case Format::GUITAR_PRO: return "gp";
        case Format::MNX: return "mnx";
    }
    return "";
}

bool uncompressed_xml(loia::Optional<Format> format) { return format == Format::MSCX || format == Format::MUSIC_XML; }

// The upstream template names carry an ordering prefix: "01-Treble_Clef".
loia::String template_id(loia::StrView mscx) {
    loia::StrView stem = fs::stem(mscx);
    const auto dash = stem.find('-');
    if (dash && *dash > 0 && loia::all_of(stem.begin(), stem.begin() + *dash, [](char c) { return c >= '0' && c <= '9'; }))
        stem.remove_prefix(*dash + 1);
    return loia::String(stem);
}

// The metadata half of upstream's MasterNotation::applyOptions for a score
// created from a template: the meta tags and the title frame's texts.
void apply_metadata(engrave::score::MasterScore &score, const CreateOptions &options) {
    using engrave::score::TextStyleType;

    struct Field {
        const char *tag;
        TextStyleType style;
        const loia::String &value;
    };

    const Field fields[] = {
        {"workTitle", TextStyleType::TITLE, options.title},
        {"subtitle", TextStyleType::SUBTITLE, options.subtitle},
        {"composer", TextStyleType::COMPOSER, options.composer},
        {"lyricist", TextStyleType::LYRICIST, options.lyricist},
    };
    for (const Field &field : fields) {
        if (field.value.empty()) continue;
        const loia::String text = engrave::base::text_ops::from_utf8(field.value);
        score.set_meta_tag(engrave::base::text_ops::from_utf8(field.tag), text);
        engrave::score::TextBase *item = score.get_text(field.style);
        if (!item) item = score.add_text(field.style);
        if (item) item->set_plain_text(text);
    }
}
} // namespace

struct Engine::Impl {
    loia::Arc<EngineState> state;
    loia::Optional<loia::Vec<TemplateInfo>> templates;
    const loia::Vec<TemplateInfo> &template_catalog();
    Result<loia::Box<Document>> finalize_document(loia::Box<engrave::score::MasterScore> master,
                                                  engrave::runtime::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics,
                                                  bool strict_ids);
    Result<loia::Box<Document>> open_input(loia::StrView bytes, const OpenOptions &options);
};

struct EngineAccess {
    static inline EngineState &state(const Engine &engine) noexcept { return *engine.impl_->state; }
};

extern "C++" {
EngineState &DocAccess::engine_state(const Engine &engine) noexcept { return EngineAccess::state(engine); }
} // extern "C++"

Engine::Engine(PrivateTag, loia::Box<Impl> impl) : impl_(loia::move(impl)) {}

Result<loia::Box<Engine>> Engine::create(const EngineOptions &options) {
    if (options.resources.empty()) return fail(ErrorCode::NOT_FOUND, "no engrave resources in '" + options.resources + "'");
    auto resources = fs::absolute(options.resources);
    if (!resources || !fs::is_regular_file(fs::join(*resources, "engraving/instruments/instruments.xml")))
        return fail(ErrorCode::NOT_FOUND, "no engrave resources in '" + options.resources + "'");
    for (const auto &font : options.fonts) {
        if (!fs::is_regular_file(font)) return fail(ErrorCode::NOT_FOUND, "no font file '" + font + "'");
    }
    if (options.audio_sample_rate < 8000 || options.audio_sample_rate > 192000)
        return fail(ErrorCode::INVALID_ARGUMENT,
                    loia::format("the audio sample rate must be between 8000 and 192000 Hz, not {}", options.audio_sample_rate));
    if (options.audio_threads < 0)
        return fail(ErrorCode::INVALID_ARGUMENT,
                    loia::format("the audio thread count must not be negative, not {}", options.audio_threads));
    for (const auto &soundfont : options.soundfonts) {
        if (!fs::is_regular_file(soundfont)) return fail(ErrorCode::NOT_FOUND, "no SoundFont file '" + soundfont + "'");
        const loia::StrView ext = fs::extension(soundfont);
        if (ext != ".sf2" && ext != ".sf3")
            return fail(ErrorCode::INVALID_ARGUMENT, "a SoundFont is an .sf2 or .sf3 file, not '" + soundfont + "'");
    }
    auto active = active_engine_mutex().lock();
    if (!active->expired()) return fail(ErrorCode::UNSUPPORTED, "an Engine or one of its Documents is still active");

    auto state = loia::make_arc<EngineState>();
    state->resources = *resources;
    if (options.cache_dir.empty()) {
        state->cache_dir = fs::temp_directory_path().value_or(loia::String{});
    } else {
        auto abs_cache = fs::absolute(options.cache_dir);
        if (!abs_cache) return fail(ErrorCode::INVALID_INPUT, loia::move(abs_cache.error().message));
        state->cache_dir = loia::move(*abs_cache);
    }
    for (const auto &soundfont : options.soundfonts) {
        auto abs_sf = fs::absolute(soundfont);
        if (!abs_sf) return fail(ErrorCode::INVALID_INPUT, loia::move(abs_sf.error().message));
        state->startup_soundfonts.push_back({*abs_sf, *abs_sf});
    }
    state->audio_sample_rate = options.audio_sample_rate;
    state->audio_threads = options.audio_threads;
    state->enable_incremental_layout = options.enable_incremental_layout;
    LOIA_TRY_LET(auto context, engrave::runtime::EngineContext::create(
                                   state->resources.view(), options.cache_dir.empty() ? loia::StrView{} : state->cache_dir.view()));
    state->context = loia::move(context);
    {
        auto &assets = (*state->context)->assets();
        for (auto &font : state->startup_soundfonts) {
            auto staged = assets.stage_sound_font(font.source, true, /*enforce_limits=*/false);
            if (!staged) return fail(ErrorCode::INVALID_INPUT, loia::move(staged.error()));
            font.path = loia::move(staged->path);
            font.managed = true;
            font.id = staged->id;
            font.content_id = staged->content_id;
            state->remember_asset(AssetKind::SOUNDFONT, font.content_id, font.source, font.path, staged->content_hash, true, true, font);
        }
        assets.publish_sound_fonts();
    }
    engrave::score::MScore::deterministic_ids = options.deterministic_ids;
    for (const auto &font : options.fonts) {
        auto abs_font = fs::absolute(font);
        if (!abs_font) return fail(ErrorCode::INVALID_INPUT, loia::move(abs_font.error().message));
        auto added = (*state->context)->assets().add_font(*abs_font);
        if (!added) return fail(ErrorCode::INVALID_INPUT, loia::move(added.error()));
        state->remember_asset(AssetKind::FONT, added->id, *abs_font, added->path, added->content_hash, true, true);
    }
    auto impl = loia::make_box<Impl>(state);
    auto engine = loia::make_box<Engine>(PrivateTag{}, loia::move(impl));
    *active = state;
    return engine;
}

Result<void> Engine::add_font(loia::StrView file) {
    impl_->state->check_thread();
    if (!fs::is_regular_file(file)) return fail(ErrorCode::NOT_FOUND, loia::format("no font file '{}'", file));
    auto abs_file = fs::absolute(file);
    if (!abs_file) return fail(ErrorCode::INVALID_INPUT, abs_file.error().message);
    // add_font updates the FontRegistry and bumps its revision, invalidating
    // cached FreeType/Cairo faces and glyph metrics before documents relayout.
    auto added = (*impl_->state->context)->assets().add_font(*abs_file);
    if (!added) return fail(ErrorCode::INVALID_INPUT, loia::move(added.error()));
    impl_->state->remember_asset(AssetKind::FONT, added->id, *abs_file, added->path, added->content_hash, false, true);
    ++impl_->state->font_generation;
    return {};
}

loia::Vec<RuntimeFontInfo> Engine::runtime_fonts() const {
    impl_->state->check_thread();
    const auto active = (*impl_->state->context)->assets().fonts();
    loia::Vec<RuntimeFontInfo> result;
    result.reserve(active.size());
    for (const auto &font : active) {
        result.push_back({font.id, font.family, font.bold, font.italic, font.path, font.content_hash});
    }
    return result;
}

Engine::~Engine() {
    impl_->state->check_thread();
    EngineState::release(loia::move(impl_->state));
}

loia::Vec<SoundFontInfo> Engine::soundfont_selection() const {
    impl_->state->check_thread();
    loia::Vec<SoundFontInfo> selection;
    for (const auto &font : impl_->state->soundfonts()) selection.push_back({font.source, font.path});
    return selection;
}

Capabilities Engine::capabilities() const {
    impl_->state->check_thread();
    return {
        .engine_version = loia::String(engrave::runtime::engine_version()),
        .import_formats = loia::Vec<Format>::of(Format::MSCZ, Format::MSCX, Format::MUSIC_XML, Format::MXL, Format::MIDI,
                                                Format::GUITAR_PRO, Format::MNX),
        .export_formats = loia::Vec<Format>::of(Format::MSCX, Format::MSCZ, Format::MUSIC_XML, Format::MXL, Format::MIDI),
        .render_formats = loia::Vec<RenderFormat>::of(RenderFormat::PDF, RenderFormat::PNG, RenderFormat::SVG),
        .audio_formats = loia::Vec<AudioFormat>::of(AudioFormat::WAV, AudioFormat::FLAC, AudioFormat::OPUS, AudioFormat::MP3),
        .soundfonts = impl_->state->soundfont_paths(),
        .audio_sample_rate = impl_->state->audio_sample_rate,
    };
}

static loia::Vec<TemplateInfo> read_templates(loia::StrView resources) {
    const loia::String root = fs::join(resources, "templates");
    auto text = fs::read_file_string(fs::join(root, "categories.json"));
    if (!text) return {};
    const auto parsed = loia::parse_json(*text);
    if (!parsed) return {};
    const auto *categories = parsed->try_array();
    if (!categories) return {};
    loia::Vec<TemplateInfo> result;
    for (const auto &category : *categories) {
        const auto *files_val = category.find("files");
        const auto *files = files_val ? files_val->try_array() : nullptr;
        const auto *title_val = category.find("title");
        const auto category_title = title_val ? title_val->try_str() : loia::Optional<loia::StrView>{};
        if (!files || !category_title) continue;
        for (const auto &entry : *files) {
            const auto file_rel = entry.try_str();
            if (!file_rel) continue;
            const loia::String mscx = fs::join(root, *file_rel);
            loia::String id = template_id(mscx);
            loia::String title = id;
            for (char &c : title) {
                if (c == '_') c = ' ';
            }
            result.push_back({loia::move(id), loia::move(title), loia::String(*category_title), mscx});
        }
    }
    return result;
}

const loia::Vec<TemplateInfo> &Engine::Impl::template_catalog() {
    if (!templates) templates = read_templates(state->resources);
    return *templates;
}

loia::Vec<TemplateInfo> Engine::templates() {
    impl_->state->check_thread();
    return impl_->template_catalog();
}

loia::Vec<InstrumentInfo> Engine::instruments() const {
    impl_->state->check_thread();
    loia::Vec<InstrumentInfo> result;
    loia::HashSet<loia::String> seen;
    for (const auto &group : engrave::score::instrument_catalog().groups) {
        for (const auto &entry_box : group->instrument_templates) {
            const auto *entry = entry_box.get();
            loia::String id = entry->id;
            if (!seen.insert(id).second) continue;

            InstrumentInfo info{
                .id = loia::move(id),
                .name = entry->track_name,
                .group_id = group->id,
                .staff_count = static_cast<int>(entry->staff_count),
                .transpose = {entry->transpose.diatonic, entry->transpose.chromatic},
                .uses_drumset = entry->use_drumset,
            };
            if (info.uses_drumset) {
                const auto instrument = engrave::score::Instrument::from_template(entry);
                const auto &kit = *instrument.drumset();
                for (int key = 0; key < engrave::score::drum_instruments; ++key) {
                    if (kit.is_valid(key)) info.drums.push_back({key, kit.line(key), kit.voice(key), kit.name(key)});
                }
            }
            result.push_back(loia::move(info));
        }
    }
    return result;
}

Result<loia::Box<Document>> Engine::open(loia::Span<const loia::u8> data, const OpenOptions &options) {
    impl_->state->check_thread();
    if (data.size() > max_input_bytes) return fail(ErrorCode::RESOURCE_LIMIT, loia::format("the input exceeds {} bytes", max_input_bytes));
    if (data.empty()) return fail(ErrorCode::INVALID_INPUT, "the input is empty");
    return impl_->open_input(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()), options);
}

Result<loia::Box<Document>> Engine::Impl::finalize_document(loia::Box<engrave::score::MasterScore> master,
                                                            engrave::runtime::ScoreAudioMixDefaults audio_defaults,
                                                            loia::Vec<Diagnostic> diagnostics, bool strict_ids) {
    if (master->is_corrupted_upon_loading())
        diagnostics.push_back({Severity::WARNING, "the score failed the engine's sanity check after loading"});
    auto repairs = id_repairs(*master);
    if (strict_ids && !repairs.empty()) {
        return fail(ErrorCode::INVALID_INPUT, "the score has malformed or duplicated element ids: " + repairs.front().message);
    }
    diagnostics.append_range(repairs.as_span());
    return DocumentState::make(state, loia::move(master), loia::move(audio_defaults), loia::move(diagnostics));
}

Result<loia::Box<Document>> Engine::Impl::open_input(loia::StrView bytes, const OpenOptions &options) {
    if (bytes.empty()) return fail(ErrorCode::INVALID_INPUT, "the input is empty");
    loia::Vec<Diagnostic> diagnostics;
    loia::Optional<Format> format = options.format ? options.format : sniff_format(bytes);
    if (!format) {
        format = format_from_extension(options.filename_hint);
        if (!format) return fail(ErrorCode::UNSUPPORTED_FORMAT, "the data matches no score format the engine reads");
        diagnostics.push_back({Severity::INFO, loia::format("the content was not recognised; reading it as {} because of its file name",
                                                            to_string(*format))});
    }
    if (bytes.size() > max_input_bytes && !uncompressed_xml(format))
        return fail(ErrorCode::RESOURCE_LIMIT, loia::format("the input exceeds {} bytes", max_input_bytes));
    loia::Vec<loia::String> consumed;
    auto loaded = engrave::runtime::load_native_score(**state->context, bytes, backend_name(*format), false, &consumed);
    if (!loaded) {
        if (loaded.error().code == ErrorCode::UNSUPPORTED) return loia::Unexpected(loia::move(loaded.error()));
        return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the data as {}: {}", to_string(*format), loaded.error().message));
    }
    // An MSCZ can carry the project's default mixer settings. Read them from the
    // input, before the DOM exists and before anything can rewrite the archive.
    engrave::runtime::ScoreAudioMixDefaults audio_defaults;
    if (*format == Format::MSCZ) audio_defaults = engrave::runtime::score_audio_mix_defaults(bytes);
    auto result = finalize_document(loia::move(*loaded), loia::move(audio_defaults), loia::move(diagnostics), options.strict_ids);
    if (result && *format == Format::MSCZ) DocAccess::impl(**result).capture_extras(bytes, consumed.as_span());
    return result;
}

Result<loia::Box<Document>> Engine::open(loia::StrView file, const OpenOptions &options) {
    impl_->state->check_thread();
    const loia::String display(file);
    auto st = fs::status(file);
    if (!st || !st->exists()) return fail(ErrorCode::NOT_FOUND, "no file '" + display + "'");
    if (!st->is_regular_file()) return fail(ErrorCode::INVALID_ARGUMENT, "'" + display + "' is not a file");
    auto size = fs::file_size(file);
    if (!size) return fail(ErrorCode::IO, "cannot read '" + display + "': " + size.error().message);
    OpenOptions effective = options;
    if (effective.filename_hint.empty()) effective.filename_hint = display;
    const auto format = effective.format ? effective.format : format_from_extension(effective.filename_hint);
    const auto limit = uncompressed_xml(format) ? max_uncompressed_file_bytes : max_input_bytes;
    if (*size > limit) return fail(ErrorCode::RESOURCE_LIMIT, loia::format("'{}' exceeds {} bytes", display, limit));

    auto data = fs::read_file_string(file, limit);
    if (!data) {
        if (data.error().code == fs::ErrorCode::FileTooLarge) {
            return fail(ErrorCode::RESOURCE_LIMIT, loia::format("'{}' exceeds {} bytes", display, limit));
        }
        return fail(ErrorCode::IO, "cannot read '" + display + "'");
    }
    // A renamed archive must be refused before format sniffing can inflate it.
    if (data->size() > max_input_bytes && !looks_like_xml(*data))
        return fail(ErrorCode::RESOURCE_LIMIT, loia::format("'{}' exceeds {} bytes", display, max_input_bytes));
    return impl_->open_input(*data, effective);
}

Result<loia::Box<Document>> Engine::create_document(const CreateOptions &options) {
    impl_->state->check_thread();
    if (options.parts.size() > max_document_parts)
        return fail(ErrorCode::INVALID_ARGUMENT, loia::format("parts may contain at most {} instruments", max_document_parts));
    if (options.measures && *options.measures > static_cast<loia::i32>(max_document_measures) - int(options.pickup.has_value()))
        return fail(ErrorCode::INVALID_ARGUMENT, loia::format("a document may have at most {} measures", max_document_measures));
    if (options.measures && *options.measures < 1) return fail(ErrorCode::INVALID_ARGUMENT, "a score needs at least one measure");
    const auto id = options.template_id.empty() && options.template_path.empty() && !options.parts.empty() ? loia::String("Treble_Clef") :
                                                                                                             options.template_id;
    if (id.empty() == options.template_path.empty())
        return fail(ErrorCode::INVALID_ARGUMENT, "set exactly one of template_id and template_path");
    loia::String mscx = options.template_path;
    if (!id.empty()) {
        const auto &all = impl_->template_catalog();
        const auto it = loia::find_if(all.begin(), all.end(), [&](const TemplateInfo &t) { return t.id == id; });
        if (it == all.end()) return fail(ErrorCode::NOT_FOUND, "no template '" + id + "'");
        mscx = it->path;
    }
    if (!fs::is_regular_file(mscx)) return fail(ErrorCode::NOT_FOUND, "no template file '" + mscx + "'");
    if (fs::extension(mscx) != ".mscx") return fail(ErrorCode::INVALID_ARGUMENT, "a template is an .mscx file, not '" + mscx + "'");

    auto abs_mscx = fs::absolute(mscx);
    if (!abs_mscx) return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the template '{}': {}", mscx, abs_mscx.error().message));

    const auto apply_opts = [&](engrave::score::MasterScore &master) { apply_metadata(master, options); };
    auto loaded = engrave::runtime::load_native_score_dir(**impl_->state->context, *abs_mscx,
                                                          loia::Optional<loia::FnRef<void(engrave::score::MasterScore &)>>(apply_opts));
    if (!loaded) {
        if (loaded.error().code == ErrorCode::UNSUPPORTED) return loia::Unexpected(loia::move(loaded.error()));
        return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the template '{}': {}", mscx, loaded.error().message));
    }
    auto document = impl_->finalize_document(loia::move(*loaded), {}, {}, false);
    if (!document) return document;
    auto &state = DocAccess::impl(**document);
    auto &master = *state.master;
    // The new score is still private. A failed setup discards it entirely.
    const auto apply = [&](const Batch &batch) -> Result<void> {
        if (batch.ops.empty()) return {};
        auto result = (*document)->edit(batch, EditOptions{.mode = EditMode::Prefix});
        if (!result) {
            auto err = loia::move(result.error());
            err.op_index.reset();
            err.applied_ops.clear();
            return loia::Unexpected(loia::move(err));
        }
        if (result->rejection) {
            auto err = loia::move(result->rejection->error);
            err.op_index.reset();
            err.applied_ops.clear();
            return loia::Unexpected(loia::move(err));
        }
        return {};
    };
    if (options.pickup && (options.pickup->num <= 0 || options.pickup->den <= 0)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "pickup must be a positive fraction");
    }
    Batch setup;
    if (!options.parts.empty()) {
        // Keep one part alive while replacing the template, leaving room for a full-sized orchestra.
        for (loia::usize i = 1; i < master.parts().size(); ++i) setup.ops.emplace_back(RemovePart{from_engine(master.parts()[i]->eid())});
        setup.ops.emplace_back(AddPart{options.parts.front()});
        if (!master.parts().empty()) setup.ops.emplace_back(RemovePart{from_engine(master.parts().front()->eid())});
        for (loia::usize i = 1; i < options.parts.size(); ++i) setup.ops.emplace_back(AddPart{options.parts[i]});
    }
    if (options.meter) {
        if (!master.first_measure()) return fail(ErrorCode::INVALID_ARGUMENT, "the template has no measures");
        const auto sig = master.first_measure()->timesig();
        if (sig.numerator64() != options.meter->num || sig.denominator64() != options.meter->den)
            setup.ops.emplace_back(SetTimeSig{MeasureIndex{0}, *options.meter});
    }
    if (options.key) setup.ops.emplace_back(SetKeySig{MeasureIndex{0}, *options.key});
    if (options.tempo) setup.ops.emplace_back(SetTempo{.at = RelativePosition{}, .bpm = options.tempo});
    if (auto result = apply(setup); !result) return loia::Unexpected(loia::move(result.error()));

    // A meter rewrite can change the number of bars.
    if (options.measures || options.pickup) {
        const auto count = static_cast<loia::i32>(master.nmeasures());
        const auto target_measures = (options.measures ? *options.measures : count) + (options.pickup ? 1 : 0);
        Batch resize;
        // Engine callers can request more than one edit batch when creating a private document.
        auto remaining = target_measures - count;
        while (remaining > max_batch_insertions) {
            Batch grow;
            grow.ops.emplace_back(InsertMeasures{.count = max_batch_insertions});
            if (auto result = apply(grow); !result) return loia::Unexpected(loia::move(result.error()));
            remaining -= max_batch_insertions;
        }
        if (remaining > 0) resize.ops.emplace_back(InsertMeasures{.count = remaining});
        if (target_measures < count) resize.ops.emplace_back(RemoveMeasures{MeasureIndex{target_measures}, MeasureIndex{count - 1}});
        if (options.pickup) resize.ops.emplace_back(SetPickup{.duration = *options.pickup, .measure = MeasureIndex{0}});
        if (auto result = apply(resize); !result) return loia::Unexpected(loia::move(result.error()));
    }
    if (!options.parts.empty() || options.measures || options.pickup) {
        Batch clear_breaks;
        loia::i32 idx = 0;
        for (const auto *bar : master.measures_view()) {
            if (bar->line_break()) clear_breaks.ops.emplace_back(SetLayoutBreak{MeasureIndex{idx}, "line", false});
            if (bar->page_break()) clear_breaks.ops.emplace_back(SetLayoutBreak{MeasureIndex{idx}, "page", false});
            if (bar->section_break()) clear_breaks.ops.emplace_back(SetLayoutBreak{MeasureIndex{idx}, "section", false});
            if (bar->no_break()) clear_breaks.ops.emplace_back(SetLayoutBreak{MeasureIndex{idx}, "nobreak", false});
            ++idx;
        }
        if (auto result = apply(clear_breaks); !result) return loia::Unexpected(loia::move(result.error()));
    }
    if (master.parts().size() > max_document_parts || master.nstaves() > max_document_staves || master.nmeasures() > max_document_measures)
        return fail(ErrorCode::INVALID_ARGUMENT, "template exceeds document part, staff or measure limits");
    state.revision = 1;
    return document;
}

} // namespace engrave
