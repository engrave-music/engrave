// SPDX-License-Identifier: GPL-3.0-only
#include "layout.h"

#include <variant>

#include <loia/algo.h>
#include <loia/str_view.h>
#include <loia/utility.h>

namespace mu::iex::mnxio::model {

loia::Optional<loia::Vec<StaffKey>> staff_keys(const Staff &staff) {
    if (staff.sources.empty()) return loia::nullopt;

    struct State {
        StaffKey key;
        loia::usize count = 0;
        bool missing_voice = false;
        loia::Vec<loia::String> voices;
    };

    loia::Vec<State> states;
    for (const auto &source : staff.sources) {
        const StaffKey key{source.part.str(), source.staff_or_default()};
        auto *it = loia::find_if(states.begin(), states.end(), [&](const State &state) { return state.key == key; });
        if (it == states.end()) {
            states.push_back(State{.key = key});
            it = states.end() - 1;
        }
        ++it->count;
        if (!source.voice) {
            it->missing_voice = true;
            continue;
        }
        if (source.voice->empty() || loia::contains(it->voices.as_span(), *source.voice)) return loia::nullopt;
        it->voices.push_back(*source.voice);
    }
    loia::Vec<StaffKey> keys;
    for (const auto &state : states) {
        if (state.count > 1 && (state.missing_voice || state.voices.size() != state.count)) return loia::nullopt;
        keys.push_back(state.key);
    }
    return keys;
}

loia::Vec<const Staff *> flatten_staves(const SystemLayout &layout) {
    loia::Vec<const Staff *> staves;
    const auto walk = [&](const auto &self, const std::vector<SystemLayoutItem> &content) -> void {
        for (const auto &item : content) {
            if (const auto *group = std::get_if<StaffGroup>(&item))
                self(self, group->content);
            else
                staves.push_back(&std::get<Staff>(item));
        }
    };
    walk(walk, layout.content);
    return staves;
}

bool is_part_group(const StaffGroup &group) {
    loia::Optional<loia::StrView> part;
    bool mixed = false;
    const auto walk = [&](const auto &self, const std::vector<SystemLayoutItem> &content) -> void {
        for (const auto &item : content) {
            if (const auto *inner = std::get_if<StaffGroup>(&item)) {
                self(self, inner->content);
                continue;
            }
            for (const auto &source : std::get<Staff>(item).sources) {
                if (!part)
                    part = source.part.view();
                else if (*part != source.part)
                    mixed = true;
            }
        }
    };
    walk(walk, group.content);
    return part && !mixed;
}

BarlineOverride barline_override(const StaffGroup &group) {
    switch (group.barline_style_or_default()) {
        case StaffGroupBarlineStyle::INDIVIDUAL: return BarlineOverride::NONE;
        case StaffGroupBarlineStyle::INSTRUMENT: return is_part_group(group) ? BarlineOverride::UNIFIED : BarlineOverride::NONE;
        case StaffGroupBarlineStyle::UNIFIED: return BarlineOverride::UNIFIED;
        case StaffGroupBarlineStyle::MENSURSTRICH: return BarlineOverride::MENSURSTRICH;
    }
    return BarlineOverride::NONE;
}

loia::Vec<LayoutSpan> layout_spans(const SystemLayout &layout) {
    struct Tagged {
        LayoutSpan span;
        loia::usize encounter;
    };

    loia::Vec<Tagged> tagged;
    loia::usize staff_index = 0;
    // Returns the first and last staff index under `content`, if it has staves.
    const auto walk = [&](const auto &self, const std::vector<SystemLayoutItem> &content,
                          loia::usize depth) -> loia::Optional<loia::Pair<loia::usize, loia::usize>> {
        loia::Optional<loia::usize> first;
        loia::Optional<loia::usize> last;
        for (const auto &item : content) {
            if (const auto *staff = std::get_if<Staff>(&item)) {
                const loia::usize i = staff_index++;
                LayoutSpan span;
                span.kind = LayoutSpan::Kind::STAFF;
                span.depth = depth + 1; // staff spans sort after the groups starting with them
                span.start = span.end = i;
                span.symbol = staff->symbol;
                span.label = staff->label;
                span.labelref = staff->labelref;
                span.sources = staff_keys(*staff);
                tagged.push_back({loia::move(span), tagged.size()});
                first = first.value_or(i);
                last = i;
                continue;
            }
            const auto &group = std::get<StaffGroup>(item);
            const auto range = self(self, group.content, depth + 1);
            if (!range) continue; // a group without staves
            LayoutSpan span;
            span.kind = LayoutSpan::Kind::GROUP;
            span.depth = depth;
            span.start = range->first;
            span.end = range->second;
            span.symbol = group.symbol;
            span.label = group.label;
            span.barline = barline_override(group);
            tagged.push_back({loia::move(span), tagged.size()});
            first = first.value_or(range->first);
            last = range->second;
        }
        if (!first) return loia::nullopt;
        return loia::Pair{*first, *last};
    };
    loia::ignore = walk(walk, layout.content, 0);
    loia::stable_sort(tagged.begin(), tagged.end(), [](const Tagged &a, const Tagged &b) noexcept {
        if (a.span.start != b.span.start) return a.span.start < b.span.start;
        if (a.span.depth != b.span.depth) return a.span.depth < b.span.depth;
        return a.encounter < b.encounter;
    });
    loia::Vec<LayoutSpan> spans;
    spans.reserve(tagged.size());
    for (auto &t : tagged) spans.push_back(loia::move(t.span));
    return spans;
}

loia::Vec<LayoutSpan> default_layout_spans(const Root &root) {
    loia::Vec<LayoutSpan> spans;
    loia::usize staff_index = 0;
    for (const auto &part : root.parts) {
        const int staves = part.staves_or_default();
        if (staves < 1) continue;
        const auto count = static_cast<loia::usize>(staves);
        if (count > 1) {
            LayoutSpan group;
            group.kind = LayoutSpan::Kind::GROUP;
            group.depth = 0;
            group.symbol = StaffSymbol::BRACE;
            group.start = staff_index;
            group.end = staff_index + count - 1;
            group.label = part.name;
            group.barline = BarlineOverride::UNIFIED;
            spans.push_back(loia::move(group));
        }
        for (loia::usize s = 0; s < count; ++s) {
            LayoutSpan staff;
            staff.kind = LayoutSpan::Kind::STAFF;
            staff.depth = 1;
            staff.start = staff.end = staff_index++;
            if (count == 1) staff.label = part.name;
            spans.push_back(loia::move(staff));
        }
    }
    return spans;
}

const SystemLayout *full_score_layout(const Root &root) {
    if (!root.layouts) return nullptr;
    loia::Vec<StaffKey> expected;
    for (const auto &part : root.parts) {
        if (!part.id) return nullptr; // a part without an id cannot appear in any layout
        for (int s = 1; s <= part.staves_or_default(); ++s) expected.push_back({part.id->str(), s});
    }
    for (const auto &layout : *root.layouts) {
        const auto staves = flatten_staves(layout);
        if (staves.size() != expected.size()) continue;
        bool matches = true;
        for (loia::usize i = 0; i < staves.size() && matches; ++i) {
            const auto keys = staff_keys(*staves[i]);
            matches = keys && keys->size() == 1 && keys->front() == expected[i];
        }
        // Matching the expected order one to one also makes every part staff unique.
        if (matches) return &layout;
    }
    return nullptr;
}

} // namespace mu::iex::mnxio::model
