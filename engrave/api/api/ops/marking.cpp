module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {
using engrave::score::ArticulationTextType;
using engrave::score::BarLineType;
using engrave::score::Chord;
using engrave::score::Factory;
using engrave::score::SegmentType;
using engrave::score::TConv;
using engrave::score::TremoloType;

using OptionalText = loia::Optional<loia::String>;

const MarkPropertyNames &mark_names() {
    static const MarkPropertyNames names;
    return names;
}

loia::Unexpected<Error> invalid(loia::String message, Reason reason = Reason::MARK_FIELD) {
    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT, .message = loia::move(message), .reason = reason});
}

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

// The properties one mark sets, in the order they are applied: the body's own, the
// caller's overrides, then the scope.
struct MarkProps {
    const AddMark &op;
    Props props;

    Result<void> text(loia::String name, loia::StrView value) {
        if (op.rich) {
            if (!engrave::base::is_valid_xml_fragment(value)) return invalid("rich text must be a valid XML fragment");
            props.emplace_back(loia::move(name), loia::String(value));
        } else {
            props.emplace_back(loia::move(name), engrave::score::TextBase::plain_to_xml_text(value));
        }
        return {};
    }

    Result<void> optional_text(loia::StrView name, const OptionalText &value) {
        if (!value) return {};
        return text(loia::String(name), value->view());
    }

    // The position of a token in the kind's closed vocabulary; an empty token takes the field's fallback.
    Result<loia::i64> index(loia::StrView kind, loia::StrView field, loia::StrView token, loia::StrView label) const {
        loia::String valid_tokens;
        for (const auto &spec : mark_vocabulary()) {
            if (spec.kind != kind) continue;
            for (const auto &entry : spec.fields) {
                if (entry.name != field) continue;
                const auto wanted = token.empty() ? entry.fallback : token;
                for (loia::usize i = 0; i < entry.tokens.size(); ++i) {
                    if (entry.tokens[i] == wanted) return static_cast<loia::i64>(i);
                    if (!valid_tokens.empty()) valid_tokens += ", ";
                    valid_tokens += entry.tokens[i];
                }
            }
        }
        if (!valid_tokens.empty()) {
            return invalid(loia::format("invalid {} {} '{}'; expected one of: {}", label, field, token, valid_tokens), Reason::MARK_TOKEN);
        }
        return invalid(loia::format("invalid {} {}", label, field), Reason::MARK_TOKEN);
    }

    Result<void> hook(loia::StrView name, loia::StrView kind, loia::StrView field, const OptionalText &token) {
        if (!token) return {};
        auto found = index(kind, field, *token, kind);
        if (!found) return loia::Unexpected(found.error());
        props.emplace_back(loia::String(name), Enum{loia::format("{}", *found + 1)});
        return {};
    }

    Result<void> finish(bool scoped) {
        for (const auto &prop : op.props) props.push_back(prop);
        if (!scoped) return {};
        switch (op.mark.scope) {
            case MarkScope::INSTRUMENT: break; // The engine's own assignment.
            case MarkScope::STAFF: props.emplace_back("voiceAssignment", Enum{"allInStaff"}); break;
            case MarkScope::VOICE: props.emplace_back("voiceAssignment", Enum{"currentVoiceOnly"}); break;
            case MarkScope::SYSTEM: return invalid("scope must be instrument, staff or voice");
        }
        return {};
    }
};

Result<Target> endpoint(const EditContext &context, const loia::Optional<Ref> &ref, const MarkAnchor *anchor, loia::StrView field,
                        Selector selector = Selector::POSITION) {
    if (ref) return context.target(*ref, field, selector);
    if (anchor) return context.target(*anchor, field, selector);
    return invalid(loia::format("the mark requires {}", field));
}

Result<Target> point(const EditContext &context, const AddMark &op, loia::StrView kind, Selector selector = Selector::POSITION) {
    if (op.end || op.mark.end) return invalid(loia::format("{} has one anchor and no end", kind));
    return endpoint(context, op.start, &op.mark.start, "anchor", selector);
}

