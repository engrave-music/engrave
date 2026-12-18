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

loia::StrView soundfont_stem(loia::StrView value) {
    loia::StrView base = value;
    for (loia::usize i = value.size(); i > 0; --i) {
        if (value[i - 1] == '/' || value[i - 1] == '\\') {
            base = value.substr(i);
            break;
        }
    }
    if (base.size() > 4 && base[base.size() - 4] == '.') {
        const char s = loia::to_ascii_lower(base[base.size() - 3]);
        const char f = loia::to_ascii_lower(base[base.size() - 2]);
        const char d = base[base.size() - 1];
        if (s == 's' && f == 'f' && (d == '2' || d == '3')) {
            return base.substr(0, base.size() - 4);
        }
    }
    return base;
}

bool is_fluid_soundfont_in(loia::JsonRef in_obj) {
    return in_obj.is_object() && in_obj["resourceMeta"]["type"].str_or() == "fluid_soundfont";
}

loia::Json make_reverb_fx(loia::usize order) {
    auto reverb_meta = loia::Json::object();
    reverb_meta.try_object()->set("attributes", loia::Json::object());
    reverb_meta.try_object()->set("hasNativeEditorSupport", true);
    reverb_meta.try_object()->set("id", "Muse Reverb");
    reverb_meta.try_object()->set("type", "muse_plugin");
    reverb_meta.try_object()->set("vendor", "Muse");

    auto reverb_fx = loia::Json::object();
    reverb_fx.try_object()->set("active", true);
    reverb_fx.try_object()->set("chainOrder", order);
    reverb_fx.try_object()->set("resourceMeta", loia::move(reverb_meta));
    reverb_fx.try_object()->set("unitConfiguration", loia::Json::object());

    return reverb_fx;
}

void enable_aux_reverb(loia::Json &bus) {
    if (!bus.is_object()) bus = loia::Json::object();
    const auto unmute = [](loia::Json &object) {
        if (object["mute"].bool_or()) object.try_object()->set("mute", false);
        if (object["soloMuteState"]["mute"].bool_or()) object_field(object, "soloMuteState").try_object()->set("mute", false);
    };
    unmute(bus);
    auto &out = object_field(bus, "out");
    unmute(out);
    auto &chain = *object_field(out, "fxChain").try_object();
    loia::HashSet<loia::usize> occupied;
    for (auto &[key, fx] : chain) {
        if (fx["resourceMeta"]["id"].str_or() == "Muse Reverb") {
            fx.try_object()->set("active", true);
            return;
        }
        if (auto order = fx["chainOrder"].try_int<loia::usize>()) occupied.insert(*order);
    }
    for (loia::usize order = 0;; ++order) {
        auto key = loia::format("{}", order);
        if (chain.contains(key) || occupied.contains(order)) continue;
        chain.set(key, make_reverb_fx(order));
        return;
    }
}

loia::Json make_default_aux() {
    auto aux0_fx_chain = loia::Json::object();
    aux0_fx_chain.try_object()->set("0", make_reverb_fx(0));

    auto aux0_out = loia::Json::object();
    aux0_out.try_object()->set("balance", 0);
    aux0_out.try_object()->set("fxChain", loia::move(aux0_fx_chain));
    aux0_out.try_object()->set("volumeDb", 0);

    auto aux0 = loia::Json::object();
    aux0.try_object()->set("out", loia::move(aux0_out));

    auto aux1_out = loia::Json::object();
    aux1_out.try_object()->set("balance", 0);
    aux1_out.try_object()->set("fxChain", loia::Json::object());
    aux1_out.try_object()->set("volumeDb", 0);

    auto aux1 = loia::Json::object();
    aux1.try_object()->set("out", loia::move(aux1_out));

    auto aux = loia::Json::array();
    aux.try_array()->emplace_back(loia::move(aux0));
    aux.try_array()->emplace_back(loia::move(aux1));
    return aux;
}

void patch_aux_reverb_send(loia::Json &out, const DocumentMix &mix, const MixEdits &edits) {
    auto &sends_field = (*out.try_object())["auxSends"];
    if (!sends_field.is_array()) sends_field = loia::Json::array();
    auto &sends = *sends_field.try_array();
    const bool initialize = sends.empty() || !sends[0].is_object();
    if (sends.empty()) {
        sends.emplace_back(loia::Json::object());
    } else if (!sends[0].is_object()) {
        sends[0] = loia::Json::object();
    }
    if (initialize || edits.reverb) sends[0].try_object()->set("active", mix.reverb);
    if (initialize || edits.reverb_send) sends[0].try_object()->set("signalAmount", mix.reverb_send);
}

