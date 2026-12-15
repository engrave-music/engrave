module;

#include <loia/macros/try.h>

module engrave.api.internal;

import loia;
import engrave.base;
import engrave;
import engrave.score.dom;
import engrave.score.editing;
import engrave.io.mscx;
import engrave.io.guitarpro;
import engrave.io.midi;
import engrave.io.mnx;
import engrave.io.musicxml;
import engrave.io.mnx.model;

using namespace engrave::base;

namespace engrave::runtime {

namespace {

struct CaptureOutputBuffer final : engrave::base::io::Buffer {
    explicit CaptureOutputBuffer(loia::Vec<loia::u8> *data, bool limit_output = true) : Buffer(data), limit_output_(limit_output) {}

protected:
    bool resize_data(loia::usize size) override {
        if (limit_output_ && engrave::base::io::active_write_budget && !engrave::base::io::active_write_budget->output_size(size))
            return false;
        return Buffer::resize_data(size);
    }

private:
    bool limit_output_;
};

struct ChunkedWrite470Device final : engrave::base::io::IODevice {
    explicit ChunkedWrite470Device(engrave::base::io::IODevice &inner) : inner_(inner) {}

protected:
    bool do_open(OpenMode) override { return true; }

    loia::usize data_size() const override { return inner_.size(); }

    const loia::u8 *raw_data() const override { return nullptr; }

    bool resize_data(loia::usize) override { return true; }

    loia::usize write_data(const loia::u8 *data, loia::usize len) override {
        loia::usize written = 0;
        while (written < len) {
            engrave::base::io::count_write_stage_unit();
            if (auto *budget = engrave::base::io::active_write_budget; budget && !budget->poll()) return written;
            const loia::usize chunk = loia::min<loia::usize>(4096, len - written);
            if (inner_.write(data + written, chunk) != chunk) return written;
            written += chunk;
        }
        return written;
    }

private:
    engrave::base::io::IODevice &inner_;
};

loia::Unexpected<engrave::Error> budget_error(const engrave::base::io::WriteBudget &budget) {
    if (budget.failure == engrave::base::io::WriteBudget::Failure::CANCELLED) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "score export cancelled"});
    }
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "score export byte limit exceeded"});
}

loia::Unexpected<engrave::Error> engine_failure(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, loia::move(message)});
}

// The writers report why they stopped through DiagScope<String>; keep that reason.
loia::Unexpected<engrave::Error> engine_failure(loia::StrView message, const loia::DiagScope<loia::String> &diag) {
    if (const auto *detail = diag.get_if()) return engine_failure(loia::format("{}: {}", message, *detail));
    return engine_failure(loia::String(message));
}

bool write_excerpt_score(engrave::score::Score *score, engrave::base::io::IODevice &device, const ScoreWriteOptions &options,
                         bool inline_style) {
    auto effective_tags = score->master_score()->meta_tags();
    for (const auto &[key, value] : score->meta_tags()) effective_tags[key] = value;
    engrave::score::rw::WriteInOutData inout(score);
    inout.ctx.set_standalone(options.standalone_score);
    inout.ctx.set_inline_style(inline_style);
    inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
    inout.ctx.metadata_override = &effective_tags;
    return engrave::score::write::Writer().write_score(score, &device, &inout);
}

loia::Unexpected<engrave::Error> invalid_input(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, loia::move(message)});
}

loia::Unexpected<engrave::Error> load_error(const engrave::score::EngravingError &error) {
    if (error.code == engrave::score::Err::FILE_TOO_OLD)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::UNSUPPORTED, error.message});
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

constexpr loia::usize max_guitarpro_import_bytes = 8 * 1024 * 1024;

engrave::Result<void> load_guitarpro_style(engrave::score::MasterScore *score) {
    const auto style = engrave::base::io::file_system()->read_file(":/engraving/styles/gp-style.mss");
    if (!style) {
        return engine_failure("Failed to load the Guitar Pro style");
    }
    engrave::base::io::ByteView style_view(loia::Span<const loia::u8>(style->data(), style->size()));
    if (!engrave::score::EditStyle::load_style(score, style_view)) {
        return engine_failure("Failed to load the Guitar Pro style");
    }
    return {};
}

