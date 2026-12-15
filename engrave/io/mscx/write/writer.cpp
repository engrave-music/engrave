module;
#include "engrave/base/macros/global.h"
#include "engrave_version.h"

module engrave.io.mscx;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :write_internal;

extern "C++" {
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::base;
using namespace engrave::score;
using namespace engrave::score::write;

Writer::Writer() {}

bool Writer::write_score(Score *score, engrave::base::io::IODevice *device, rw::WriteInOutData *inout) {

    XmlWriter xml(device);
    WriteContext ctx(score);
    if (inout) {
        ctx = inout->ctx;
    }
    if (ctx.transaction_snapshot()) {
        xml.set_indent(false);
        xml.set_round_trip_doubles(true);
    }

    xml.start_document();

    xml.start_element("museScore", {{"version", ctx.is_470() ? "4.70" : Constants::msc_version_str}});

    if (!MScore::test_mode) {
        xml.tag("programVersion", engrave::base::text_ops::from_ascii(MUSE_APP_VERSION));
        xml.tag("programRevision", engrave::base::text_ops::from_ascii(engrave_app_revision()));
    }

    write(score, xml, ctx, ctx.inline_style());

    xml.end_element();
    xml.flush();

    if (inout) {
        inout->ctx = ctx;
    }

    return !xml.has_error();
}

bool Writer::write_score_470(Score *score, engrave::base::io::IODevice *device, const Write470Plan &plan, bool inline_master_chord_list,
                             const rw::WriteInOutData *inout) {
    XmlWriter xml(device);
    WriteContext ctx(score);
    if (inout) {
        ctx = inout->ctx;
    }
    ctx.msc_version = 470;
    ctx.plan_470 = &plan;

    loia::BTreeMap<loia::String, loia::String> merged_metadata;
    if (!score->is_master()) {
        ctx.set_standalone(true);
        if (!ctx.metadata_override) {
            merged_metadata = score->master_score()->meta_tags();
            for (const auto &[key, value] : score->meta_tags()) {
                merged_metadata[key] = value;
            }
            ctx.metadata_override = &merged_metadata;
        }
    }

    if (ctx.transaction_snapshot()) {
        xml.set_indent(false);
        xml.set_round_trip_doubles(true);
    }

    xml.start_document();

    xml.start_element("museScore", {{"version", "4.70"}});

    if (!MScore::test_mode) {
        xml.tag("programVersion", engrave::base::text_ops::from_ascii(MUSE_APP_VERSION));
        xml.tag("programRevision", engrave::base::text_ops::from_ascii(engrave_app_revision()));
    }

    write(score, xml, ctx, inline_master_chord_list);

    xml.end_element();
    xml.flush();

    return !xml.has_error();
}

void Writer::write(Score *score, XmlWriter &xml, WriteContext &ctx) { write(score, xml, ctx, ctx.inline_style()); }

void Writer::write(Score *score, XmlWriter &xml, WriteContext &ctx, bool inline_chord_list) {
    LayoutReadBarrier barrier;
    if (ctx.transaction_snapshot()) {
        xml.set_indent(false);
        xml.set_round_trip_doubles(true);
    }

    const Write470ScorePlan *sp = ctx.is_470() ? &ctx.plan_470->scores.at(score) : nullptr;

    xml.start_element(score);

    TWrite::write_item_eid(score, xml);

    if (Excerpt *e = score->excerpt()) {
        if (!e->name().empty()) {
            xml.tag("name", e->name());
        }

        if (!ctx.standalone()) {
            if (sp) {
                for (const auto &[src, dst] : sp->legacy_excerpt_tracks) {
                    xml.tag("Tracklist", {{"sTrack", src}, {"dstTrack", dst}});
                }
            } else {
                const TracksMap &tracks = e->tracks_mapping();
                if (!(tracks.size() == e->nstaves() * ::engrave::score::voices) && !tracks.empty()) {
                    for (auto it = tracks.begin(); it != tracks.end(); ++it) {
                        xml.tag("Tracklist", {{"sTrack", it->first}, {"dstTrack", it->second}});
                    }
                }
            }

            if (e->initial_part_id().is_valid()) {
                xml.tag("initialPartId", e->initial_part_id().to_uint64());
            }
        }
    }

    if (score->is_layout_mode(LayoutMode::LINE)) {
        xml.tag("layoutMode", "line");
    }
    if (score->is_layout_mode(LayoutMode::SYSTEM)) {
        xml.tag("layoutMode", "system");
    }

    if (score->is_master() && !MScore::test_mode) {
        score->synthesizer_state_.write(xml);
    }

    if (score->page_number_offset()) {
        xml.tag("page-offset", score->page_number_offset());
    }
    xml.tag("Division", Constants::division);
    ctx.set_cur_track(engrave::base::nidx);

    if (sp) {
        const bool force_show_one = sp->features.force_names && score->visible_part_count() == 1;
        if (const auto *cl = score->chord_list(); inline_chord_list && cl && cl->has_470_content()) {
            const Score *embedded_excerpt = ctx.standalone() ? nullptr : score;
            auto write_chords = [embedded_excerpt, cl](XmlWriter &w) { cl->write_470(w, true, embedded_excerpt); };
            score->style().save_470(xml, sp->features, force_show_one, loia::FnRef<void(XmlWriter &)>(write_chords));
        } else {
            score->style().save_470(xml, sp->features, force_show_one);
        }
    } else if (ctx.inline_style()) {
        // A standalone file has no style file beside it. Its reader starts from the
        // current defaults, while an optimized style omits values that equal the
        // defaults of the score's defaultsVersion, so every value is written.
        score->style().save(xml, false);
    } else if (!score->is_master() || (MScore::test_mode && MScore::test_write_style_to_score)) {
        // The master's style is saved as its own archive entry; part scores still
        // embed theirs, as differences from the builtin style.
        score->style().save(xml, true);
    }

    xml.tag("showInvisible", score->show_invisible_);
    xml.tag("showUnprintable", score->show_unprintable_);
    xml.tag("showFrames", score->show_frames_);
    xml.tag("showMargins", score->show_pageborders_);
    xml.tag("markIrregularMeasures", score->mark_irregular_measures_, true);

    if (!score->show_sound_flags_) { // true by default
        xml.tag("showSoundFlags", score->show_sound_flags_);
    }

    if (score->is_open_) {
        xml.tag("open", score->is_open_);
    }

    for (const auto &t : ctx.metadata_override ? *ctx.metadata_override : score->meta_tags()) {
        // do not output "platform" and "creationDate" in test and save template mode
        if ((!MScore::test_mode && !MScore::save_template_mode) || (t.first != "platform" && t.first != "creationDate")) {
            xml.tag("metaTag", {{"name", engrave::base::text_ops::xml_escape(t.first)}}, t.second);
        }
    }

    if (score->score_order_ && (*score->score_order_)->is_valid()) {
        ScoreOrder order = **score->score_order_;
        order.update_instruments(score);
        order.write(xml);
    }

    staff_idx_t staff_start = 0;
    staff_idx_t staff_end = 0;
    MeasureBase *measure_start = nullptr;
    MeasureBase *measure_end = nullptr;

    if (ctx.should_write_range()) {
        const WriteRange &r = ctx.range().value();
        staff_start = r.start_staff_idx;
        staff_end = r.end_staff_idx;
        measure_start = r.start_measure;
        measure_end = r.end_measure;
    } else {
        staff_end = score->nstaves();
        measure_start = score->first();
    }

    if (!score->system_object_staves_.empty()) {
        const loia::Vec<Staff *> system_object_staves = score->system_object_staves();
        bool save_sys_obj_staves = false;
        for (const Staff *s : system_object_staves) {
            IF_ASSERT_FAILED(s->idx() != engrave::base::nidx) { continue; }
            save_sys_obj_staves = true;
            break;
        }

        if (save_sys_obj_staves) {
            xml.start_element("SystemObjects");
            for (const Staff *s : system_object_staves) {
                const staff_idx_t idx = s->idx();
                IF_ASSERT_FAILED(idx != engrave::base::nidx) { continue; }

                if (ctx.should_write_range()) {
                    if (idx < staff_start || idx >= staff_end) {
                        continue;
                    }
                }

                xml.tag("Instance", {{"staffId", idx + 1}});
            }
            xml.end_element();
        }
    }

    ctx.set_cur_track(0);

    auto should_write_part = [&ctx, score, staff_start, staff_end](const Part *part) {
        if (!ctx.should_write_range()) {
            return true;
        }

        const staff_idx_t first_staff_idx = score->staff_idx(part);
        const staff_idx_t last_staff_idx = first_staff_idx + part->nstaves() - 1;

        return (first_staff_idx >= staff_start && first_staff_idx < staff_end) ||
               (last_staff_idx >= staff_start && last_staff_idx < staff_end);
    };

    for (const Part *part : score->parts()) {
        if (xml.has_error()) return;
        if (should_write_part(part)) {
            TWrite::write(part, xml, ctx);
        }
    }

    ctx.set_cur_track(0);
    ctx.set_track_diff(-static_cast<int>(staff_start * ::engrave::score::voices));
    if (measure_start) {
        for (staff_idx_t staff_idx = staff_start; staff_idx < staff_end; ++staff_idx) {
            if (xml.has_error()) return;
            const Staff *st = score->staff(staff_idx);
            StaffWrite::write_staff(st, xml, ctx, measure_start, measure_end, staff_start, staff_idx);
        }
    }
    ctx.set_cur_track(engrave::base::nidx);

    if (!ctx.converts(Feature470Id::LEGACY_SPANNER_CONNECTORS)) {
        TWrite::write_score_spanners(score, xml, ctx);
    }

    // Test mode always embeds the parts: its reference files are single .mscx documents.
    // 4.70 embeds excerpts inline inside the master score for both MSCX and MSCZ.
    if ((ctx.converts(Feature470Id::LEGACY_INLINE_EXCERPTS) || ctx.inline_excerpts() || MScore::test_mode) && score->is_master() &&
        !ctx.should_write_range()) {
        for (const Excerpt *excerpt : static_cast<MasterScore *>(score)->excerpts()) {
            if (xml.has_error()) return;
            if (excerpt->excerpt_score() && excerpt->excerpt_score() != score) {
                write(excerpt->excerpt_score(), xml, ctx, /*inline_chord_list=*/true);
            }
        }
    }

    if (!ctx.omits(Feature470Id::PAGE_LOCK)) {
        TWrite::write_page_locks(score, xml);
    }
    TWrite::write_system_locks(score, xml);
    TWrite::write_system_dividers(score, xml, ctx);

    xml.end_element(); // score
}

void Writer::do_write_item(const EngravingItem *item, XmlWriter &xml) {
    WriteContext ctx(item->score(), /* clipboardMode = */ true);
    TWrite::write_item(item, xml, ctx);
}
} // extern "C++"