Result<Step> line(EditContext &context, const AddMark &op, loia::StrView kind, MarkProps props, bool scoped = false) {
    const auto name = spanner_name(kind);
    if (auto done = props.finish(scoped); !done) return loia::Unexpected(done.error());
    const auto *last = op.mark.end ? &*op.mark.end : nullptr;
    if (!op.end && !last) return invalid(loia::format("{} requires start and end", kind));
    const bool glissando = name == "Glissando";
    const auto selector = [&](const loia::Optional<Ref> &ref) {
        return glissando && ref && loia::holds_alternative<ElementAt>(*ref) ? Selector::NOTE : Selector::POSITION;
    };
    auto start = endpoint(context, op.start, &op.mark.start, "start", selector(op.start));
    if (!start) return loia::Unexpected(start.error());
    // A measure as the end carries a segment line through that measure's trailing edge.
    const bool to_bar_end = op.end ? loia::holds_alternative<MeasureIndex>(*op.end) : last->bar_end;
    auto end = !to_bar_end ? endpoint(context, op.end, last, "end", selector(op.end)) :
               op.end      ? context.target(*op.end, "end", Selector::MEASURE) :
                             context.target(Ref{last->at.measure}, "end", Selector::MEASURE);
    if (!end) return loia::Unexpected(end.error());
    return prepare_spanner(context, name, loia::move(*start), loia::move(*end), props.props, to_bar_end);
}

Result<Step> paired_tremolo(EditContext &context, const AddMark &op, TremoloType type) {
    if (!op.end && !op.mark.end) return invalid("tremolo requires start and end");
    auto start = endpoint(context, op.start, &op.mark.start, "start", Selector::CHORD);
    if (!start) return loia::Unexpected(start.error());
    auto end = endpoint(context, op.end, op.mark.end ? &*op.mark.end : nullptr, "end", Selector::CHORD);
    if (!end) return loia::Unexpected(end.error());
    auto checked = settings(op.props, "TremoloTwoChord");
    if (!checked) return loia::Unexpected(checked.error());
    return [first = *start, last = *end, type, props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto chord = [&](const Target &target) -> Result<Chord *> {
            engrave::score::EngravingObject *object = nullptr;
            if (target.is_position()) {
                auto found = context.chord_rest_at(target);
                if (!found) return loia::Unexpected(found.error());
                object = *found;
            } else {
                auto found = context.object(target);
                if (!found) return loia::Unexpected(found.error());
                object = *found;
            }
            if (!object->is_chord()) return rejected("a paired tremolo needs principal chords");
            auto *item = engrave::score::to_chord(object);
            if (item->is_grace() || item->tremolo_single_chord() || item->tremolo_two_chord())
                return rejected("a paired tremolo needs principal chords without tremolos");
            return item;
        };
        auto a = chord(first);
        if (!a) return loia::Unexpected(a.error());
        auto b = chord(last);
        if (!b) return loia::Unexpected(b.error());
        auto *from = *a;
        auto *to = *b;
        if (from->score() != to->score() || from->measure() != to->measure() || from->track() != to->track() ||
            from->end_tick() != to->tick() || from->tuplet() != to->tuplet() || from->ticks() != to->ticks() ||
            from->actual_ticks() != to->actual_ticks() || from->duration_type() != to->duration_type() ||
            !from->duration_type().shift(-1).is_valid())
            return rejected("a tremolo needs consecutive equal-duration chords in one track, measure and tuplet");
        for (const auto *s : from->measure()->segments_view(SegmentType::CHORD_REST).from(from->segment()->seg_index() + 1)) {
            if (s->tick() >= to->tick()) break;
            if (s->element(from->track())) return rejected("a tremolo needs consecutive chords");
        }
        auto *pair = Factory::create_tremolo_two_chord(from);
        pair->set_track(from->track());
        pair->set_chords(from, to);
        pair->set_tremolo_type(type);
        for (const auto &setting : props) set_setting(*pair, setting);
        from->score()->add_element_linked(pair);
        context.created(pair);
        return {};
    };
}

