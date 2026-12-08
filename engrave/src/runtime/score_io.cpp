#include "score_io.h"

#include <loia/algo.h>
#include <loia/fmt.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/try.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engine_context.h"
#include "engrave/src/io/score_imports.h"
#include "engrave/src/render/score_render.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/src/score/score_metadata.h"
#include "engrave/src/score/score_positions.h"
#include "engraving/dom/chordlist.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/engravingerrors.h"
#include "engraving/engravingproject.h"
#include "engraving/rw/inoutdata.h"
#include "engraving/rw/write/write470diagnostics.h"
#include "engraving/rw/write/write470plan.h"
#include "engraving/rw/write/writer.h"
#include "engraving/rw/xmlwriter.h"
#include "engraving/style/style.h"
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
    explicit CaptureOutputBuffer(loia::Vec<loia::u8> *data, bool limit_output = true) : Buffer(data), limit_output_(limit_output) {}

protected:
    bool resize_data(loia::usize size) override {
        if (limit_output_ && io::active_write_budget && !io::active_write_budget->output_size(size)) return false;
        return Buffer::resize_data(size);
    }

private:
    bool limit_output_;
};

struct ChunkedWrite470Device final : io::IODevice {
    explicit ChunkedWrite470Device(io::IODevice &inner) : inner_(inner) {}

protected:
    bool do_open(OpenMode) override { return true; }

    loia::usize data_size() const override { return inner_.size(); }

    const loia::u8 *raw_data() const override { return nullptr; }

    bool resize_data(loia::usize) override { return true; }

    loia::usize write_data(const loia::u8 *data, loia::usize len) override {
        loia::usize written = 0;
        while (written < len) {
            if (engrave::testing::progress.stage != engrave::testing::Write470Progress::Stage::NONE) {
                ++engrave::testing::progress.units;
            }
            if (auto *budget = io::active_write_budget; budget && !budget->poll()) return written;
            const loia::usize chunk = loia::min<loia::usize>(4096, len - written);
            if (inner_.write(data + written, chunk) != chunk) return written;
            written += chunk;
        }
        return written;
    }

private:
    io::IODevice &inner_;
};

struct Write470SerializeScope {
    engrave::testing::Write470Progress saved = engrave::testing::progress;

    Write470SerializeScope() { engrave::testing::progress = {engrave::testing::Write470Progress::Stage::SERIALIZING}; }

    ~Write470SerializeScope() { engrave::testing::progress = saved; }
};

loia::Unexpected<engrave::Error> budget_error(const io::WriteBudget &budget) {
    if (budget.failure == io::WriteBudget::Failure::CANCELLED) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "score export cancelled"});
    }
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "score export byte limit exceeded"});
}

loia::Unexpected<engrave::Error> engine_failure(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, loia::move(message)});
}

loia::String bytes(loia::Span<const loia::u8> data) { return loia::String(reinterpret_cast<const char *>(data.data()), data.size()); }

loia::Vec<loia::u8> byte_vec(loia::StrView data) {
    const auto *ptr = reinterpret_cast<const loia::u8 *>(data.data());
    return loia::Vec<loia::u8>(ptr, ptr + data.size());
}

bool write_excerpt_score(engraving::Score *score, io::IODevice &device, const ExportOptions &options, bool inline_style) {
    auto effective_tags = score->master_score()->meta_tags();
    for (const auto &[key, value] : score->meta_tags()) effective_tags[key] = value;
    engraving::rw::WriteInOutData inout(score);
    inout.ctx.set_standalone(options.standalone_score);
    inout.ctx.set_inline_style(inline_style);
    inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
    inout.ctx.metadata_override = &effective_tags;
    return engraving::write::Writer().write_score(score, &device, &inout);
}

loia::Unexpected<engrave::Error> invalid_input(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, loia::move(message)});
}

