module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {

using engrave::score::Excerpt;
using engrave::score::ID;
using engrave::score::MasterScore;
using engrave::score::Part;
using engrave::score::Score;
using engrave::score::Staff;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

Result<Part *> part_at(EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_part()) return invalid(loia::format("{} is not a part", (*object)->type_name()));
    return engrave::score::to_part(*object);
}

Result<Staff *> staff_at(EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_staff()) return invalid(loia::format("{} is not a staff", (*object)->type_name()));
    return engrave::score::to_staff(*object);
}

// The part of a score that carries this id: an excerpt's copy of a master part.
Part *copy_of(Score &score, const ID &id) {
    for (Part *part : score.parts()) {
        if (part->id() == id) return part;
    }
    return nullptr;
}

// The excerpts that show a part, and those that exist for it: an excerpt with an
// initial part goes when that part goes, one that shows it as a guest loses it.
struct Excerpts {
    loia::Vec<Excerpt *> initial;
    loia::Vec<Excerpt *> guests;

    Excerpts(MasterScore &master, const ID &id) {
        for (Excerpt *excerpt : master.excerpts()) {
            (excerpt->initial_part_id() == id ? initial : guests).push_back(excerpt);
        }
    }
};

loia::StrView instrument_alias(loia::StrView id) noexcept {
    static constexpr loia::Pair<loia::StrView, loia::StrView> aliases[] = {
        {"cello", "violoncello"},
        {"drums", "drumset"},
        {"drum-kit", "drumset"},
        {"drumkit", "drumset"},
        {"drum_kit", "drumset"},
        {"upright-bass", "contrabass"},
        {"acoustic-bass", "contrabass"},
        {"bass-guitar", "electric-bass"},
        {"alto-sax", "alto-saxophone"},
        {"tenor-sax", "tenor-saxophone"},
        {"soprano-sax", "soprano-saxophone"},
        {"baritone-sax", "baritone-saxophone"},
        {"bari-sax", "baritone-saxophone"},
        {"french-horn", "horn"},
        {"grand-piano", "piano"},
        {"acoustic-piano", "piano"},
    };
    for (const auto &[alias, canonical] : aliases) {
        if (alias == id) return canonical;
    }
    return {};
}

} // namespace

