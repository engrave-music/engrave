#include <engrave/engine.h>

#include <exception>
#include <stdexcept>

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/atomic.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/sync.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/mnx.h"
#include "engrave/src/api/sniff.h"
#include "engrave/src/api/state.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "engrave/src/runtime/version.h"
#include "engrave/src/score/json.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/text.h"
#include "engraving/engravingproject.h"
#include "global/types/text_ops.h"
#include <engrave/fs.h>

namespace engrave {
namespace {
loia::Mutex<loia::Weak<EngineState>> s_active_engine;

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
void apply_metadata(mu::engraving::MasterScore *score, const CreateOptions &options) {
    using mu::engraving::TextStyleType;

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
    mu::engraving::ScoreLoad load;
    for (const Field &field : fields) {
        if (field.value.empty()) continue;
        const loia::String text = muse::text_ops::from_utf8(field.value);
        score->set_meta_tag(muse::text_ops::from_utf8(field.tag), text);
        mu::engraving::TextBase *item = score->get_text(field.style);
        if (!item) item = score->add_text(field.style);
        if (item) item->set_plain_text(text);
    }
    score->set_layout_all();
    mu::engraving::normalize_document(*score, {.mode = mu::engraving::NormalizeMode::LOAD});
    score->update();
}
} // namespace

Engine::Engine(PrivateTag, loia::Box<Impl> impl) : impl_(loia::move(impl)) {}

void EngineState::release(loia::Arc<EngineState> state) noexcept {
    // The weak slot expires before teardown starts. Keep startup excluded until
    // the final owner's reset finishes cleaning up process globals.
    const auto active = s_active_engine.lock();
    if (state.use_count() == 1)
        check(!state->audio_job_active.load(loia::MemoryOrder::Acquire), "Engine destroyed while a PreparedAudio is still active");
    { auto doomed = loia::move(state); }
}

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
    auto active = s_active_engine.lock();
    if (!active->expired()) return fail(ErrorCode::UNSUPPORTED, "an Engine or one of its Documents is still active");

    auto state = loia::make_arc<EngineState>();
    std::exception_ptr oom;
    try {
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
            state->soundfonts.push_back(loia::move(*abs_sf));
        }
        state->audio_sample_rate = options.audio_sample_rate;
        state->audio_threads = options.audio_threads;
        state->context = loia::make_box<music::EngineContext>(state->resources.view(),
                                                              options.cache_dir.empty() ? loia::StrView{} : state->cache_dir.view());
        mu::engraving::MScore::test_mode = options.deterministic_ids;
        for (const auto &font : options.fonts) {
            auto abs_font = fs::absolute(font);
            if (!abs_font) return fail(ErrorCode::INVALID_INPUT, loia::move(abs_font.error().message));
            if (auto added = (*state->context)->assets().add_font(*abs_font); !added)
                return fail(ErrorCode::INVALID_INPUT, loia::move(added.error()));
        }
    } catch (const std::bad_alloc &) {
        oom = std::current_exception();
    } catch (const std::exception &error) {
        return fail(ErrorCode::INVALID_INPUT, error.what());
    }
    if (oom) std::rethrow_exception(oom);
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
    // add_font publishes a new registry and replaces the font engine, discarding
    // its cached FreeType faces and glyph metrics before documents relayout.
    if (auto added = (*impl_->state->context)->assets().add_font(*abs_file); !added)
        return fail(ErrorCode::INVALID_INPUT, loia::move(added.error()));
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

Capabilities Engine::capabilities() const {
    impl_->state->check_thread();
    return {
        .engine_version = loia::String(music::engine_version()),
        .import_formats = loia::Vec<Format>::of(Format::MSCZ, Format::MSCX, Format::MUSIC_XML, Format::MXL, Format::MIDI,
                                                Format::GUITAR_PRO, Format::MNX),
        .export_formats = loia::Vec<Format>::of(Format::MSCX, Format::MSCZ, Format::MUSIC_XML, Format::MXL, Format::MIDI),
        .render_formats = loia::Vec<RenderFormat>::of(RenderFormat::PDF, RenderFormat::PNG, RenderFormat::SVG),
        .audio_formats = loia::Vec<AudioFormat>::of(AudioFormat::WAV, AudioFormat::FLAC, AudioFormat::OPUS, AudioFormat::MP3),
        .soundfonts = impl_->state->soundfonts,
        .audio_sample_rate = impl_->state->audio_sample_rate,
    };
}