loia::Unexpected<engrave::Error> load_error(const engraving::EngravingError &error) {
    if (error.code == engraving::Err::FILE_TOO_OLD) return loia::Unexpected(engrave::Error{engrave::ErrorCode::UNSUPPORTED, error.message});
    return invalid_input(error.message);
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

engrave::Result<void> finish_load(engraving::EngravingProject &project) {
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
    if (auto setup = project.setup_master_score(true); !setup) {
        return engine_failure(setup.error().message);
    }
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
    return {};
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
    project->set_file_path("Untitled.mscz");
    if (format == "mid" || format == "midi" || format == "kar") {
        if (mu::iex::midi::import_midi_from_buffer(project->master_score(), input) != engraving::Err::NO_ERROR)
            return invalid_input("MIDI import failed");
        LOIA_TRY_VOID(finish_load(*project));
        return project;
    }
    loia::Vec<loia::u8> data = byte_vec(input);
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
            loia::String root;
            while (!xml.at_end()) {
                xml.read_next();
                if (root.empty() && xml.is_start_element() && xml.name() == "rootfile") {
                    root = xml.attribute("full-path");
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
        loia::Vec<loia::u8> archive;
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
        if (auto opened = reader.open(); !opened) return invalid_input(opened.error().message);
        if (!transaction_snapshot && !reader.image_file_names().empty())
            return invalid_input("Embedded score images are not yet supported by the native backend");
        engraving::rw::ReadInOutData inout;
        inout.transaction_snapshot = transaction_snapshot;
        const auto loaded = project->load_mscz(reader, &inout, false);
        if (!loaded) return load_error(loaded.error());
    } else if (format == "musicxml" || format == "xml" || format == "mxl") {
        XmlStreamReader scan(data);
        while (!scan.at_end()) {
            scan.read_next();
            if (scan.is_start_element() && scan.name() == "image")
                return invalid_input("Embedded score images are not yet supported by the native backend");
        }
        if (scan.error() != XmlStreamReader::NO_ERROR) return invalid_input("Malformed MusicXML");
        if (iex::musicxml::import_music_xmlfrom_buffer(project->master_score(), "input.musicxml", data, context.music_xml()) !=
            engraving::Err::NO_ERROR)
            return invalid_input("MusicXML import failed");
    } else if (format == "gp" || format == "gp3" || format == "gp4" || format == "gp5" || format == "gp6" || format == "gp7" ||
               format == "gpx" || format == "gtp" || format == "ptb") {
        if (auto imported = import_guitarpro_score(project->master_score(), input); !imported)
            return loia::Unexpected(loia::move(imported.error()));
    } else
        return invalid_input("Unsupported score input format");
    LOIA_TRY_VOID(finish_load(*project));
    return project;
}

engrave::Result<ScoreProject> load_native_score_dir(const EngineContext &context, loia::StrView mscx_path) {
    engraving::ScoreLoad score_load;
    auto project = engraving::EngravingProject::create(context.engraving());
    project->set_file_path("Untitled.mscz");
    engraving::MscReader::Params params;
    params.file_path = loia::String(mscx_path);
    params.mode = engraving::MscIoMode::DIR;
    engraving::MscReader reader(params);
    if (auto opened = reader.open(); !opened) return invalid_input(opened.error().message);
    engraving::rw::ReadInOutData inout;
    if (auto loaded = project->load_mscz(reader, &inout, false); !loaded) return load_error(loaded.error());
    LOIA_TRY_VOID(finish_load(*project));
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
    mu::engraving::Score *score = project->master_score();
    if (!options.transaction_snapshot) {
        auto selected = select_score(project->master_score(), options.excerpt_id);
        if (!selected) return loia::Unexpected(loia::move(selected.error()));
        score = *selected;
    }
    if (!options.transaction_snapshot && format != "mscx" && format != "mscz" && format != "midi" && format != "metadata") {
        score->ensure_layout();
    }
    if (format == "metadata") return music::dump_json(score_metadata(score));
    if (format == "measurePositions" || format == "segmentPositions") {
        LOIA_TRY_LET(const auto pos, score_positions(score, format == "segmentPositions"));
        return music::dump_json(pos);
    }
    if (format == "svg" || format == "png" || format == "pdf") return render_score(context, score, format, options);

    loia::Vec<loia::u8> data;
    CaptureOutputBuffer buffer(&data);
    buffer.open(io::IODevice::WRITE_ONLY);
    bool success = false;
    if (format == "musicxml")
        success = iex::musicxml::save_xml(score, &buffer, context.music_xml());
    else if (format == "mxl")
        success = iex::musicxml::save_mxl(score, &buffer, context.music_xml());
    else if (format == "mscx") {
        if (options.excerpt_id == -1) {
            engraving::rw::WriteInOutData inout(score);
            inout.ctx.set_inline_style(options.standalone_score);
            inout.ctx.set_inline_excerpts(options.standalone_score);
            inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
            success = engraving::write::Writer().write_score(score, &buffer, &inout);
        } else {
            success = write_excerpt_score(score, buffer, options, options.standalone_score);
        }
    } else if (format == "mscz") {
        engraving::MscWriter::Params params;
        params.device = &buffer;
        params.main_file_name = "score.mscx";
        params.compress = options.compress;
        engraving::MscWriter writer(params);
        if (auto opened = writer.open(); !opened) {
            if (auto *budget = io::active_write_budget; budget && budget->failed()) return budget_error(*budget);
            return engine_failure(opened.error().message);
        }
        if (options.excerpt_id == -1) {
            engraving::write::WriteContext write_ctx(project->master_score());
            write_ctx.set_transaction_snapshot(options.transaction_snapshot);
            success = project->write_mscz(writer, options.transaction_snapshot ? &write_ctx : nullptr);
        } else {
            loia::Vec<loia::u8> style_data, score_data;
            io::Buffer style_buffer(&style_data), score_buffer(&score_data);
            style_buffer.open(io::IODevice::WRITE_ONLY);
            score_buffer.open(io::IODevice::WRITE_ONLY);
            const bool style_ok = score->style().write(&style_buffer, options.transaction_snapshot);
            const bool score_ok = style_ok && write_excerpt_score(score, score_buffer, options, false);
            if (!score_ok) {
                writer.set_error();
                success = false;
            } else {
                writer.write_style_file(style_data);
                writer.write_score_file(score_data);
                success = true;
            }
        }
        writer.close();
        success = success && !writer.has_error();
    } else if (format == "midi") {
        iex::midi::ExportMidi writer(score, &context.articulation_profiles());
        success = writer.write(&buffer, options.midi_expand_repeats, options.midi_export_rpns);
    } else
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Unsupported export format"});
    buffer.close();
    if (auto *budget = io::active_write_budget; budget && budget->failed()) return budget_error(*budget);
    if (!success || data.empty()) return engine_failure("Score export failed");
    if (auto *budget = io::active_write_budget; options.transaction_snapshot && budget && budget->cancelled) {
        loia::String result;
        result.reserve(data.size());
        for (loia::usize offset = 0; offset < data.size();) {
            if (!budget->poll()) return budget_error(*budget);
            const auto count = loia::min<loia::usize>(4096, data.size() - offset);
            result.append(reinterpret_cast<const char *>(data.data()) + offset, count);
            offset += count;
        }
        return result;
    }
    return bytes(data);
}

engrave::Result<engrave::ExportOutput> export_native_score_470(engraving::Score &selected, loia::StrView format) {
    const bool archive = format == "mscz";
    const auto style_validator = [](const engraving::Score &score, const engraving::write::Write470Features &features) {
        return engraving::validate_style_470(score, features);
    };
    const engraving::ChordList470Validator chord_validator{&selected, archive};
    auto plan = engraving::write::build_write470_plan(selected, engraving::write::Write470Validator(style_validator),
                                                      engraving::write::Write470Validator(chord_validator));
    auto *budget = io::active_write_budget;
    if (budget && budget->failed()) return budget_error(*budget);
    if (plan.refusal) {
        engrave::Error error{plan.refusal->code, loia::move(plan.refusal->message)};
        error.export_warnings = loia::move(plan.warnings);
        return loia::Unexpected(loia::move(error));
    }

    Write470SerializeScope serialize_scope;

    loia::Vec<loia::u8> xml_data;
    CaptureOutputBuffer xml_buffer(&xml_data, !archive);
    xml_buffer.open(io::IODevice::WRITE_ONLY);
    ChunkedWrite470Device xml_device(xml_buffer);
    xml_device.open(io::IODevice::WRITE_ONLY);
    const bool ok = engraving::write::Writer().write_score_470(&selected, &xml_device, plan, !archive);
    xml_device.close();
    xml_buffer.close();
    if (budget && budget->failed()) return budget_error(*budget);
    if (!ok) return engine_failure("could not write 4.70 score");

    loia::Vec<loia::u8> data;
    if (!archive) {
        if (budget && !budget->output_size(xml_data.size())) return budget_error(*budget);
        data = loia::move(xml_data);
    } else {
        CaptureOutputBuffer output(&data, true);
        output.open(io::IODevice::WRITE_ONLY);
        engraving::MscWriter::Params params;
        params.device = &output;
        params.main_file_name = "score.mscx";
        engraving::MscWriter msc_writer(params);
        if (!msc_writer.open()) {
            if (budget && budget->failed()) return budget_error(*budget);
            return engine_failure("could not open 4.70 archive writer");
        }
        msc_writer.write_score_file(xml_data);
        if (budget && budget->failed()) {
            msc_writer.set_error();
            return budget_error(*budget);
        }
        if (const auto *cl = selected.chord_list(); cl && cl->has_470_content()) {
            loia::Vec<loia::u8> chord_data;
            CaptureOutputBuffer chord_buffer(&chord_data, false);
            chord_buffer.open(io::IODevice::WRITE_ONLY);
            ChunkedWrite470Device chord_device(chord_buffer);
            chord_device.open(io::IODevice::WRITE_ONLY);
            {
                engraving::XmlWriter chord_xml(&chord_device);
                if (!cl->write_470(chord_xml, false)) {
                    msc_writer.set_error();
                    if (budget && budget->failed()) return budget_error(*budget);
                    return engine_failure("could not write 4.70 chord list");
                }
                chord_xml.flush();
                if (chord_xml.has_error()) {
                    msc_writer.set_error();
                    if (budget && budget->failed()) return budget_error(*budget);
                    return engine_failure("could not write 4.70 chord list");
                }
            }
            chord_device.close();
            chord_buffer.close();
            if (budget && budget->failed()) {
                msc_writer.set_error();
                return budget_error(*budget);
            }
            msc_writer.write_chord_list_file(chord_data);
        }
        msc_writer.close();
        if (budget && budget->failed()) return budget_error(*budget);
        if (msc_writer.has_error()) return engine_failure("could not write 4.70 archive");
        output.close();
    }
    return engrave::ExportOutput{loia::move(data), loia::move(plan.warnings)};
}
} // namespace music
