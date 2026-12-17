module engrave.api.internal;

import loia;
import engrave;
import engrave.base;
import engrave.score.dom;
import engrave.api.internal.audio;

namespace engrave {
namespace {
loia::StrView excerpt_folder(loia::StrView path) {
    if (!path.starts_with("Excerpts/")) return {};
    const auto end = path.find('/', 9);
    return end ? path.substr(9, *end - 9) : loia::StrView{};
}

bool is_audio_settings(loia::StrView path) {
    const auto folder = excerpt_folder(path);
    return path == "audiosettings.json" || (!folder.empty() && path.substr(9 + folder.size()) == "/audiosettings.json");
}

loia::Json &object_field(loia::Json &object, loia::StrView key) {
    auto &field = (*object.try_object())[key];
    if (!field.is_object()) field = loia::Json::object();
    return field;
}

void patch_levels(loia::Json &output, double gain, double pan) {
    output.try_object()->set("volumeDb", gain);
    output.try_object()->set("balance", pan);
}

void patch_switches(loia::Json &output, bool mute, bool solo) {
    output.try_object()->set("mute", mute);
    output.try_object()->set("solo", solo);
}

loia::Optional<loia::String> patch_audio(const ArchiveExtra *original, const DocumentMix &mix, const engrave::score::Score &score,
                                         bool is_excerpt) {
    auto settings = loia::Json::object();
    if (original) {
        const auto &bytes = original->bytes;
        if (bytes.empty()) return loia::nullopt;
        auto parsed = loia::parse_json(loia::StrView(reinterpret_cast<const char *>(bytes.data()), bytes.size()), {.max_depth = 64});
        if (!parsed || !parsed->is_object()) return loia::nullopt;
        settings = loia::move(*parsed);
    }
    auto &master = object_field(settings, "master");
    patch_levels(master, mix.master.volume_db, mix.master.balance);
    patch_switches(master, mix.master.mute, mix.master.solo);
    settings.try_object()->set("reverb", mix.reverb);
    settings.try_object()->set("reverbSend", mix.reverb_send);
    auto &array = (*settings.try_object())["tracks"];
    if (!array.is_array()) array = loia::Json::array();
    auto &tracks = *array.try_array();
    auto info = runtime::score_audio_track_info(&score);
    for (loia::usize i = 0; i < info.size(); ++i) {
        const auto &id = info[i];
        const auto &track = mix.tracks[i];
        auto found = loia::find_if(tracks.begin(), tracks.end(), [&](const auto &row) {
            return row["partId"].str_or() == id.part_id && row["instrumentId"].str_or() == id.instrument_id;
        });
        auto &row = found == tracks.end() ? tracks.emplace_back(loia::Json::object()) : *found;
        row.try_object()->set("partId", id.part_id);
        row.try_object()->set("instrumentId", id.instrument_id);
        patch_levels(object_field(row, "out"), track.gain_db, track.pan);
        patch_switches(object_field(row, "soloMuteState"), track.mute, track.solo);
        if (track.soundfont && !track.soundfont->empty()) {
            row.try_object()->set("soundfont", *track.soundfont);
        } else if (is_excerpt) {
            // Preserve explicit reset-to-default on embedded excerpts so reload does not
            // re-inherit master's SoundFont override.
            row.try_object()->set("soundfont", "");
        } else if (auto *obj = row.try_object()) {
            obj->erase("soundfont");
        }
    }
    return loia::dump_json(settings);
}
} // namespace

void DocumentState::capture_extras(loia::StrView bytes, loia::Span<const loia::String> consumed) {
    engrave::base::io::ByteView buffer(bytes.as_bytes());
    if (!buffer.open(engrave::base::io::IODevice::READ_ONLY)) return;
    engrave::base::ZipReader zip(&buffer);
    loia::usize remaining = max_uncompressed_file_bytes;
    for (const auto &entry : zip.file_info_list()) {
        const auto &path = entry.file_path;
        if (!entry.is_file || path == "META-INF/container.xml" || loia::find(consumed.begin(), consumed.end(), path) != consumed.end())
            continue;
        if (entry.size > remaining) {
            diagnostics.push_back(
                {Severity::WARNING, loia::format("Skipped archive member '{}' because it exceeds the preservation budget.", path)});
            continue;
        }
        auto data = zip.file_data(path);
        if (zip.has_error() || data.size() != entry.size) {
            diagnostics.push_back({Severity::WARNING, loia::format("Could not read archive member '{}'.", path)});
            continue;
        }
        remaining -= data.size();
        ArchiveExtra extra{path, loia::move(data)};
        const auto folder = excerpt_folder(path);
        if (!folder.empty()) {
            for (const auto *excerpt : master->excerpts()) {
                if (!excerpt->has_file_name() || excerpt->file_name() != folder || !excerpt->excerpt_score()) continue;
                extra.excerpt = from_engine(excerpt->excerpt_score()->eid());
                if (is_audio_settings(path)) {
                    if (auto settings = runtime::read_mix_overrides(extra.bytes.as_span()))
                        audio_defaults.excerpts.emplace_back(*extra.excerpt, loia::move(*settings));
                }
                break;
            }
        }
        extras.push_back(loia::move(extra));
    }
}

bool DocumentState::write_extras(engrave::score::MscWriter &writer, ExportOutput &output, const ScoreSel &selection) const {
    using enum ArchiveAction;
    loia::Vec<loia::String> folders;
    for (const auto &path : writer.members()) {
        output.archive.push_back({path, REGENERATED});
        if (path.starts_with("Excerpts/") && path.ends_with(".mscx")) folders.emplace_back(excerpt_folder(path));
    }
    const auto drop = [&](const loia::String &path, ArchiveAction action, loia::String reason) {
        output.archive.push_back({path, action, reason});
        output.warnings.emplace_back("ARCHIVE_MEMBER_DROPPED", loia::move(reason), ExportWarningObject{"archive", path});
    };
    const auto write_audio = [&](const loia::String &path, const ScoreSel &sel, const ArchiveExtra *original) {
        auto mix = mix_for(sel, mixes.as_span());
        auto selected = select_score(*master, sel);
        if (!mix || !selected) return false;
        const auto json = patch_audio(original, *mix, **selected, path.starts_with("Excerpts/"));
        if (!json) {
            output.warnings.emplace_back("AUDIO_SETTINGS_UNPATCHED", "Invalid audio settings were preserved. Mix edits could not be saved.",
                                         ExportWarningObject{"archive", path});
            output.archive.push_back({path, PRESERVED});
            return writer.add_member(path, original->bytes.as_span());
        }
        output.archive.push_back({path, PATCHED});
        return writer.add_member(path, json->view().as_bytes());
    };
    if (selection.excerpt) {
        const auto original = loia::find_if(extras.begin(), extras.end(), [&](const auto &extra) {
            return extra.excerpt == selection.excerpt && is_audio_settings(extra.path);
        });
        if (!write_audio("audiosettings.json", selection, original == extras.end() ? nullptr : &*original)) return false;
        output.archive.push_back({"META-INF/container.xml", REGENERATED});
        return true;
    }
    for (const auto &extra : extras) {
        auto path = extra.path;
        if (path.starts_with("Thumbnails/") && revision != 1) {
            drop(path, DROPPED_STALE, "The thumbnail predates the current score.");
            continue;
        }
        if (path.starts_with("Excerpts/")) {
            auto index = extra.excerpt ? excerpt_id_of(*master, ScoreSel{extra.excerpt}).value_or(-1) : -1;
            if (index < 0 || static_cast<loia::usize>(index) >= folders.size()) {
                drop(path, DROPPED_ORPHAN, "The linked part no longer exists.");
                continue;
            }
            path = "Excerpts/" + folders[index] + path.substr(9 + excerpt_folder(path).size());
        }
        const bool audio = is_audio_settings(path);
        const auto edited = loia::any_of(mixes.begin(), mixes.end(), [&](const auto &m) { return m.score.excerpt == extra.excerpt; });
        if (audio && edited) {
            if (!write_audio(path, ScoreSel{extra.excerpt}, &extra)) return false;
            continue;
        }
        if (!writer.add_member(path, extra.bytes.as_span())) return false;
        output.archive.push_back({path, PRESERVED});
        if (revision != 1 && !audio && path != "viewsettings.json" && !path.ends_with("/viewsettings.json"))
            output.warnings.emplace_back("ARCHIVE_MEMBER_UNVERIFIED", "An opaque archive member may refer to the earlier score.",
                                         ExportWarningObject{"archive", path});
    }
    for (const auto &entry : mixes) {
        loia::String path = "audiosettings.json";
        if (entry.score.excerpt) {
            auto index = excerpt_id_of(*master, entry.score).value_or(-1);
            if (index < 0 || static_cast<loia::usize>(index) >= folders.size()) continue;
            path = "Excerpts/" + folders[index] + "/audiosettings.json";
        }
        auto files = writer.members();
        if (loia::find(files.begin(), files.end(), path) == files.end() && !write_audio(path, entry.score, nullptr)) return false;
    }
    output.archive.push_back({"META-INF/container.xml", REGENERATED});
    return true;
}
} // namespace engrave