loia::Vec<TemplateInfo> Engine::templates() const {
    impl_->state->check_thread();
    const loia::String root = fs::join(impl_->state->resources, "templates");
    auto text = fs::read_file_string(fs::join(root, "categories.json"));
    if (!text) return {};
    const auto parsed = music::parse_json_expected(*text);
    if (!parsed) {
        const loia::String formatted = loia::format_json_error(parsed.error(), *text);
        throw std::runtime_error(loia::format("templates/categories.json: {}", formatted).c_str());
    }
    const auto *categories = parsed->try_array();
    if (!categories) throw std::runtime_error("templates/categories.json: expected a JSON array");
    loia::Vec<TemplateInfo> result;
    for (const auto &category : *categories) {
        const auto *files = music::json_at(category, "files").try_array();
        if (!files) throw std::runtime_error("templates/categories.json: expected category files array");
        const loia::StrView category_title = music::json_as<loia::StrView>(music::json_at(category, "title"));
        for (const auto &entry : *files) {
            const loia::String mscx = fs::join(root, music::json_as<loia::StrView>(entry));
            loia::String id = template_id(mscx);
            loia::String title = id;
            for (char &c : title) {
                if (c == '_') c = ' ';
            }
            result.push_back({loia::move(id), loia::move(title), loia::String(category_title), mscx});
        }
    }
    return result;
}

loia::Vec<InstrumentInfo> Engine::instruments() const {
    impl_->state->check_thread();
    loia::Vec<InstrumentInfo> result;
    loia::HashSet<loia::String> seen;
    for (const auto *group : mu::engraving::instrument_catalog().groups) {
        for (const auto *entry : group->instrument_templates) {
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
                const auto instrument = mu::engraving::Instrument::from_template(entry);
                const auto &kit = *instrument.drumset();
                for (int key = 0; key < mu::engraving::drum_instruments; ++key) {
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
    loia::Optional<music::ScoreProject> project;
    std::exception_ptr oom;
    try {
        if (*format == Format::MNX) {
            auto opened = open_mnx(**state->context, bytes);
            if (!opened) return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the data as MNX: {}", opened.error()));
            project = loia::move(*opened);
        } else {
            auto loaded = music::load_native_score(**state->context, bytes, backend_name(*format));
            if (!loaded) {
                if (loaded.error().code == ErrorCode::UNSUPPORTED) return loia::Unexpected(loia::move(loaded.error()));
                return fail(ErrorCode::INVALID_INPUT,
                            loia::format("cannot read the data as {}: {}", to_string(*format), loaded.error().message));
            }
            project = loia::move(*loaded);
        }
    } catch (const std::bad_alloc &) {
        oom = std::current_exception();
    } catch (const std::exception &error) {
        return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the data as {}: {}", to_string(*format), error.what()));
    }
    if (oom) std::rethrow_exception(oom);
    // An MSCZ can carry the project's default mixer settings. Read them from the
    // input, before the DOM exists and before anything can rewrite the archive.
    music::ScoreAudioMixDefaults audio_defaults;
    if (*format == Format::MSCZ) audio_defaults = music::score_audio_mix_defaults(bytes);
    if ((*project)->is_corrupted_upon_loading())
        diagnostics.push_back({Severity::WARNING, "the score failed the engine's sanity check after loading"});
    auto repairs = id_repairs(*(*project)->master_score());
    if (options.strict_ids && !repairs.empty()) {
        return fail(ErrorCode::INVALID_INPUT, "the score has malformed or duplicated element ids: " + repairs.front().message);
    }
    diagnostics.append_range(repairs.as_span());
    return Document::Impl::make(state, loia::move(*project), loia::move(audio_defaults), loia::move(diagnostics));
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
    if (options.template_id.empty() == options.template_path.empty())
        return fail(ErrorCode::INVALID_ARGUMENT, "set exactly one of template_id and template_path");
    loia::String mscx = options.template_path;
    if (!options.template_id.empty()) {
        const auto all = templates();
        const auto it = loia::find_if(all.begin(), all.end(), [&](const TemplateInfo &t) { return t.id == options.template_id; });
        if (it == all.end()) return fail(ErrorCode::NOT_FOUND, "no template '" + options.template_id + "'");
        mscx = it->path;
    }
    if (!fs::is_regular_file(mscx)) return fail(ErrorCode::NOT_FOUND, "no template file '" + mscx + "'");
    if (fs::extension(mscx) != ".mscx") return fail(ErrorCode::INVALID_ARGUMENT, "a template is an .mscx file, not '" + mscx + "'");

    auto abs_mscx = fs::absolute(mscx);
    if (!abs_mscx) return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the template '{}': {}", mscx, abs_mscx.error().message));

    loia::Optional<music::ScoreProject> project;
    std::exception_ptr oom;
    try {
        auto loaded = music::load_native_score_dir(**impl_->state->context, *abs_mscx);
        if (!loaded) {
            if (loaded.error().code == ErrorCode::UNSUPPORTED) return loia::Unexpected(loia::move(loaded.error()));
            return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the template '{}': {}", mscx, loaded.error().message));
        }
        project = loia::move(*loaded);
    } catch (const std::bad_alloc &) {
        oom = std::current_exception();
    } catch (const std::exception &error) {
        return fail(ErrorCode::INVALID_INPUT, loia::format("cannot read the template '{}': {}", mscx, error.what()));
    }
    if (oom) std::rethrow_exception(oom);
    apply_metadata((*project)->master_score(), options);
    return Document::Impl::make(impl_->state, loia::move(*project), {}, {});
}

} // namespace engrave