// Where a barline goes: its measure, an offset when it is not the end barline, and one staff or all of them.
struct BarlineAt {
    Target measure;
    loia::Optional<Fraction> offset;
    loia::Optional<loia::i32> staff;
};

Result<BarlineAt> barline_at(const EditContext &context, const AddMark &op) {
    if (op.end || op.mark.end) return invalid("barline has one anchor and no end");
    Ref measure = op.mark.start.at.measure;
    BarlineAt at;
    if (!op.start) {
        const auto &named = op.mark.start.at;
        at.offset = named.offset;
        if (named.staff >= 0) at.staff = named.staff;
    } else if (const auto *index = loia::get_if<MeasureIndex>(&*op.start)) {
        measure = *index;
    } else if (const auto *position = loia::get_if<ElementAt>(&*op.start)) {
        if (position->note_index || position->pitch || position->type || position->index || position->at.staff < 0)
            return invalid("invalid barline anchor");
        measure = position->at.measure;
        if (position->offset_explicit) at.offset = position->at.offset;
        if (position->staff_explicit) at.staff = position->at.staff;
    } else {
        return invalid("a barline anchor must be a measure index or an element position");
    }
    auto target = context.target(measure, "anchor", Selector::MEASURE);
    if (!target) return loia::Unexpected(target.error());
    at.measure = loia::move(*target);
    return at;
}

// Barline appearance is independent of repeat playback. The editor's drop
// operation also changes repeat flags, so update the authored items directly.
Result<Step> barline(EditContext &context, const AddMark &op, const BarlineMark &mark) {
    auto at = barline_at(context, op);
    if (!at) return loia::Unexpected(at.error());
    auto parsed = parse_barline_type(mark.subtype);
    if (!parsed) return loia::Unexpected(parsed.error());
    auto checked = settings(op.props, "BarLine");
    if (!checked) return loia::Unexpected(checked.error());
    auto type = *parsed;
    auto repeat = [](BarLineType value) {
        return value == BarLineType::START_REPEAT || value == BarLineType::END_REPEAT || value == BarLineType::END_START_REPEAT;
    };
    if (repeat(type)) return invalid("set repeats on the measure barlines", Reason::REPEAT_BARLINE_VIA_MARK);
    if (auto override_type = take_barline_type(*checked)) {
        type = *override_type;
        if (repeat(type)) return invalid("set repeats on the measure barlines", Reason::REPEAT_BARLINE_VIA_MARK);
    }
    return [at = loia::move(*at), type, props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto object = context.object(at.measure);
        if (!object) return loia::Unexpected(object.error());
        if (!(*object)->is_measure()) return invalid("anchor: a measure is required");
        auto *measure = engrave::score::to_measure(*object);
        auto *score = measure->score();
        const auto offset = at.offset ? to_reduced_engine_fraction(*at.offset) : loia::Optional{measure->ticks()};
        if (!offset || offset->numerator() <= 0 || *offset > measure->ticks())
            return invalid("a barline needs a positive offset within the measure");
        const auto tick = measure->tick() + *offset;
        if (!to_reduced_engine_fraction({tick.numerator64(), tick.denominator64()}))
            return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                          .message = "the barline offset produces an unrepresentable score position",
                                          .reason = Reason::UNREPRESENTABLE_TIME});
        const auto kind = *offset == measure->ticks() ? SegmentType::END_BAR_LINE : SegmentType::BAR_LINE;
        const auto first = at.staff ? static_cast<loia::usize>(*at.staff) : 0;
        if (first >= score->nstaves()) return rejected("barline staff outside the score");
        const auto last = at.staff ? first + 1 : score->nstaves();
        loia::FlatSet<engrave::score::Staff *> visited;
        for (auto i = first; i < last; ++i) {
            auto *staff = score->staff(i);
            if (visited.contains(staff)) continue;
            engrave::score::BarLine *source = nullptr;
            for (auto *peer : staff->staff_list()) {
                if (!visited.insert(peer).second) continue;
                auto *bar = peer->score()->tick2measure(measure->tick());
                if (!bar || bar->tick() != measure->tick()) continue;
                const auto track = engrave::score::staff2track(peer->idx());
                auto *segment = bar->ensure_segment_r(kind, *offset);
                auto *line = engrave::score::to_bar_line(segment->element(track));
                if (!line) {
                    line = Factory::create_bar_line(segment);
                    line->set_track(track);
                    line->set_span_staff(peer->bar_line_span());
                    line->set_span_from(peer->bar_line_from());
                    line->set_span_to(peer->bar_line_to());
                    line->set_bar_line_type(type);
                    line->set_generated(false);
                    peer->score()->add_element_tracked(line);
                } else {
                    mutate_local_barline(*line, type, false);
                }
                if (!source)
                    source = line;
                else if (!line->has_links())
                    engrave::score::mutate_link_objects(line, source);
                change_settings(*line, props);
                if (peer->score() == score) context.created(line);
            }
        }
        return {};
    };
}

