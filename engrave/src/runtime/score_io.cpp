#include "score_io.h"

#include <memory>
#include <stdexcept>

#include <loia/algo.h>
#include <loia/fmt.h>
#include <loia/utility.h>

#include "engine_context.h"
#include "engrave/src/io/score_imports.h"
#include "engrave/src/render/score_render.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/src/score/score_metadata.h"
#include "engrave/src/score/score_positions.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/engravingproject.h"
#include "engraving/infrastructure/localfileinfoprovider.h"
#include "engraving/rw/inoutdata.h"
#include "engraving/rw/rwregister.h"
#include "global/io/buffer.h"
#include "global/io/writebudget.h"
#include "global/log.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/zipreader.h"
#include "global/serialization/zipwriter.h"
#include "importexport/midi/internal/midiexport/exportmidi.h"
#include "importexport/midi/internal/midiimport/importmidi.h"
#include "importexport/musicxml/internal/export/exportmusicxml.h"
#include "importexport/musicxml/internal/import/importmusicxml.h"
#include <engrave/engine.h>

namespace music {
using namespace muse;
using namespace mu;

namespace {

struct CaptureOutputBuffer final : io::Buffer {
    explicit CaptureOutputBuffer(ByteArray *data) : Buffer(data) {}

protected:
    bool resize_data(size_t size) override {
        if (io::active_write_budget && !io::active_write_budget->output_size(size)) return false;
        return Buffer::resize_data(size);
    }
};

void check(const Ret &result) {
    if (!result) throw std::runtime_error(result.to_string());
}

loia::String bytes(const ByteArray &data) { return loia::String(reinterpret_cast<const char *>(data.const_data()), data.size()); }

ByteArray byte_array(loia::StrView data) { return ByteArray(data.data(), data.size()); }

loia::Unexpected<engrave::Error> invalid_input(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, loia::move(message)});
}

loia::Unexpected<engrave::Error> load_error(const Ret &loaded) {
    if (loaded.code() == static_cast<int>(engraving::Err::FILE_TOO_OLD))
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::UNSUPPORTED, loia::String(loaded.to_string())});
    return invalid_input(loia::String(loaded.to_string()));
}

engrave::Result<void> check_zip(ZipReader &zip) {
    loia::u64 total = 0;
    const auto entries = zip.file_info_list();
    if (entries.empty() || entries.size() > 4096) return invalid_input("Invalid archive entry count");
    for (const auto &entry : entries) {
        if (entry.size > engrave::max_uncompressed_file_bytes || total + entry.size > 128 * 1024 * 1024)
            return invalid_input("Uncompressed archive exceeds size limit");
        total += entry.size;
    }
    if (zip.has_error()) return invalid_input("Invalid archive");
    return {};
}

void finish_load(engraving::EngravingProject &project) {
    auto *score = project.master_score();
    score->connect_ties();
    // 5.0 moved the post-load MIDI wiring out of EngravingProject::setupMasterScore
    // into the MSCX reader, so a score that did not
    // come from MSCX keeps an empty MasterScore::midiMapping(): every InstrChannel
    // still has channel() == -1 (dom/instrument.cpp:319) and
    // MasterScore::playbackChannel() indexes midiMapping_ with it
    // (dom/masterscore.h:185), i.e. reads 72*(channel()+1) bytes out of bounds.
    // Run the same three steps, in the same order, where every reader converges.
    for (auto *part : score->parts()) part->update_harmony_channels(false);
    score->rebuild_midi_mapping();
    score->update_channel();
    check(project.setup_master_score(true));
    // MusicXML import can call Part::setMidiProgram after the MIDI mapping was
    // built, leaving playback channels on the template program until an MSCZ
    // reload rebuilds them. Sync now so playback is stable across reloads.
    for (auto *part : score->parts()) {
        for (const auto &pair : part->instruments()) {
            for (auto *channel : pair.second->channel()) {
                if (auto *playback = score->playback_channel(channel)) {
                    playback->set_program(channel->program());
                    playback->set_bank(channel->bank());
                }
            }
        }
    }
    score->set_layout_all();
    engraving::normalize_document(*score, {.mode = engraving::NormalizeMode::LOAD});
    score->update();
    score->init_automation();
}
} // namespace

