#ifndef MU_IMPORTEXPORT_GPDOMMODEL_H
#define MU_IMPORTEXPORT_GPDOMMODEL_H

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "gpbar.h"
#include "gpbeat.h"
#include "gpmasterbar.h"
#include "gpmastertracks.h"
#include "gpnote.h"
#include "gpscore.h"
#include "gptrack.h"
#include "gpvoice.h"

namespace mu::iex::guitarpro {
struct GPDomModel {

    GPDomModel() = default;
    ~GPDomModel() = default;

    GPDomModel(const GPDomModel &gp) = delete;
    GPDomModel &operator=(const GPDomModel &) = delete;

    void add_gp_score(loia::Box<GPScore> &&score) { score_value = loia::move(score); }

    void add_gp_master_tracks(loia::Box<GPMasterTracks> &&m_tr) { master_tracks_value = loia::move(m_tr); }

    void add_gp_tracks(loia::BTreeMap<int, loia::Box<GPTrack>> &&tr) { tracks_value.swap(tr); }

    void add_gp_master_bars(loia::Vec<loia::Box<GPMasterBar>> &&m_b) { master_bars_value.swap(m_b); }

    const GPScore *score() const { return score_value ? score_value->get() : nullptr; }

    const GPMasterTracks *master_tracks() const { return master_tracks_value ? master_tracks_value->get() : nullptr; }

    const loia::BTreeMap<int, loia::Box<GPTrack>> &tracks() const { return tracks_value; }

    const loia::Vec<loia::Box<GPMasterBar>> &master_bars() const { return master_bars_value; }

private:

    loia::Optional<loia::Box<GPScore>> score_value;
    loia::Optional<loia::Box<GPMasterTracks>> master_tracks_value;
    loia::BTreeMap<int, loia::Box<GPTrack>> tracks_value;
    loia::Vec<loia::Box<GPMasterBar>> master_bars_value;
};
} // namespace mu::iex::guitarpro
#endif // MU_IMPORTEXPORT_GPDOMMODEL_H
