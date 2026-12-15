/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

module;

#include <stb/stb_vorbis.h>

module engrave.audio;

import :dsp;
import loia;

int engrave::base::audio::codec::decode_vorbis_memory(const unsigned char *mem, unsigned int len, short **output, unsigned int *channels,
                                                      unsigned int *sample_rate) {
    int channels_value = 0;
    int sample_rate_value = 0;
    int samples = stb_vorbis_decode_memory(mem, len, &channels_value, &sample_rate_value, output);
    if (channels) {
        *channels = channels_value;
    }

    if (sample_rate) {
        *sample_rate = sample_rate_value;
    }

    return samples;
}