engrave::Result<ScoreProject> load_native_score(const EngineContext &context, loia::StrView input, loia::StrView format,
                                                bool transaction_snapshot) {
    const auto limit =
        format == "mscx" || format == "musicxml" || format == "xml" ? engrave::max_uncompressed_file_bytes : engrave::max_input_bytes;
    if (input.empty() || (!transaction_snapshot && input.size() > limit))
        return invalid_input(loia::format("Input must contain 1..{} bytes", limit));
    // Like NotationProject::doImport (project/internal/notationproject.cpp:304) and
    // importMusicXmlfromBuffer, the whole reading + setup phase is a load: layout
    // inside it runs outside a transaction and must not push undo commands or warn.
    engraving::ScoreLoad score_load;
    auto project = engraving::EngravingProject::create(context.engraving());
    project->set_file_info_provider(std::make_shared<engraving::LocalFileInfoProvider>("Untitled.mscz"));
    if (format == "mid" || format == "midi" || format == "kar") {
        if (mu::iex::midi::import_midi_from_buffer(project->master_score(), input) != engraving::Err::NO_ERROR)
            return invalid_input("MIDI import failed");
        finish_load(*project);
        return project;
    }
    ByteArray data = byte_array(input);
    if (format == "mxl" || format == "mscz") {
        io::Buffer buffer(&data);
        buffer.open(io::IODevice::READ_ONLY);
        ZipReader zip(&buffer);
        if (!transaction_snapshot) {
            auto valid = check_zip(zip);
            if (!valid) return loia::Unexpected(loia::move(valid.error()));
        }
        if (format == "mxl") {
            XmlStreamReader xml(zip.file_data("META-INF/container.xml"));
            std::string root;
            while (!xml.at_end()) {
                xml.read_next();
                if (root.empty() && xml.is_start_element() && xml.name() == "rootfile") {
                    root = xml.attribute("full-path").to_std_string();
                }
            }
            if (xml.error() != XmlStreamReader::NO_ERROR) return invalid_input("Malformed MXL container.xml");
            if (root.empty()) return invalid_input("MXL has no rootfile");
            data = zip.file_data(root);
            if (zip.has_error() || data.empty() || data.size() > 8 * 1024 * 1024)
                return invalid_input("MXL rootfile must contain 1..8388608 bytes");
        }
    }
    if (format == "mscz" || format == "mscx") {
        ByteArray archive;
        if (format == "mscx") {
            io::Buffer out(&archive);
            out.open(io::IODevice::WRITE_ONLY);
            ZipWriter zip(&out, ZipWriter::Compression::STORE);
            zip.add_file("score.mscx", data);
            zip.close();
            data = loia::move(archive);
        }
        io::Buffer buffer(&data);
        engraving::MscReader::Params params;
        params.device = &buffer;
        params.mode = engraving::MscIoMode::ZIP;
        engraving::MscReader reader(params);
        if (auto opened = reader.open(); !opened) return invalid_input(loia::String(opened.to_string()));
        if (!transaction_snapshot && !reader.image_file_names().empty())
            return invalid_input("Embedded score images are not yet supported by the native backend");
        engraving::rw::ReadInOutData inout;
        inout.transaction_snapshot = transaction_snapshot;
        const auto loaded = project->load_mscz(reader, &inout, false);
        if (!loaded) return load_error(loaded);
    } else if (format == "musicxml" || format == "xml" || format == "mxl") {
        XmlStreamReader scan(data);
        while (!scan.at_end()) {
            scan.read_next();
            if (scan.is_start_element() && scan.name() == "image")
                return invalid_input("Embedded score images are not yet supported by the native backend");
        }
        if (scan.error() != XmlStreamReader::NO_ERROR) return invalid_input("Malformed MusicXML");
        if (iex::musicxml::import_music_xmlfrom_buffer(project->master_score(), u"input.musicxml", data, context.music_xml()) !=
            engraving::Err::NO_ERROR)
            return invalid_input("MusicXML import failed");
    } else if (format == "gp" || format == "gp3" || format == "gp4" || format == "gp5" || format == "gp6" || format == "gp7" ||
               format == "gpx" || format == "gtp" || format == "ptb") {
        if (auto imported = import_guitarpro_score(project->master_score(), input); !imported)
            return loia::Unexpected(loia::move(imported.error()));
    } else
        return invalid_input("Unsupported score input format");
    finish_load(*project);
    return project;
}

