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
#include "engravingproject.h"

#include "dom/masterscore.h"
#include "dom/part.h"
#include "engraving/rendering/paddingtable.h"
#include "log.h"
#include "rw/inoutdata.h"
#include "rw/mscloader.h"
#include "rw/mscsaver.h"
#include "style/defaultstyle.h"

using namespace muse;
using namespace mu;
using namespace mu::engraving;

std::shared_ptr<EngravingProject> EngravingProject::create(const EngravingServices &services) {
    std::shared_ptr<EngravingProject> p = std::shared_ptr<EngravingProject>(new EngravingProject(services));
    p->init(DefaultStyle::default_style());
    return p;
}

std::shared_ptr<EngravingProject> EngravingProject::create(const MStyle &style, const EngravingServices &services) {
    std::shared_ptr<EngravingProject> p = std::shared_ptr<EngravingProject>(new EngravingProject(services));
    p->init(style);
    return p;
}

EngravingProject::EngravingProject(const EngravingServices &services) : services_(services) {}

EngravingProject::~EngravingProject() { delete master_score_; }

void EngravingProject::init(const MStyle &style) { master_score_ = new MasterScore(services_, style, weak_from_this()); }

const loia::String &EngravingProject::file_path() const { return master_score_->file_path(); }

void EngravingProject::set_file_path(loia::StrView path) { master_score_->set_file_path(path); }

loia::String EngravingProject::app_version() const { return master_score_->mscore_version(); }

int EngravingProject::msc_version() const { return master_score_->msc_version(); }

bool EngravingProject::read_only() const { return master_score_->read_only(); }

void EngravingProject::set_master_score(MasterScore *score) { master_score_ = score; }

EngravingResult<void> EngravingProject::setup_master_score(bool force_mode) {

    master_score_->update_padding_tables();
    for (Score *s : master_score_->score_list()) {
        s->update_padding_tables();
    }

    master_score_->set_layout_all();
    master_score_->update_repeat_list(false);
    master_score_->update();
    master_score_->init_automation();

    EngravingResult<void> ret = check_corrupted();
    is_corrupted_upon_loading_ = !ret;

    return force_mode ? EngravingResult<void>{} : ret;
}

MasterScore *EngravingProject::master_score() const { return master_score_; }

EngravingResult<void> EngravingProject::load_mscz(const MscReader &msc, rw::ReadInOutData *data, bool ignore_version_error) {

    master_score_->cmd_state().clear_error();

    MscLoader loader;
    return loader.load_mscz(master_score_, msc, data, ignore_version_error);
}

bool EngravingProject::write_mscz(MscWriter &writer, const write::WriteContext *ctx) {

    MscSaver saver;
    return saver.write_mscz(master_score_, writer, ctx);
}

bool EngravingProject::is_corrupted_upon_loading() const { return is_corrupted_upon_loading_; }

EngravingResult<void> EngravingProject::check_corrupted() const { return master_score_->sanity_check(); }