Result<Step> prepare(EditContext &context, const AddPart &op) {
    engrave::score::InstrumentIndex found =
        engrave::score::search_template_index_for_id(engrave::base::text_ops::from_utf8(op.instrument_id));
    if (!found.instr_template) {
        if (const auto canonical = instrument_alias(op.instrument_id.view()); !canonical.empty()) {
            found = engrave::score::search_template_index_for_id(engrave::base::text_ops::from_utf8(loia::String(canonical)));
        }
    }
    if (!found.instr_template) return invalid(loia::format("no instrument '{}'", op.instrument_id));
    loia::Optional<Target> before;
    if (op.before) {
        auto target = context.target(*op.before, "before", Selector::PART);
        if (!target) return loia::Unexpected(target.error());
        before = *target;
    }
    const engrave::score::InstrumentTemplate *templ = found.instr_template;
    return [templ, before](EditContext &context) -> Result<void> {
        MasterScore &master = context.master();
        if (master.parts().size() >= max_document_parts)
            return invalid(loia::format("a document may have at most {} parts", max_document_parts));
        if (master.nstaves() + templ->staff_count > max_document_staves)
            return invalid(loia::format("a document may have at most {} staves", max_document_staves));
        loia::usize at = master.parts().size();
        if (before) {
            auto part = part_at(context, *before);
            if (!part) return loia::Unexpected(part.error());
            if ((*part)->score() != &master) return invalid("only a part of the master score is ordered here");
            at = static_cast<loia::usize>(loia::find(master.parts().begin(), master.parts().end(), *part) - master.parts().begin());
        }
        Part *part = engrave::score::Factory::create_part(&master);
        part->init_from_instr_template(templ);
        master.insert_part_tracked(part, at);
        context.created(part);
        // The staves follow their part: the engine's own helper inserts them first,
        // when the part is not in the score yet, which lands them at the end.
        for (loia::usize i = 0; i < templ->staff_count; ++i) {
            if (context.cancelled()) return fail(ErrorCode::CANCELLED, "edit cancelled");
            Staff *staff = engrave::score::Factory::create_staff(part);
            master.insert_staff_tracked(staff, i);
            staff->init(templ, nullptr, i);
            context.created(staff);
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const RemovePart &op) {
    auto target = context.target(op.part, "part", Selector::PART);
    if (!target) return loia::Unexpected(target.error());
    return [target = *target](EditContext &context) -> Result<void> {
        auto found = part_at(context, target);
        if (!found) return loia::Unexpected(found.error());
        Part *part = *found;
        Score *score = part->score();
        // An excerpt's own part is a projection of a part of the master score. The editor's
        // parts panel removes them together to keep excerpt membership consistent.
        if (!score->is_master()) return invalid("a part of an excerpt goes with its part of the master score");
        // A score with no part has no staves and no instruments, and the writer and the
        // reader do not keep it: the reopened score differs. So the last part stays.
        if (score->parts().size() <= 1) return invalid("a score keeps at least one part");
        MasterScore &master = context.master();
        const ID id = part->id();
        const Excerpts excerpts(master, id);
        engrave::score::EditPart::remove_parts(&master, loia::Vec<Part *>::of(part));
        for (Excerpt *excerpt : excerpts.initial) engrave::score::mutate_remove_excerpt(excerpt);
        for (Excerpt *excerpt : excerpts.guests) {
            Score *excerpt_score = excerpt->excerpt_score();
            Part *copy = copy_of(*excerpt_score, id);
            if (!copy) continue;
            engrave::score::EditPart::remove_parts(excerpt_score, loia::Vec<Part *>::of(copy));
            if (excerpt->parts().empty()) engrave::score::mutate_remove_excerpt(excerpt);
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddStaff &op) {
    auto target = context.target(op.part, "part", Selector::PART);
    if (!target) return loia::Unexpected(target.error());
    return [target = *target](EditContext &context) -> Result<void> {
        auto found = part_at(context, target);
        if (!found) return loia::Unexpected(found.error());
        Part *part = *found;
        Score *score = part->score();
        if (score->is_master()) {
            // The linked staff an excerpt gets does not survive a save and a reopen: the
            // excerpt's part is written with one staff more than the file's part holds, and
            // the read-back differs. The editor adds the staff to every excerpt in turn;
            // until that round trip is fixed, a part an excerpt shows is refused.
            for (Excerpt *excerpt : context.master().excerpts()) {
                if (copy_of(*excerpt->excerpt_score(), part->id()))
                    return invalid("an excerpt shows this part: a staff added to it does not survive a save");
            }
        }
        if (score->nstaves() >= max_document_staves)
            return invalid(loia::format("a document may have at most {} staves", max_document_staves));
        Staff *staff = engrave::score::EditPart::append_staff(score, part);
        if (!staff) return invalid("the engine added no staff");
        context.created(staff);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const RemoveStaff &op) {
    auto target = context.target(op.staff, "staff", Selector::STAFF);
    if (!target) return loia::Unexpected(target.error());
    if (target->object && !target->object->is_staff()) return invalid("staff: a staff is required");
    return [target = *target](EditContext &context) -> Result<void> {
        auto found = staff_at(context, target);
        if (!found) return loia::Unexpected(found.error());
        Staff *staff = *found;
        Score *score = staff->score();
        if (staff->part()->nstaves() <= 1) return invalid("an instrument's last staff goes with the instrument");
        const ID id = staff->id();
        engrave::score::EditPart::remove_staves(score, loia::Vec<Staff *>::of(staff));
        if (!score->is_master()) return {};
        // The excerpts link to this staff: the copies go with it.
        for (Excerpt *excerpt : context.master().excerpts()) {
            if (Staff *copy = excerpt->excerpt_score()->staff_by_id(id))
                engrave::score::EditPart::remove_staves(excerpt->excerpt_score(), loia::Vec<Staff *>::of(copy));
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const GenerateExcerpts &op) {
    if (op.parts.empty()) return invalid("no parts named");
    loia::Vec<Target> targets;
    targets.reserve(op.parts.size());
    for (const Ref &ref : op.parts) {
        auto target = context.target(ref, "parts", Selector::PART);
        if (!target) return loia::Unexpected(target.error());
        targets.push_back(*target);
    }
    return [targets](EditContext &context) -> Result<void> {
        MasterScore &master = context.master();
        loia::Vec<Part *> parts;
        for (const Target &target : targets) {
            auto found = part_at(context, target);
            if (!found) return loia::Unexpected(found.error());
            Part *part = *found;
            if (part->score() != &master) return invalid("an excerpt is generated from a part of the master score");
            parts.push_back(part);
        }
        for (Part *part : parts) {
            auto pending = Excerpt::create_excerpts_from_parts(loia::Vec<Part *>::of(part), &master);
            Excerpt *excerpt = pending.front().get();
            master.init_and_add_excerpt(loia::move(pending.front()));
            context.created(excerpt->excerpt_score());
        }
        return {};
    };
}

} // namespace engrave::api
