// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2023 MuseScore Limited and others

#include <loia/test.h>
#include <loia/vec.h>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/repeatlist.h"
#include "global/types/text_ops.h"
#include "utils/scorerw.h"
#include "utils/testutils.h"

using namespace mu::engraving;

namespace {
struct RepeatCase {
    const char *file;
    const char *expected;
};

constexpr RepeatCase k_repeat_cases[] = {
    {"repeat01.mscx", "1;2;3; 2;3;4;5;6"},
    {"repeat02.mscx", "1;2; 2;3;4;5;6"},
    {"repeat03.mscx", "1;2; 1;2;3;4;5;6"},
    {"repeat04.mscx", "1;2;3; 2;3;4; 2;3;4;5;6"},
    {"repeat05.mscx", "1;2;3; 2;3; 2;3;4; 2;3;4;5;6"},
    {"repeat06.mscx", "1;2;3; 2; 4;5;6"},
    {"repeat07.mscx", "1;2;3;4;5;6; 1;2;3"},
    {"repeat08.mscx", "1;2;3;4;5;6; 2;3;4; 7;8;9;10;11"},
    {"repeat09.mscx", "1;2;3; 2; 5;6"},
    {"repeat10.mscx", "1;2;3;4; 1;2; 5;6;7;8; 1;2; 9;10; 1;2; 11;12"},
    {"repeat11.mscx", "1;2;3;4; 2;3; 5;6;7;8; 2; 9;10"},
    {"repeat12.mscx", "1;2;3;4; 3; 5;6; 2;3; 5;6;7"},
    {"repeat13.mscx", "1;2;3;4;5; 1;2;3;4;5"},
    {"repeat14.mscx",
     "1;2;3;4;5;6;7;8;9;10; 2;3;4;5;6;7;8; 11;12; 2;3;4;5;6;7;8; 13;14;15;16;17;18; 16;17;18; 19;20;21;22;23; 5;6;7; 24;25;26"},
    {"repeat15.mscx", "1;2; 2; 2; 2; 2; 2; 2; 2;3"},
    {"repeat16.mscx", "1;2;3;4; 4; 1;2"},
    {"repeat17.mscx", "1;2; 1; 3;4;5; 4; 6;7;8; 7; 9"},
    {"repeat18.mscx", "1;2; 1; 3;4;5;6; 5; 7;8"},
    {"repeat19.mscx", "1;2;3;4; 1;2; 4"},
    {"repeat20.mscx", "1;2;3; 1; 4;5;6;7;8; 5;6"},
    {"repeat21.mscx", "1;2;3; 1;2;3;4;5;6;7; 5; 8"},
    {"repeat22.mscx", "1;2;3; 2;3;4;5; 5; 5;6"},
    {"repeat23.mscx", "1;2; 1;2;3; 2;3;4;5;6;7; 6;7;8;9;10;11; 9;10; 12; 12;13;14; 13;14;15;16; 13;14"},
    {"repeat24.mscx", "1;2;3;4;5; 3;4; 2;3;4;5;6"},
    {"repeat25.mscx", "1;2; 1;2;3;4;5; 4; 2;3;4;5"},
    {"repeat26.mscx", "1; 1;2; 2;3"},
    {"repeat27.mscx", "1;2; 2; 1"},
    {"repeat28.mscx", "1;2; 2; 1;2; 1"},
    {"repeat29.mscx", "1;2;3; 3; 2;3; 1"},
    {"repeat30.mscx", "1; 1;2; 1;2"},
    {"repeat31.mscx", "1;2; 2; 1;2"},
    {"repeat32.mscx", "1;2;3; 3; 2;3"},
    {"repeat33.mscx", "1;2;3; 2;3; 1;2;3"},
    {"repeat34.mscx", "1;2;3; 2; 4;5; 5; 1;2; 4;5"},
    {"repeat35.mscx", "1;2; 1;2; 1;2;3;4; 2;3; 1;2;3; 1;2; 1;2;3;4; 2;3; 5"},
    {"repeat36.mscx", "1;2;3;4;5; 1;2;3"},
    {"repeat37.mscx", "1;2;1; 1;2;1; 1;2;1; 1;2;1; 1;2;1"},
    {"repeat38.mscx", "1;2; 2;3;4; 2; 2;3; 5"},
    {"repeat39.mscx", "1;2;3; 2; 4;5; 2;3; 2; 4;5; 2; 6"},
    {"repeat40.mscx", "1;2; 1; 3;4; 1; 5"},
    {"repeat41.mscx", "1;2; 1; 3; 1; 4;5"},
    {"repeat42.mscx", "1;2; 1; 3; 5; 1; 4;5"},
    {"repeat43.mscx", "1;2; 1;2; 1; 3; 1;2; 1; 4; 1; 5"},
    {"repeat44.mscx", "1;2;3;4;5; 3; 6; 3;4; 1; 7"},
    {"repeat45.mscx", "1;2;3;4; 3; 5;6; 2;3;4; 3; 5;6;7"},
    {"repeat46.mscx", "1;2;3;4;5; 3;4; 2;3;4;5; 3;4;5;6"},
    {"repeat47.mscx", "1;2;3; 2; 4;5;6;7; 6; 8;9;10;11; 2; 4; 13;14;15; 9;10; 16;17;18"},
    {"repeat48.mscx", "1;2;3;4; 1; 5;6;7; 3;4; 1; 5;8"},
    {"repeat49.mscx", "1;2;3; 1;2;3;4;5;6; 3; 1;2;3;4; 7"},
    {"repeat50.mscx", "1;2;3;4; 1;2;3;4;5;6; 1;2;3;4; 1;2;3; 7"},
    {"repeat51.mscx", "1;2;3;4;5;6; 3;4; 7;8;9; 3;4; 10;11"},
    {"repeat52.mscx", "1;2;3; 1; 4;5; 1;2;3; 1; 4;5; 1; 6; 3; 1; 4;5; 1; 6"},
    {"repeat53.mscx", "1;2;3; 1; 4;5; 1;2;3; 1; 4;5; 1; 6; 5; 1;2;3; 1; 4;5; 1; 6"},
    {"repeat54.mscx", "1;2;3; 1; 4;5;6;7;8; 5;6"},
    {"repeat55.mscx", "1;2;3; 1;2;3;4;5;6;7; 5; 8"},
    {"repeat56.mscx", "1;2;3;4; 2; 5;6;7; 5;6;7;8"},
    {"repeat57.mscx", "1;2;3"},
    {"repeat58.mscx", "1;2; 1; 3;4;5; 4; 6;7"},
    {"repeat59.mscx", "1;2; 1; 3;4;5; 4; 6;7"},
    {"repeat60.mscx", "1;2;6;7; 1;2;3;6;7; 1;2;3;4;5;6;7; 1;2;3;6;7; 1;2;6;7; 1;7"},
    {"repeat61.mscx", "1;2;3;6;7; 1;2;3;4;5;6;7; 1;2;3;6;7; 1;7"},
    {"repeat62.mscx", "1;5;6;7; 1;2;3;4;5;6;7; 1;5;6;7; 1;7"},
    {"repeat63.mscx", "1;2;3;7; 1;2;3;4;5;6;7; 1;2;3;7; 1;7"},
    {"repeat64.mscx", "1;2;3;7; 1;2;3;4;5;6;7; 1;2;3;7; 1;7"},
    {"repeat65.mscx", "1;2;3;4; 2;3;4; 1;2; 5"},
    {"repeat66.mscx", "1;2;3;4; 2;3;4; 1;2; 5; 1;2;3;4; 2;3;4; 2; 5"},
    {"repeat67.mscx", "1;2; 1"},
    {"repeat68.mscx", ""},
    {"repeat69.mscx", "1; 2;3; 2;3; 4"},
    {"repeat70.mscx", "1;2; 1; 3;4;5"},
    {"repeat71.mscx", "1;2; 1; 3;4;5"},
    {"repeat72.mscx", "1;2; 1; 3;4;5"},
};
} // namespace

TEST("EngravingRepeatTests/RepeatCases") {
    const loia::String dir("repeat_data/");
    for (const RepeatCase &c : k_repeat_cases) {
        DeletePtr<MasterScore> score(ScoreRW::read_score(dir + muse::text_ops::from_utf8(c.file)));
        REQUIRE(score, "{}", c.file);
        score->set_expand_repeats(true);

        loia::Vec<loia::String> measures;
        for (const RepeatSegment *rs : score->repeat_list()) {
            const int end_tick = rs->end_tick();
            for (const Measure *m = score->tick2measure(Fraction::from_ticks(rs->tick)); m; m = m->next_measure()) {
                measures.push_back(muse::text_ops::number(m->measure_number() + 1));
                if (m->end_tick().ticks() >= end_tick) {
                    break;
                }
            }
        }

        loia::String expected(c.expected);
        muse::text_ops::remove_all(expected, " ");
        CHECK(muse::text_ops::join(measures.span(), ";") == expected, "{}", c.file);
    }
}