// An item Add creates at the mark's anchor.
Result<Step> add(EditContext &context, const AddMark &op, loia::StrView kind, loia::StrView type, MarkProps props, bool scoped = false,
                 ArticulationTextType text_type = ArticulationTextType::NO_TEXT, bool singleton = false) {
    if (auto done = props.finish(scoped); !done) return loia::Unexpected(done.error());
    auto anchor = point(context, op, kind);
    if (!anchor) return loia::Unexpected(anchor.error());
    return prepare_add(context, loia::move(*anchor), type, props.props, text_type, singleton && !op.stack, op.mark.scope);
}

struct Preparer {
    EditContext &context;
    const AddMark &op;

    Result<Step> operator()(const DynamicMark &mark) const {
        if (mark.value.empty()) return invalid("dynamic needs a value");
        MarkProps props{op};
        const bool known = TConv::dynamic_valid(mark.value);
        props.props.emplace_back("DYNAMIC_TYPE", Enum{known ? mark.value : loia::String("other-dynamics")});
        if (!known || mark.custom_text) {
            if (auto text = props.text("text", mark.custom_text.value_or(mark.value).view()); !text) return loia::Unexpected(text.error());
        }
        return add(context, op, "dynamic", "Dynamic", loia::move(props), true, ArticulationTextType::NO_TEXT, true);
    }

    Result<Step> operator()(const FermataMark &mark) const {
        MarkProps props{op};
        props.props.emplace_back("symbol",
                                 Enum{loia::String(mark_symbol(mark.symbol.empty() ? "fermataAbove" : mark.symbol.view(), true))});
        return add(context, op, "fermata", "Fermata", loia::move(props), false, ArticulationTextType::NO_TEXT, true);
    }

    Result<Step> operator()(const HarmonyMark &mark) const { return text("harmony", "Harmony", mark.text, false, true); }

    Result<Step> operator()(const TextMark &mark) const {
        switch (mark.kind) {
            case TextMark::Kind::EXPRESSION: return text("text", "Expression", mark.text, true, false);
            case TextMark::Kind::STAFF: return text("text", "StaffText", mark.text, false, false);
            case TextMark::Kind::SYSTEM: return text("text", "SystemText", mark.text, false, false);
            case TextMark::Kind::REHEARSAL: return text("text", "RehearsalMark", mark.text, false, true);
        }
        return invalid("unknown text kind");
    }

