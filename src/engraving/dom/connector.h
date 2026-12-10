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

#pragma once

#include <loia/limits.h>

#include "../types/types.h"
#include "location.h"

namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;
struct Score;

//---------------------------------------------------------
//   @@ ConnectorInfo
///    Stores a general information on various connecting
///    elements (currently only spanners) including their
///    endpoints locations.
///    Base class of helper classes used to read and write
///    such elements.
//---------------------------------------------------------

struct ConnectorInfo {

public:
    ConnectorInfo(const EngravingItem *current, int track = -1, Fraction = {-1, 1});
    ConnectorInfo(const Score *score, const Location &current_location);
    virtual ~ConnectorInfo() = default;

    inline ConnectorInfo *prev() const { return prev_; }

    inline ConnectorInfo *next() const { return next_; }

    ConnectorInfo *start();
    ConnectorInfo *end();

    inline ElementType type() const { return type_; }

    inline const Location &location() const { return current_loc_; }

    bool connect(ConnectorInfo *other);
    bool finished() const;

    // for reconnection of broken connectors
    int connection_distance(const ConnectorInfo &c2) const;
    void force_connect(ConnectorInfo *c2);

    inline bool has_previous() const { return prev_loc_.measure() != loia::min_value<int>(); }

    inline bool has_next() const { return next_loc_.measure() != loia::min_value<int>(); }

    inline bool is_start() const { return !has_previous() && has_next(); }

    inline bool is_middle() const { return has_previous() && has_next(); }

    inline bool is_end() const { return has_previous() && !has_next(); }

protected:

    void update_location(const EngravingItem *e, Location &i, bool clipboardmode);
    void update_current_info(bool clipboardmode);

    inline bool current_updated() const { return current_updated_; }

    inline void set_current_updated(bool v) { current_updated_ = v; }

    ConnectorInfo *find_first();
    const ConnectorInfo *find_first() const;
    ConnectorInfo *find_last();
    const ConnectorInfo *find_last() const;

    ElementType type_ = ElementType::INVALID;
    Location current_loc_;
    Location prev_loc_ = Location::absolute();
    Location next_loc_ = Location::absolute();

    ConnectorInfo *prev_ = nullptr;
    ConnectorInfo *next_ = nullptr;

private:
    bool finished_left() const;
    bool finished_right() const;

    static int ordered_connection_distance(const ConnectorInfo &c1, const ConnectorInfo &c2);

    const EngravingItem *current_ = nullptr;
    bool current_updated_ = false;
    const Score *score_ = nullptr;
};
} // namespace mu::engraving