engrave::Result<ScoreProject> load_native_score_dir(const EngineContext &context, loia::StrView mscx_path) {
    engraving::ScoreLoad score_load;
    auto project = engraving::EngravingProject::create(context.engraving());
    project->set_file_info_provider(std::make_shared<engraving::LocalFileInfoProvider>("Untitled.mscz"));
    engraving::MscReader::Params params;
    params.file_path = io::PathT(std::string(mscx_path.data(), mscx_path.size()));
    params.mode = engraving::MscIoMode::DIR;
    engraving::MscReader reader(params);
    if (auto opened = reader.open(); !opened) return invalid_input(loia::String(opened.to_string()));
    engraving::rw::ReadInOutData inout;
    if (auto loaded = project->load_mscz(reader, &inout, false); !loaded) return load_error(loaded);
    finish_load(*project);
    return project;
}

engrave::Result<engraving::MscMemoryArchive> capture_memory_snapshot(const ScoreProject &project) {
    engraving::MscMemoryArchive archive;
    engraving::MscWriter::Params params;
    params.main_file_name = u"score.mscx";
    params.mode = engraving::MscIoMode::MEMORY;
    params.memory = &archive;
    engraving::MscWriter writer(params);
    if (!writer.open()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::IO, "cannot open in-memory snapshot writer"});
    engraving::write::WriteContext write_ctx(project->master_score());
    write_ctx.set_transaction_snapshot(true);
    const bool ok = project->write_mscz(writer, &write_ctx);
    writer.close();
    if (!ok || writer.has_error() || archive.entries.empty())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::IO, "in-memory snapshot capture failed"});
    return archive;
}

engrave::Result<ScoreProject> load_memory_snapshot(const EngineContext &context, const engraving::MscMemoryArchive &archive) {
    engraving::ScoreLoad score_load;
    auto project = engraving::EngravingProject::create(context.engraving());
    project->set_file_info_provider(std::make_shared<engraving::LocalFileInfoProvider>("Untitled.mscz"));
    engraving::MscReader::Params params;
    params.main_file_name = u"score.mscx";
    params.mode = engraving::MscIoMode::MEMORY;
    params.memory = &archive;
    engraving::MscReader reader(params);
    if (auto opened = reader.open(); !opened) return invalid_input(loia::String(opened.to_string()));
    engraving::rw::ReadInOutData inout;
    inout.transaction_snapshot = true;
    if (auto loaded = project->load_mscz(reader, &inout, false); !loaded) return load_error(loaded);
    finish_load(*project);
    return project;
}

engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  int page) {
    ExportOptions options;
    options.page = page;
    return export_native_score(context, project, format, options);
}

engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  const ExportOptions &options) {
    // Audio formats are rendered by the worker's MuseScore engine; the
    // SoundFont parameter is retained for source compatibility.
    auto *score = options.transaction_snapshot ? project->master_score() : select_score(project->master_score(), options.excerpt_id);
    if (!options.transaction_snapshot && format != "mscx" && format != "mscz" && format != "midi" && format != "metadata") {
        score->ensure_layout();
    }
    if (format == "metadata") return music::dump_json(score_metadata(score));
    if (format == "measurePositions" || format == "segmentPositions")
        return music::dump_json(score_positions(score, format == "segmentPositions"));
    if (format == "svg" || format == "png" || format == "pdf") return render_score(context, score, format, options);

    ByteArray data;
    CaptureOutputBuffer buffer(&data);
    buffer.open(io::IODevice::WRITE_ONLY);
    bool success = false;
    if (format == "musicxml")
        success = iex::musicxml::save_xml(score, &buffer, context.music_xml());
    else if (format == "mxl")
        success = iex::musicxml::save_mxl(score, &buffer, context.music_xml());
    else if (format == "mscz" || format == "mscx") {
        if (format == "mscx" && options.standalone_score && options.excerpt_id == -1) {
            // An MSCX has no separate style file; embed the master's style in
            // the score itself, without changing the legacy archive writer.
            engraving::rw::WriteInOutData inout(score);
            inout.ctx.set_inline_style(true);
            inout.ctx.set_inline_excerpts(true);
            inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
            success = engraving::rw::RWRegister::writer()->write_score(score, &buffer, &inout);
        } else if (format == "mscx" && options.standalone_score && options.excerpt_id >= 0 && io::active_write_budget) {
            // The archive path serializes this same score XML, compresses it,
            // then inflates it again. Write that XML directly so its output
            // cap applies before the uncompressed result is allocated.
            auto effective_tags = project->master_score()->meta_tags();
            for (const auto &[key, value] : score->meta_tags()) effective_tags[key] = value;
            engraving::rw::WriteInOutData inout(score);
            inout.ctx.set_standalone(true);
            inout.ctx.set_inline_style(true);
            inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
            inout.ctx.metadata_override = &effective_tags;
            success = engraving::rw::RWRegister::writer()->write_score(score, &buffer, &inout);
        } else {
            engraving::MscWriter::Params params;
            params.device = &buffer;
            params.main_file_name = u"score.mscx";
            params.compress = options.compress;
            engraving::MscWriter writer(params);
            check(writer.open());
            if (options.excerpt_id == -1) {
                engraving::write::WriteContext write_ctx(project->master_score());
                write_ctx.set_transaction_snapshot(options.transaction_snapshot);
                success = project->write_mscz(writer, options.transaction_snapshot ? &write_ctx : nullptr);
            } else {
                // Excerpt archives use the export style and inherit master metadata unless the excerpt overrides it.
                auto effective_tags = project->master_score()->meta_tags();
                for (const auto &[key, value] : score->meta_tags()) effective_tags[key] = value;
                ByteArray style_data, score_data;
                io::Buffer style_buffer(&style_data), score_buffer(&score_data);
                style_buffer.open(io::IODevice::WRITE_ONLY);
                score_buffer.open(io::IODevice::WRITE_ONLY);
                score->style().write(&style_buffer, options.transaction_snapshot);
                engraving::rw::WriteInOutData inout(score);
                inout.ctx.set_standalone(options.standalone_score);
                // Only the score file of this archive is kept for an MSCX.
                inout.ctx.set_inline_style(format == "mscx" && options.standalone_score);
                inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
                inout.ctx.metadata_override = &effective_tags;
                success = engraving::rw::RWRegister::writer()->write_score(score, &score_buffer, &inout);
                writer.write_style_file(style_data);
                writer.write_score_file(score_data);
            }
            writer.close();
            success = success && !writer.has_error();
            if (format == "mscx" && success) {
                buffer.close();
                ByteArray mscz_data = loia::move(data);
                data = ByteArray();
                io::Buffer mscz_buf(&mscz_data);
                engraving::MscReader::Params rparams;
                rparams.device = &mscz_buf;
                rparams.mode = engraving::MscIoMode::ZIP;
                engraving::MscReader reader(rparams);
                check(reader.open());
                data = reader.read_score_file();
                reader.close();
                success = !data.empty();
            }
        }
    } else if (format == "midi") {
        // PlaybackScoreBuilder selects a repeat view. Keep that per-export choice
        // from changing subsequent semantic reads or audio requests.
        struct RestoreRepeats {
            engraving::MasterScore *master;
            bool expanded;

            ~RestoreRepeats() { master->set_expand_repeats(expanded); }
        } restore{score->master_score(), score->master_score()->expand_repeats()};

        iex::midi::ExportMidi writer(score, &context.articulation_profiles());
        success = writer.write(&buffer, options.midi_expand_repeats, options.midi_export_rpns);
    } else
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Unsupported export format"});
    buffer.close();
    if (!success || data.empty()) throw std::runtime_error("Score export failed");
    if (auto *budget = io::active_write_budget; options.transaction_snapshot && budget && budget->cancelled) {
        loia::String result;
        result.reserve(data.size());
        for (loia::usize offset = 0; offset < data.size();) {
            if (!budget->poll()) throw io::WriteBudgetStop{};
            const auto count = loia::min<loia::usize>(4096, data.size() - offset);
            result.append(data.const_char() + offset, count);
            offset += count;
        }
        return result;
    }
    return bytes(data);
}
} // namespace music
