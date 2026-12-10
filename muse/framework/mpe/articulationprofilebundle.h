// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/array.h>
#include <loia/types.h>

#include "internal/articulationprofilesrepository.h"
#include "mpetypes.h"

namespace muse::mpe {
// Owner-thread lookup at first use; direct population needs no repository.
struct ArticulationProfileBundle {
    mutable loia::Array<ArticulationsProfilePtr, static_cast<loia::usize>(SoundCategory::LAST)> profiles;
    const ArticulationProfilesRepository *repository = nullptr;

    inline ArticulationsProfilePtr default_profile(ArticulationFamily family) const {
        const auto index = static_cast<loia::usize>(family);
        if (index >= profiles.size()) return loia::nullopt;
        if (repository && !resolved_[index]) {
            profiles[index] = repository->ArticulationProfilesRepository::default_profile(family);
            resolved_[index] = true;
        }
        return profiles[index];
    }

private:
    mutable loia::Array<bool, static_cast<loia::usize>(SoundCategory::LAST)> resolved_{};
};
} // namespace muse::mpe
