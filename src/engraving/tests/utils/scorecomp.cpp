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

#include "scorecomp.h"

#include <loia/algo.h>
#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "global/io/buffer.h"
#include "global/serialization/textstream.h"
#include "log.h"
#include "scorerw.h"

using namespace mu::engraving;
using namespace muse;
using namespace muse::io;

struct Edit {
    enum class Type {
        EQUAL,
        DELETE,
        INSERT,
    };

    Type type = Type::EQUAL;
    loia::usize idx1 = 0;
    loia::usize idx2 = 0;
};

static loia::Vec<loia::StrView> split_lines(loia::Span<const loia::u8> data) {
    const char *buf = reinterpret_cast<const char *>(data.data());
    const loia::usize size = data.size();

    loia::Vec<loia::StrView> lines;
    loia::usize start = 0;

    for (loia::usize i = 0; i <= size; ++i) {
        if (i == size || buf[i] == '\n') {
            loia::StrView line(buf + start, i - start);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            lines.push_back(line);
            start = i + 1;
        }
    }

    if (!lines.empty() && lines.back().empty()) {
        lines.pop_back();
    }

    return lines;
}

static loia::Vec<Edit> compute_diff(const loia::Vec<loia::StrView> &lines1, const loia::Vec<loia::StrView> &lines2) {
    const loia::usize m = lines1.size();
    const loia::usize n = lines2.size();
    const loia::usize stride = n + 1;

    loia::Vec<loia::usize> dp = loia::Vec<loia::usize>::filled((m + 1) * stride, 0);
    for (loia::usize i = 1; i <= m; ++i) {
        for (loia::usize j = 1; j <= n; ++j) {
            if (lines1[i - 1] == lines2[j - 1]) {
                dp[i * stride + j] = dp[(i - 1) * stride + (j - 1)] + 1;
            } else {
                dp[i * stride + j] = loia::max(dp[(i - 1) * stride + j], dp[i * stride + (j - 1)]);
            }
        }
    }

    loia::Vec<Edit> edits;
    loia::usize i = m;
    loia::usize j = n;

    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && lines1[i - 1] == lines2[j - 1]) {
            edits.push_back({Edit::Type::EQUAL, i - 1, j - 1});
            --i;
            --j;
        } else if (j > 0 && (i == 0 || dp[i * stride + (j - 1)] >= dp[(i - 1) * stride + j])) {
            edits.push_back({Edit::Type::INSERT, 0, j - 1});
            --j;
        } else {
            edits.push_back({Edit::Type::DELETE, i - 1, 0});
            --i;
        }
    }

    loia::reverse(edits.begin(), edits.end());
    return edits;
}

loia::Vec<loia::u8> ScoreComp::canonical_ids(loia::Span<const loia::u8> xml) {
    constexpr loia::StrView tags[] = {
        "eid", "linkedTo", "startElement", "endElement", "NoteEID", "mmRestLast", "startMeasure", "endMeasure", "sharedPart",
    };
    constexpr loia::StrView alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const loia::StrView source(reinterpret_cast<const char *>(xml.data()), xml.size());

    struct Identity {
        loia::usize start;
        loia::usize end;
    };

    loia::Vec<Identity> matches;
    loia::HashMap<loia::StrView, loia::usize> ids;
    const loia::Span<const loia::StrView> tag_span(tags);
    for (auto opening = source.find('<'); opening; opening = source.find('<', *opening + 1)) {
        const auto tag = loia::find_if(tag_span, [&](auto candidate) {
            const auto tail = source.substr(*opening + 1);
            return tail.starts_with(candidate) && tail.size() > candidate.size() && tail[candidate.size()] == '>';
        });
        if (tag == tag_span.end()) {
            continue;
        }

        const loia::usize start = *opening + tag->size() + 2;
        const auto separator = source.find_first_not_of(alphabet, start);
        if (!separator || *separator == start || source[*separator] != '_') {
            continue;
        }
        const auto end = source.find_first_not_of(alphabet, *separator + 1);
        if (!end || *end == *separator + 1 || !source.substr(*end).starts_with("</")) {
            continue;
        }
        const auto closing = source.substr(*end + 2);
        if (!closing.starts_with(*tag) || closing.size() == tag->size() || closing[tag->size()] != '>') {
            continue;
        }

        const auto value = source.substr(start, *end - start);
        matches.push_back({start, *end});
        if (*tag == "eid") {
            ids.try_emplace(value, muse::nidx);
        }
        opening = *end + tag->size() + 2;
    }

    if (ids.empty()) {
        return loia::Vec<loia::u8>::from_span(xml);
    }

    loia::String result;
    loia::usize cursor = 0;
    loia::usize next_id = 0;
    for (const auto &match : matches) {
        const auto id = ids.find(source.substr(match.start, match.end - match.start));
        if (id == ids.end()) {
            continue;
        }
        if (id->second == muse::nidx) {
            id->second = next_id++;
        }
        result.append(source.substr(cursor, match.start - cursor));
        loia::format_to(result, "id{}", id->second);
        cursor = match.end;
    }
    result.append(source.substr(cursor));
    return loia::Vec<loia::u8>::from_span({reinterpret_cast<const loia::u8 *>(result.data()), result.size()});
}