    Result<Step> operator()(const ArticulationMark &mark) const {
        if (mark.symbol.empty()) return invalid("an articulation or ornament needs a symbol");
        MarkProps props{op};
        const auto text_type = mark.ornament ? ArticulationTextType::NO_TEXT : TConv::from_xml(mark.symbol, ArticulationTextType::NO_TEXT);
        if (text_type == ArticulationTextType::NO_TEXT)
            props.props.emplace_back("symbol", Enum{loia::String(mark_symbol(mark.symbol, false))});
        return add(context, op, mark.ornament ? "ornament" : "articulation", mark.ornament ? "Ornament" : "Articulation", loia::move(props),
                   false, text_type);
    }

    Result<Step> operator()(const LyricMark &mark) const {
        auto anchor = point(context, op, "lyric");
        if (!anchor) return loia::Unexpected(anchor.error());
        const LyricOptions options{mark.verse, mark.syllabic.empty() ? OptionalText{} : OptionalText{mark.syllabic}, mark.melisma_ticks};
        return prepare_lyric(context, loia::move(*anchor), mark.text, options, op.props, op.rich);
    }

    Result<Step> operator()(const ArpeggioMark &mark) const {
        MarkProps props{op};
        auto index = props.index("arpeggio", "subtype", mark.subtype, "arpeggio");
        if (!index) return loia::Unexpected(index.error());
        props.props.emplace_back("ARPEGGIO_TYPE", *index);
        return add(context, op, "arpeggio", "Arpeggio", loia::move(props));
    }

    Result<Step> operator()(const TremoloMark &mark) const {
        if (mark.subtype.empty()) return invalid("tremolo needs a subtype");
        const auto type = TConv::from_xml(mark.subtype, TremoloType::INVALID_TREMOLO);
        if (type == TremoloType::INVALID_TREMOLO) return invalid("unknown tremolo subtype", Reason::MARK_TOKEN);
        if (engrave::score::is_tremolo_two_chord(type)) return paired_tremolo(context, op, type);
        MarkProps props{op};
        props.props.emplace_back("TREMOLO_TYPE", loia::i64(type));
        return add(context, op, "tremolo", "TremoloSingleChord", loia::move(props));
    }

    Result<Step> operator()(const ClefMark &mark) const {
        auto anchor = point(context, op, "clef");
        if (!anchor) return loia::Unexpected(anchor.error());
        return prepare_clef(context, loia::move(*anchor), mark.clef, op.props);
    }

    Result<Step> operator()(const BarlineMark &mark) const { return barline(context, op, mark); }

    Result<Step> operator()(const SlurMark &mark) const {
        MarkProps props{op};
        if (mark.direction) {
            if (*mark.direction != "up" && *mark.direction != "down") return invalid("invalid slur direction", Reason::MARK_TOKEN);
            props.props.emplace_back(loia::String(mark_names().slur_direction), Enum{*mark.direction});
        }
        return line(context, op, "slur", loia::move(props));
    }

    Result<Step> operator()(const HairpinMark &mark) const {
        MarkProps props{op};
        auto index = props.index("hairpin", "subtype", mark.subtype, "hairpin");
        if (!index) return loia::Unexpected(index.error());
        props.props.emplace_back("HAIRPIN_TYPE", *index);
        if (mark.niente) props.props.emplace_back(loia::String(mark_names().circled_tip), true);
        if (auto texts = line_texts(props, mark.begin_text, mark.continue_text, {}); !texts) return loia::Unexpected(texts.error());
        return line(context, op, "hairpin", loia::move(props), true);
    }

    Result<Step> operator()(const GlissandoMark &mark) const {
        MarkProps props{op};
        auto index = props.index("glissando", "subtype", mark.subtype, "glissando");
        if (!index) return loia::Unexpected(index.error());
        props.props.emplace_back("GLISS_TYPE", Enum{*index ? "1" : "0"});
        if (auto text = props.optional_text(mark_names().glissando_text, mark.text); !text) return loia::Unexpected(text.error());
        return line(context, op, "glissando", loia::move(props));
    }

