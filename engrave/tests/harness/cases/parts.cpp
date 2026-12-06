// Evidence cases of AddPart, RemovePart, AddStaff, RemoveStaff and
// GenerateExcerpts.

#include <cstddef>
#include <string>
#include <string_view>

#include <loia/arc.h>

#include "engrave/src/api/handles.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"

namespace engrave::harness { namespace {

using mu::engraving::EngravingObject;
using mu::engraving::Excerpt;
using mu::engraving::InstrumentTemplate;
using mu::engraving::MasterScore;
using mu::engraving::Part;
using mu::engraving::Score;
using mu::engraving::Staff;

bool live(Document &document, const ElementId &id) {
    for (const LiveId &entry : live_ids(master_of(document)))
        if (entry.id == id) return true;
    return false;
}

const InstrumentTemplate *template_of(std::string_view instrument_id) {
    return mu::engraving::search_template_index_for_id(loia::String(instrument_id.data(), instrument_id.size())).instr_template;
}

struct State {
    std::size_t parts = 0;
    std::size_t staves = 0;
    std::size_t excerpts = 0;
    std::size_t excerpt_staves = 0;
    std::size_t index = 0;
    std::size_t operand_staves = 0;
    ElementId target;
};

void observe(Document &document, State &state) {
    MasterScore &master = master_of(document);
    state.parts = master.parts().size();
    state.staves = master.staves().size();
    state.excerpts = master.excerpts().size();
    if (!master.excerpts().empty()) state.excerpt_staves = master.excerpts().front()->excerpt_score()->staves().size();
}

OpCase add_part(std::string name, std::string fixture, std::string instrument, loia::Optional<std::size_t> before) {
    auto state = loia::make_arc<State>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [state, instrument, before](Document &document) {
                observe(document, *state);
                loia::Optional<Ref> at;
                if (before) {
                    state->index = *before;
                    state->target = nth_id(document, "Part", state->index);
                    at = state->target;
                }
                return make_batch(AddPart{loia::String(instrument.data(), instrument.size()), at});
            },
        .expect = [state, instrument, before](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            MasterScore &master = master_of(document);
            if (master.parts().size() != state->parts + 1) return to_std(loia::format("the master has {} part(s)", master.parts().size()));
            const InstrumentTemplate *templ = template_of(instrument);
            if (!templ) return "the instrument template is gone";
            const Part *part = master.parts()[before ? state->index : state->parts];
            if (part->nstaves() != templ->staff_count) return "the new part has another number of staves";
            if (part->instrument()->id() != templ->id) return "the new part plays another instrument";
            if (!part->eid().is_valid()) return "the new part has no id";
            const std::size_t first = master.staff_idx(part);
            for (std::size_t i = 0; i < part->nstaves(); ++i) {
                const Staff *staff = part->staves()[i];
                if (staff->idx() != first + i) return "a new staff is not where its part says it is";
                if (!staff->eid().is_valid()) return "a new staff has no id";
            }
            return {};
        },
    };
}

OpCase remove_part(std::string name, std::string fixture, std::size_t index) {
    auto state = loia::make_arc<State>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [state, index](Document &document) {
                observe(document, *state);
                state->target = nth_id(document, "Part", index);
                const EngravingObject &object = element(document, state->target);
                state->operand_staves = object.is_part() ? mu::engraving::to_part(&object)->nstaves() : 0;
                return make_batch(RemovePart{state->target});
            },
        .expect = [state](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            MasterScore &master = master_of(document);
            if (live(document, state->target)) return "the removed part still resolves";
            if (master.parts().size() != state->parts - 1) return to_std(loia::format("the master has {} part(s)", master.parts().size()));
            if (master.staves().size() != state->staves - state->operand_staves) return "the staves did not go with it";
            if (master.excerpts().size() != state->excerpts) return "an excerpt came or went";
            return {};
        },
    };
}

OpCase add_staff(std::string name, std::string fixture) {
    auto state = loia::make_arc<State>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [state](Document &document) {
                observe(document, *state);
                state->target = nth_id(document, "Part", 0);
                state->operand_staves = mu::engraving::to_part(&element(document, state->target))->nstaves();
                return make_batch(AddStaff{state->target});
            },
        .expect = [state](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            MasterScore &master = master_of(document);
            if (master.staves().size() != state->staves + 1) return "the staff was not added";
            const auto &parts = master.parts();
            if (parts.empty() || parts.front()->nstaves() != state->operand_staves + 1) return "the part did not get another staff";
            const Staff *staff = parts.front()->staves().back();
            if (staff->idx() != state->operand_staves) return "the new staff is not the part's last";
            if (!staff->eid().is_valid()) return "the new staff has no id";
            if (master.excerpts().size() != state->excerpts) return "an excerpt came or went";
            return {};
        },
    };
}

OpCase remove_staff(std::string name, std::string fixture, std::size_t index) {
    auto state = loia::make_arc<State>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [state, index](Document &document) {
                observe(document, *state);
                state->target = nth_id(document, "Staff", index);
                return make_batch(RemoveStaff{state->target});
            },
        .expect = [state](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            MasterScore &master = master_of(document);
            if (master.staves().size() != state->staves - 1) return "the staff was not removed";
            if (live(document, state->target)) return "the removed staff still resolves";
            if (master.excerpts().size() != state->excerpts) return "an excerpt came or went";
            if (!master.excerpts().empty() && master.excerpts().front()->excerpt_score()->staves().size() != state->excerpt_staves - 1)
                return "the excerpt kept the linked staff";
            return {};
        },
    };
}

OpCase excerpts(std::string name, std::string fixture, std::size_t parts) {
    auto state = loia::make_arc<State>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [state, parts](Document &document) {
                observe(document, *state);
                loia::Vec<Ref> refs;
                for (std::size_t i = 0; i < parts; ++i) refs.push_back(nth_id(document, "Part", i));
                return make_batch(GenerateExcerpts{refs});
            },
        .expect = [state, parts](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            MasterScore &master = master_of(document);
            if (master.excerpts().size() != state->excerpts + parts) return "an excerpt is missing";
            for (const Excerpt *excerpt : master.excerpts()) {
                const Score *score = excerpt->excerpt_score();
                if (!score || !score->eid().is_valid()) return "an excerpt score is missing or has no id";
                if (score->parts().empty() || score->staves().empty()) return "an excerpt has no part or staff";
                if (score->parts().front()->nstaves() != score->staves().size()) return "an excerpt's part and staves disagree";
            }
            return {};
        },
    };
}

const bool registered = register_cases({
    add_part("AddPart flute appended", "ghost_note.mscx", "flute", loia::nullopt),
    add_part("AddPart piano before the first part", "lyrics.mscx", "piano", 0),
    remove_part("RemovePart of the second of two parts", "chordline_path.mscx", 1),
    add_staff("AddStaff to a part", "lyrics.mscx"),
    remove_staff("RemoveStaff from a linked part", "linked_parts.mscx", 1),
    excerpts("GenerateExcerpts of a two-staff part", "ghost_note.mscx", 1),
});

}} // namespace engrave::harness