bool ScoreComp::save_compare_score(Score *score, const loia::String &save_name, const loia::String &compare_with_local_path) {
    if (!ScoreRW::save_score(score, save_name)) {
        return false;
    }
    return ScoreComp::compare_files(ScoreRW::root_path() + "/" + compare_with_local_path, ScoreRW::scratch_path(save_name));
}

bool ScoreComp::compare_files(const loia::String &full_path1, const loia::String &full_path2) {

    const auto rv1 = muse::io::file_system()->read_file(full_path1);
    if (!rv1) {
        LOGE() << "Failed to read: " << full_path1 << ", err: " << rv1.error().message;
        return false;
    }

    const auto rv2 = muse::io::file_system()->read_file(full_path2);
    if (!rv2) {
        LOGE() << "Failed to read: " << full_path2 << ", err: " << rv2.error().message;
        return false;
    }

    // Excerpt cloning now visits source only; output allocation must not define
    // the spelling of newly minted identities in a notation comparison.
    const auto canonical1 = canonical_ids(*rv1);
    const auto canonical2 = canonical_ids(*rv2);
    const loia::Vec<loia::StrView> lines1 = split_lines(canonical1);
    const loia::Vec<loia::StrView> lines2 = split_lines(canonical2);
    if (lines1 == lines2) {
        return true;
    }

    loia::Vec<loia::u8> output_buf;
    Buffer buf(&output_buf);
    buf.open(IODevice::WRITE_ONLY);
    TextStream ts(&buf);

    ts << "--- " << full_path1 << "\n";
    ts << "+++ " << full_path2 << "\n";

    const loia::Vec<Edit> edits = compute_diff(lines1, lines2);
    constexpr loia::usize ctx = 3;
    const loia::usize n = edits.size();

    loia::usize i = 0;
    while (i < n) {
        if (edits[i].type == Edit::Type::EQUAL) {
            ++i;
            continue;
        }

        const loia::usize hunk_start = i >= ctx ? i - ctx : 0;

        loia::usize pos = i;
        while (pos < n) {
            while (pos < n && edits[pos].type != Edit::Type::EQUAL) {
                ++pos;
            }
            loia::usize eq_end = pos;
            while (eq_end < n && edits[eq_end].type == Edit::Type::EQUAL) {
                ++eq_end;
            }
            if (eq_end < n && (eq_end - pos) < 2 * ctx) {
                pos = eq_end;
            } else {
                break;
            }
        }

        const loia::usize hunk_end = loia::min(n, pos + ctx);

        loia::usize start1 = 0;
        loia::usize start2 = 0;
        loia::usize count1 = 0;
        loia::usize count2 = 0;
        bool start1_set = false;
        bool start2_set = false;
        for (loia::usize k = hunk_start; k < hunk_end; ++k) {
            const Edit &e = edits[k];
            if (e.type != Edit::Type::INSERT) {
                if (!start1_set) {
                    start1 = e.idx1;
                    start1_set = true;
                }
                ++count1;
            }
            if (e.type != Edit::Type::DELETE) {
                if (!start2_set) {
                    start2 = e.idx2;
                    start2_set = true;
                }
                ++count2;
            }
        }

        const loia::usize header_start1 = start1_set ? start1 + 1 : 0;
        const loia::usize header_start2 = start2_set ? start2 + 1 : 0;

        ts << "@@ -" << static_cast<loia::u64>(header_start1);
        if (count1 != 1) {
            ts << "," << static_cast<loia::u64>(count1);
        }
        ts << " +" << static_cast<loia::u64>(header_start2);
        if (count2 != 1) {
            ts << "," << static_cast<loia::u64>(count2);
        }
        ts << " @@\n";

        for (loia::usize k = hunk_start; k < hunk_end; ++k) {
            const Edit &e = edits[k];
            if (e.type == Edit::Type::EQUAL) {
                ts << " " << lines1[e.idx1] << "\n";
            } else if (e.type == Edit::Type::DELETE) {
                ts << "-" << lines1[e.idx1] << "\n";
            } else {
                ts << "+" << lines2[e.idx2] << "\n";
            }
        }

        i = hunk_end;
    }

    ts.flush();
    loia::ignore = loia::io::write_stdout(output_buf.as_span());

    return false;
}