    Result<Step> operator()(const TrillMark &mark) const {
        MarkProps props{op};
        auto index = props.index("trill", "subtype", mark.subtype, "Trill");
        if (!index) return loia::Unexpected(index.error());
        props.props.emplace_back("TRILL_TYPE", *index);
        return line(context, op, "trill", loia::move(props));
    }

    Result<Step> operator()(const OttavaMark &mark) const {
        MarkProps props{op};
        auto index = props.index("ottava", "subtype", mark.subtype, "Ottava");
        if (!index) return loia::Unexpected(index.error());
        props.props.emplace_back("OTTAVA_TYPE", *index);
        if (auto texts = line_texts(props, mark.begin_text, mark.continue_text, mark.end_text); !texts)
            return loia::Unexpected(texts.error());
        return line(context, op, "ottava", loia::move(props));
    }

    Result<Step> operator()(const PedalMark &mark) const { return text_line("pedal", mark); }

    Result<Step> operator()(const TextLineMark &mark) const { return text_line("text_line", mark); }

    Result<Step> operator()(const OtherLineMark &mark) const {
        return loia::Unexpected(Error{ErrorCode::UNSUPPORTED, loia::format("a {} line is read-only", mark.type)});
    }

private:
    Result<Step> text(loia::StrView kind, loia::StrView type, const loia::String &value, bool scoped, bool singleton) const {
        if (value.empty()) return invalid("text is required");
        MarkProps props{op};
        if (auto set = props.text("text", value.view()); !set) return loia::Unexpected(set.error());
        return add(context, op, kind, type, loia::move(props), scoped, ArticulationTextType::NO_TEXT, singleton);
    }

    static Result<void> line_texts(MarkProps &props, const OptionalText &begin, const OptionalText &middle, const OptionalText &end) {
        if (auto set = props.optional_text(mark_names().begin_text, begin); !set) return set;
        if (auto set = props.optional_text(mark_names().continue_text, middle); !set) return set;
        return props.optional_text(mark_names().end_text, end);
    }

    // A read reports the texts and hooks a line shows, its style's own among them. Writing those back
    // must not pin them, so a field that already matches a fresh line of the kind is left to the style.
    template <class Line>
    Result<Step> text_line(loia::StrView kind, Line mark) const {
        auto &master = context.master();
        engrave::score::OwnedPtr<engrave::score::EngravingItem> fresh(
            Factory::create_item(TConv::from_xml(spanner_name(kind), engrave::score::ElementType::INVALID), master.dummy()));
        const auto &shown = static_cast<const engrave::score::TextLineBase &>(*fresh);
        const auto keep_style = [&](OptionalText &field, loia::String styled) {
            if (!op.rich && field && engrave::score::rich_to_plain(styled.view(), &master) == *field) field.reset();
        };
        keep_style(mark.begin_text, shown.begin_text());
        keep_style(mark.continue_text, shown.continue_text());
        keep_style(mark.end_text, shown.end_text());
        MarkProps props{op};
        if (auto texts = line_texts(props, mark.begin_text, mark.continue_text, mark.end_text); !texts)
            return loia::Unexpected(texts.error());
        const auto hook = [&](loia::StrView name, loia::StrView field, const OptionalText &token,
                              engrave::score::HookType styled) -> Result<void> {
            if (!token) return {};
            const auto found = props.index(kind, field, *token, kind);
            if (found && *found == loia::i64(styled) - 1) return {};
            return props.hook(name, kind, field, token);
        };
        if (auto set = hook(mark_names().begin_hook, "begin_hook", mark.begin_hook, shown.begin_hook_type()); !set)
            return loia::Unexpected(set.error());
        if (auto set = hook(mark_names().end_hook, "end_hook", mark.end_hook, shown.end_hook_type()); !set)
            return loia::Unexpected(set.error());
        return line(context, op, kind, loia::move(props));
    }
};
} // namespace

Result<Step> prepare(EditContext &context, const AddMark &op) { return loia::visit(Preparer{context, op}, op.mark.body); }

} // namespace engrave::api