engrave::Result<void> import_guitarpro_score(engrave::score::MasterScore *score, loia::StrView bytes) {
    if (!score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Guitar Pro import requires a score"});
    }
    if (bytes.empty() || bytes.size() > max_guitarpro_import_bytes) {
        return invalid_input("Input must contain 1..8388608 bytes");
    }

    engrave::base::io::ByteView buffer(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(bytes.data()), bytes.size()));

    loia::DiagScope<loia::String> diag;
    const engrave::score::Err err = engrave::io::guitarpro::import_gtp(score, &buffer, false);
    if (err != engrave::score::Err::NO_ERROR) {
        if (const auto *msg = diag.get_if()) {
            return invalid_input(loia::format("Guitar Pro import failed: {}", *msg));
        }
        return invalid_input(loia::format("Guitar Pro import failed with error {}", static_cast<int>(err)));
    }
    if (!score->first_measure() || score->parts().empty()) {
        return invalid_input("Guitar Pro import produced an empty score");
    }

    // GuitarProReader loads the same style after import. Linked tab staves are
    // deliberately not created; the no-linked-tab default is preserved.
    LOIA_TRY_VOID(load_guitarpro_style(score));
    return {};
}

} // namespace

engrave::Result<loia::Box<engrave::score::MasterScore>> load_native_score(const EngineContext &context, loia::StrView input,
                                                                          loia::StrView format, bool transaction_snapshot,
                                                                          loia::Vec<loia::String> *consumed) {
    const auto limit =
        format == "mscx" || format == "musicxml" || format == "xml" ? engrave::max_uncompressed_file_bytes : engrave::max_input_bytes;
    if (input.empty() || (!transaction_snapshot && input.size() > limit))
        return invalid_input(loia::format("Input must contain 1..{} bytes", limit));
    if (format == "mnx") {
        // MuseScore cannot target grace notes or voices with ottavas.
        const engrave::io::mnx::model::IndexOptions options{.ottavas_respect_grace_targets = false, .ottavas_respect_voice_targets = false};
        const auto doc = engrave::io::mnx::model::load_document(input, options);
        if (!doc) return invalid_input(loia::String(doc.error().message));
        if (doc->root().global.measures.empty() || doc->root().parts.empty()) return invalid_input("the score has no measures or no parts");
        auto master = loia::make_box<engrave::score::MasterScore>(context.engraving());
        master->set_file_path("Untitled.mnx");
        {
            engrave::io::mnx::MnxImporter importer(master.get(), *doc);
            // A failed import leaves a partly built score; the unpublished score is dropped here.
            if (auto imported = importer.import_mnx(); !imported) return invalid_input(loia::move(imported.error()));
        }
        master->finish_load();
        return master;
    }
    auto master = loia::make_box<engrave::score::MasterScore>(context.engraving());
    master->set_file_path("Untitled.mscz");
    if (format == "mid" || format == "midi" || format == "kar") {
        if (engrave::io::midi::import_midi_from_buffer(master.get(), input) != engrave::score::Err::NO_ERROR)
            return invalid_input("MIDI import failed");
        master->finish_load();
        return master;
    }
    loia::Vec<loia::u8> mxl_root;
    if (format == "mxl" || format == "mscz") {
        engrave::base::io::ByteView buffer(input.as_bytes());
        buffer.open(engrave::base::io::IODevice::READ_ONLY);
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
            mxl_root = zip.file_data(root);
            if (zip.has_error() || mxl_root.empty() || mxl_root.size() > 8 * 1024 * 1024)
                return invalid_input("MXL rootfile must contain 1..8388608 bytes");
        }
    }
    if (format == "mscx") {
        engrave::score::rw::ReadInOutData inout;
        inout.transaction_snapshot = transaction_snapshot;
        auto loaded = engrave::score::MscLoader().load_mscx(master.get(), input.as_bytes(), &inout);
        if (!loaded) return load_error(loaded.error());
    } else if (format == "mscz") {
        engrave::base::io::ByteView buffer(input.as_bytes());
        engrave::score::MscReader::Params params;
        params.device = &buffer;
        params.mode = engrave::score::MscIoMode::ZIP;
        params.consumed = consumed;
        engrave::score::MscReader reader(params);
        if (auto opened = reader.open(); !opened) return invalid_input(opened.error().message);
        if (!transaction_snapshot && !reader.image_file_names().empty())
            return invalid_input("Embedded score images are not yet supported by the native backend");
        engrave::score::rw::ReadInOutData inout;
        inout.transaction_snapshot = transaction_snapshot;
        const auto loaded = engrave::score::MscLoader().load_mscz(master.get(), reader, &inout, false);
        if (!loaded) return load_error(loaded.error());
    } else if (format == "musicxml" || format == "xml" || format == "mxl") {
        XmlStreamReader scan(format == "mxl" ? loia::Span<const loia::u8>(mxl_root) : input.as_bytes());
        while (!scan.at_end()) {
            scan.read_next();
            if (scan.is_start_element() && scan.name() == "image")
                return invalid_input("Embedded score images are not yet supported by the native backend");
        }
        if (scan.error() != XmlStreamReader::NO_ERROR) return invalid_input("Malformed MusicXML");
        loia::DiagScope<loia::String> diag;
        // The passes traverse the document scan parsed.
        if (engrave::io::musicxml::import_music_xml_document(master.get(), "input.musicxml", scan, context.music_xml()) !=
            engrave::score::Err::NO_ERROR) {
            if (const auto *detail = diag.get_if()) return invalid_input(loia::format("MusicXML import failed: {}", *detail));
            return invalid_input("MusicXML import failed");
        }
    } else if (format == "gp" || format == "gp3" || format == "gp4" || format == "gp5" || format == "gp6" || format == "gp7" ||
               format == "gpx" || format == "gtp" || format == "ptb") {
        if (auto imported = import_guitarpro_score(master.get(), input); !imported) return loia::Unexpected(loia::move(imported.error()));
    } else
        return invalid_input("Unsupported score input format");
    master->finish_load();
    return master;
}