void patch_fluid_soundfont_in(loia::Json &row, loia::StrView soundfont, loia::StrView resolved_setup) {
    const loia::StrView stem = soundfont_stem(soundfont);
    loia::String playback_setup(resolved_setup);
    if (playback_setup.empty()) {
        if (const auto existing = row["in"]["resourceMeta"]["attributes"]["playbackSetupData"].try_str(); existing && !existing->empty()) {
            playback_setup = loia::String(*existing);
        } else {
            playback_setup = "last.last.last";
        }
    }

    loia::Json unit_config = loia::Json::object();
    if (is_fluid_soundfont_in(row["in"])) {
        if (auto *in_obj = (*row.try_object())["in"].try_object()) {
            if (in_obj->contains("unitConfiguration") && (*in_obj)["unitConfiguration"].is_object()) {
                unit_config = loia::move((*in_obj)["unitConfiguration"]);
            }
        }
    }

    auto attributes = loia::Json::object();
    attributes.try_object()->set("playbackSetupData", loia::move(playback_setup));
    attributes.try_object()->set("soundFontName", loia::String(stem));

    auto resource_meta = loia::Json::object();
    resource_meta.try_object()->set("attributes", loia::move(attributes));
    resource_meta.try_object()->set("hasNativeEditorSupport", false);
    resource_meta.try_object()->set("id", loia::String(stem));
    resource_meta.try_object()->set("type", "fluid_soundfont");
    resource_meta.try_object()->set("vendor", "Fluid");

    auto in_obj = loia::Json::object();
    in_obj.try_object()->set("resourceMeta", loia::move(resource_meta));
    in_obj.try_object()->set("unitConfiguration", loia::move(unit_config));
    row.try_object()->set("in", loia::move(in_obj));
}

loia::Optional<loia::String> patch_audio(const ArchiveExtra *original, const DocumentMix &mix, const MixEdits &edits,
                                         const engrave::score::Score &score, bool is_excerpt) {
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
    if (!settings["aux"].is_array() || settings["aux"].elements().empty()) {
        settings.try_object()->set("aux", make_default_aux());
    } else if (edits.reverb && mix.reverb) {
        enable_aux_reverb((*settings.try_object())["aux"].try_array()->front());
    }
    auto &array = (*settings.try_object())["tracks"];
    if (!array.is_array()) array = loia::Json::array();
    auto &tracks = *array.try_array();
    auto info = runtime::score_audio_track_info(&score);
    bool has_fluid_soundfont = false;
    for (loia::usize i = 0; i < info.size() && i < mix.tracks.size(); ++i) {
        const auto &id = info[i];
        const auto &track = mix.tracks[i];
        auto found = loia::find_if(tracks.begin(), tracks.end(), [&](const auto &row) {
            return row["partId"].str_or() == id.part_id && row["instrumentId"].str_or() == id.instrument_id;
        });
        auto &row = found == tracks.end() ? tracks.emplace_back(loia::Json::object()) : *found;
        row.try_object()->set("partId", id.part_id);
        row.try_object()->set("instrumentId", id.instrument_id);
        auto &out = object_field(row, "out");
        patch_levels(out, track.gain_db, track.pan);
        patch_aux_reverb_send(out, mix, edits);
        patch_switches(object_field(row, "soloMuteState"), track.mute, track.solo);
        const bool edited = loia::find(edits.soundfonts.begin(), edits.soundfonts.end(), track.track) != edits.soundfonts.end();
        const bool legacy = !row.contains("in") && !row["soundfont"].str_or().empty();
        if (!edited && !legacy) continue;
        if (track.soundfont && !track.soundfont->empty()) {
            has_fluid_soundfont = true;
            row.try_object()->set("soundfont", *track.soundfont);
            patch_fluid_soundfont_in(row, *track.soundfont, id.playback_setup_data);
        } else {
            if (is_fluid_soundfont_in(row["in"])) {
                if (auto *obj = row.try_object()) obj->erase("in");
            }
            if (is_excerpt) {
                // Preserve explicit reset-to-default on embedded excerpts so reload does not
                // re-inherit master's SoundFont override.
                row.try_object()->set("soundfont", "");
            } else if (auto *obj = row.try_object()) {
                obj->erase("soundfont");
            }
        }
    }
    if (has_fluid_soundfont) {
        const auto existing_profile = settings["activeSoundProfile"].try_str();
        if (!existing_profile || existing_profile->empty()) {
            settings.try_object()->set("activeSoundProfile", "MuseScore Basic");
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
        const auto entry = loia::find_if(mixes.begin(), mixes.end(), [&](const auto &item) { return item.score.excerpt == sel.excerpt; });
        const MixEdits empty;
        const auto json =
            patch_audio(original, *mix, entry == mixes.end() ? empty : entry->edits, **selected, path.starts_with("Excerpts/"));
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