engrave::Result<loia::Box<engrave::score::MasterScore>>
load_native_score_dir(const EngineContext &context, loia::StrView mscx_path,
                      loia::Optional<loia::FnRef<void(engrave::score::MasterScore &)>> before_finish) {
    auto master = loia::make_box<engrave::score::MasterScore>(context.engraving());
    master->set_file_path("Untitled.mscz");
    engrave::score::MscReader::Params params;
    params.file_path = loia::String(mscx_path);
    params.mode = engrave::score::MscIoMode::DIR;
    engrave::score::MscReader reader(params);
    if (auto opened = reader.open(); !opened) return invalid_input(opened.error().message);
    engrave::score::rw::ReadInOutData inout;
    if (auto loaded = engrave::score::MscLoader().load_mscz(master.get(), reader, &inout, false); !loaded)
        return load_error(loaded.error());
    if (before_finish) (*before_finish)(*master);
    master->finish_load();
    return master;
}

engrave::Result<loia::Vec<loia::u8>> export_native_score(const EngineContext &context, engrave::score::MasterScore &master,
                                                         engrave::Format format, const ScoreWriteOptions &options) {
    using engrave::Format;
    engrave::score::Score *score = &master;
    if (!options.transaction_snapshot) {
        auto selected = select_score(&master, options.excerpt_id);
        if (!selected) return loia::Unexpected(loia::move(selected.error()));
        score = *selected;
    }
    if (!options.transaction_snapshot && (format == Format::MUSIC_XML || format == Format::MXL)) score->ensure_layout();

    loia::DiagScope<loia::String> diag;
    loia::Vec<loia::u8> data;
    CaptureOutputBuffer buffer(&data);
    buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
    bool success = false;
    if (format == Format::MUSIC_XML)
        success = engrave::io::musicxml::save_xml(score, &buffer, context.music_xml());
    else if (format == Format::MXL)
        success = engrave::io::musicxml::save_mxl(score, &buffer, context.music_xml());
    else if (format == Format::MSCX) {
        if (options.excerpt_id == -1) {
            engrave::score::rw::WriteInOutData inout(score);
            inout.ctx.set_inline_style(options.standalone_score);
            inout.ctx.set_inline_excerpts(options.standalone_score);
            inout.ctx.set_transaction_snapshot(options.transaction_snapshot);
            success = engrave::score::write::Writer().write_score(score, &buffer, &inout);
        } else {
            success = write_excerpt_score(score, buffer, options, options.standalone_score);
        }
    } else if (format == Format::MSCZ) {
        engrave::score::MscWriter::Params params;
        params.device = &buffer;
        params.main_file_name = "score.mscx";
        params.compress = options.compress;
        engrave::score::MscWriter writer(params);
        if (auto opened = writer.open(); !opened) {
            if (auto *budget = engrave::base::io::active_write_budget; budget && budget->failed()) return budget_error(*budget);
            return engine_failure(opened.error().message, diag);
        }
        if (options.excerpt_id == -1) {
            engrave::score::write::WriteContext write_ctx(&master);
            write_ctx.set_transaction_snapshot(options.transaction_snapshot);
            success = engrave::score::MscSaver().write_mscz(&master, writer, options.transaction_snapshot ? &write_ctx : nullptr);
            if (success && options.archive) success = (*options.archive)(writer);
        } else {
            loia::Vec<loia::u8> style_data, score_data;
            engrave::base::io::Buffer style_buffer(&style_data), score_buffer(&score_data);
            style_buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
            score_buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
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
    } else if (format == Format::MIDI) {
        engrave::io::midi::ExportMidi writer(score, &context.articulation_profiles());
        success = writer.write(&buffer, options.midi_expand_repeats, options.midi_export_rpns);
    } else
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Unsupported export format"});
    buffer.close();
    if (auto *budget = engrave::base::io::active_write_budget; budget && budget->failed()) return budget_error(*budget);
    if (!success || data.empty()) return engine_failure("Score export failed", diag);
    return data;
}

engrave::Result<loia::Vec<loia::u8>> export_native_score_470(engrave::score::Score &selected, engrave::Format format, bool fail_on_loss,
                                                             const ScoreWriteOptions &options,
                                                             loia::Vec<engrave::ExportWarning> &warnings) {
    const bool archive = format == engrave::Format::MSCZ;
    const auto style_validator = [](const engrave::score::Score &score, const engrave::score::write::Write470Features &features) {
        return engrave::score::validate_style_470(score, features);
    };
    const engrave::score::ChordList470Validator chord_validator{&selected, archive};
    auto plan = engrave::score::write::build_write470_plan(selected, engrave::score::write::Write470Validator(style_validator),
                                                           engrave::score::write::Write470Validator(chord_validator));
    auto *budget = engrave::base::io::active_write_budget;
    if (budget && budget->failed()) return budget_error(*budget);
    if (plan.refusal) {
        engrave::Error error{plan.refusal->code, loia::move(plan.refusal->message)};
        error.export_warnings = loia::move(plan.warnings);
        return loia::Unexpected(loia::move(error));
    }
    if (fail_on_loss && !plan.warnings.empty()) {
        engrave::Error error{.code = engrave::ErrorCode::UNSUPPORTED,
                             .message = "export refused because it would lose score data",
                             .reason = Reason::EXPORT_LOSSY_REFUSED};
        error.export_warnings = loia::move(plan.warnings);
        return loia::Unexpected(loia::move(error));
    }

    engrave::base::io::WriteStageScope serialize_scope(engrave::base::io::WriteBudget::Stage::SERIALIZING);
    loia::DiagScope<loia::String> diag;

    loia::Vec<loia::u8> xml_data;
    CaptureOutputBuffer xml_buffer(&xml_data, !archive);
    xml_buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
    ChunkedWrite470Device xml_device(xml_buffer);
    xml_device.open(engrave::base::io::IODevice::WRITE_ONLY);
    const bool ok = engrave::score::write::Writer().write_score_470(&selected, &xml_device, plan, !archive);
    xml_device.close();
    xml_buffer.close();
    if (budget && budget->failed()) return budget_error(*budget);
    if (!ok) return engine_failure("could not write 4.70 score", diag);

    loia::Vec<loia::u8> data;
    if (!archive) {
        if (budget && !budget->output_size(xml_data.size())) return budget_error(*budget);
        data = loia::move(xml_data);
    } else {
        CaptureOutputBuffer output(&data, true);
        output.open(engrave::base::io::IODevice::WRITE_ONLY);
        engrave::score::MscWriter::Params params;
        params.device = &output;
        params.main_file_name = "score.mscx";
        engrave::score::MscWriter msc_writer(params);
        if (!msc_writer.open()) {
            if (budget && budget->failed()) return budget_error(*budget);
            return engine_failure("could not open 4.70 archive writer", diag);
        }
        msc_writer.write_score_file(xml_data);
        if (budget && budget->failed()) {
            msc_writer.set_error();
            return budget_error(*budget);
        }
        if (const auto *cl = selected.chord_list(); cl && cl->has_470_content()) {
            loia::Vec<loia::u8> chord_data;
            CaptureOutputBuffer chord_buffer(&chord_data, false);
            chord_buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
            ChunkedWrite470Device chord_device(chord_buffer);
            chord_device.open(engrave::base::io::IODevice::WRITE_ONLY);
            {
                engrave::score::XmlWriter chord_xml(&chord_device);
                if (!cl->write_470(chord_xml, false)) {
                    msc_writer.set_error();
                    if (budget && budget->failed()) return budget_error(*budget);
                    return engine_failure("could not write 4.70 chord list", diag);
                }
                chord_xml.flush();
                if (chord_xml.has_error()) {
                    msc_writer.set_error();
                    if (budget && budget->failed()) return budget_error(*budget);
                    return engine_failure("could not write 4.70 chord list", diag);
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
        if (options.archive && !(*options.archive)(msc_writer)) msc_writer.set_error();
        msc_writer.close();
        if (budget && budget->failed()) return budget_error(*budget);
        if (msc_writer.has_error()) return engine_failure("could not write 4.70 archive", diag);
        output.close();
    }
    warnings.append_range(plan.warnings.as_span());
    return data;
}
} // namespace engrave::runtime
