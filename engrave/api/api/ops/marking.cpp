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
using engrave::score::Pid;
using engrave::score::SegmentType;
using engrave::score::TConv;
using engrave::score::TremoloType;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

loia::Optional<loia::i64> hairpin_index(loia::StrView name) {
    for (int i = 0; i <= int(engrave::score::HairpinType::DIM_LINE); ++i)
        if (hairpin_token(engrave::score::HairpinType(i)) == name) return i;
    return loia::nullopt;
}

loia::StrView text_name(loia::StrView kind) {
    if (kind == "expression") return "Expression";
    if (kind == "staff_text") return "StaffText";
    if (kind == "system_text") return "SystemText";
    if (kind == "rehearsal_mark") return "RehearsalMark";
    return {};
}

Result<void> expand(AddMarking &mark) {
    const auto implied = [&](loia::StrView field) { return invalid(loia::format("'{}' already implies '{}'", mark.type, field)); };
    const auto type = mark.type;
    if (TConv::dynamic_valid(type)) {
        if (mark.value) return implied("value");
        mark.value = type;
        mark.type = "dynamic";
    } else if (hairpin_index(type)) {
        if (mark.subtype) return implied("subtype");
        mark.subtype = type;
        mark.type = "hairpin";
    } else if (!text_name(type).empty()) {
        if (mark.kind) return implied("kind");
        mark.kind = type;
        mark.type = "text";
    } else if (mark_symbol(type, false) != type && (type != "trill" || mark.anchor)) {
        if (mark.symbol) return implied("symbol");
        mark.symbol = type;
        mark.type = mark_symbol(type, false).starts_with("ornament") ? "ornament" : "articulation";
    }
    return {};
}

Result<loia::String> marking_xml_text(loia::StrView text, bool rich) {
    if (rich) {
        if (!engrave::base::is_valid_xml_fragment(text)) return invalid("rich text must be a valid XML fragment");
        return loia::String(text);
    }
    return engrave::score::TextBase::plain_to_xml_text(text);
}

Result<void> check_fields(const AddMarking &mark, loia::StrView line, bool paired) {
    const auto &type = mark.type;
    const bool endpoints = !line.empty() || paired;
    const bool clef = type == "clef";
    const bool lyric = type == "lyric";
    const bool articulation = type == "articulation" || type == "ornament";
    const bool subtype = clef || type == "arpeggio" || type == "tremolo" || type == "barline" || line == "HairPin" || line == "Ottava" ||
                         line == "Trill" || line == "Glissando";
    const bool text =
        type == "dynamic" || type == "text" || type == "harmony" || type == "tempo" || lyric || line == "Glissando" || line == "TextLine";

    struct Field {
        loia::StrView name;
        bool present;
        bool allowed;
    };

    const Field fields[] = {{"anchor", mark.anchor.has_value(), !endpoints},
                            {"start", mark.start.has_value(), endpoints},
                            {"end", mark.end.has_value(), endpoints},
                            {"value", mark.value.has_value(), type == "dynamic" || clef},
                            {"symbol", mark.symbol.has_value(), articulation || type == "fermata"},
                            {"ornament", mark.ornament.has_value(), articulation},
                            {"kind", mark.kind.has_value(), type == "text"},
                            {"scope", mark.scope.has_value(),
                             type == "dynamic" || line == "HairPin" || (type == "text" && mark.kind && *mark.kind == "expression")},
                            {"subtype", mark.subtype.has_value(), subtype},
                            {"text", mark.text.has_value(), text},
                            {"rich", mark.rich, text},
                            {"clef", mark.clef.has_value(), clef},
                            {"verse", mark.verse.has_value(), lyric},
                            {"syllabic", mark.syllabic.has_value(), lyric},
                            {"melisma", mark.melisma.has_value(), lyric}};
    for (const auto &field : fields) {
        if (!field.present || field.allowed) continue;
        if (field.name == "value" && subtype) return invalid(loia::format("{} uses 'subtype', not 'value'", type));
        if (field.name == "anchor") return invalid(loia::format("{} uses 'start' and 'end', not 'anchor'", type));
        if (field.name == "start" || field.name == "end") return invalid(loia::format("{} uses 'anchor', not '{}'", type, field.name));
        return invalid(loia::format("unexpected field '{}' for {}", field.name, type));
    }
    if (type == "ornament" && !mark.ornament.value_or(true)) return invalid("ornament cannot set 'ornament' to false");
    if (clef && int(mark.clef.has_value()) + int(mark.value.has_value()) + int(mark.subtype.has_value()) != 1)
        return invalid("clef requires exactly one of 'clef', 'value' or 'subtype'");
    if (endpoints && (!mark.start || !mark.end)) return invalid(loia::format("{} requires start and end", type));
    if (!endpoints && !mark.anchor) return invalid(loia::format("{} requires anchor", type));
    return {};
}

void append_overrides(Props &props, const AddMarking &mark) {
    for (const auto &prop : mark.props) props.push_back(prop);
}

Result<Step> prepare_line(EditContext &context, const AddMarking &mark, loia::StrView name) {
    Props props;
    if (name == "HairPin") {
        auto index = hairpin_index(mark.subtype.value_or("crescendo"));
        if (!index) return invalid("invalid hairpin subtype");
        props.emplace_back("HAIRPIN_TYPE", *index);
    } else if (name == "Glissando") {
        const auto subtype = mark.subtype.value_or("straight");
        if (subtype != "straight" && subtype != "wavy") return invalid("invalid glissando subtype");
        props.emplace_back("GLISS_TYPE", Enum{subtype == "straight" ? "0" : "1"});
        if (mark.text) {
            auto xml = marking_xml_text(mark.text->view(), mark.rich);
            if (!xml) return loia::Unexpected(xml.error());
            props.emplace_back("GLISS_TEXT", loia::move(*xml));
        }
    } else if (name == "Trill" || name == "Ottava") {
        const bool trill = name == "Trill";
        const auto subtype = mark.subtype.value_or(trill ? "trill" : "8va");
        int i = 0;
        const int count = trill ? 4 : 6;
        for (; i < count; ++i) {
            const auto token = trill ? TConv::to_xml(engrave::score::TrillType(i)) :
                                       loia::StrView(engrave::score::Ottava::ottava_type_name(engrave::score::OttavaType(i)));
            if (token == subtype) break;
        }
        if (i == count) return invalid(loia::format("invalid {} subtype", name));
        props.emplace_back(trill ? "TRILL_TYPE" : "OTTAVA_TYPE", loia::i64(i));
    }
    if (mark.text && name == "TextLine") {
        auto xml = marking_xml_text(mark.text->view(), mark.rich);
        if (!xml) return loia::Unexpected(xml.error());
        props.emplace_back(loia::String(name_of(Pid::BEGIN_TEXT)), loia::move(*xml));
    }
    append_overrides(props, mark);
    if (loia::holds_alternative<MeasureIndex>(*mark.end))
        return prepare(context, AddSpannerToBarEnd{loia::String(name), *mark.start, {*mark.end}, loia::move(props)});
    return prepare(context, AddSpanner{loia::String(name), *mark.start, *mark.end, loia::move(props)});
}

Result<Step> paired_tremolo(EditContext &context, const AddMarking &mark, TremoloType type) {
    auto start = context.target(*mark.start, "start", Selector::CHORD);
    if (!start) return loia::Unexpected(start.error());
    auto end = context.target(*mark.end, "end", Selector::CHORD);
    if (!end) return loia::Unexpected(end.error());
    auto checked = settings(mark.props, "TremoloTwoChord");
    if (!checked) return loia::Unexpected(checked.error());
    return [first = *start, last = *end, type, props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto chord = [&](const Target &target) -> Result<Chord *> {
            auto object = context.object(target);
            if (!object) return loia::Unexpected(object.error());
            if (!(*object)->is_chord()) return rejected("a paired tremolo needs principal chords");
            auto *item = engrave::score::to_chord(*object);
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
        for (auto *s = from->segment()->next(SegmentType::CHORD_REST); s && s->tick() < to->tick(); s = s->next(SegmentType::CHORD_REST))
            if (s->element(from->track())) return rejected("a tremolo needs consecutive chords");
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

// Barline appearance is independent of repeat playback. The editor's drop
// operation also changes repeat flags, so update the authored items directly.
Result<Step> barline(EditContext &context, const AddMarking &mark) {
    ElementAt at;
    if (const auto *index = loia::get_if<MeasureIndex>(&*mark.anchor))
        at.at.measure = *index;
    else if (const auto *position = loia::get_if<ElementAt>(&*mark.anchor))
        at = *position;
    else
        return invalid("a barline anchor must be a measure index or an element position");
    if (at.note_index || at.pitch || at.type || at.index || at.at.staff < 0) return invalid("invalid barline anchor");
    auto target = context.target(at.at.measure, "anchor", Selector::MEASURE);
    if (!target) return loia::Unexpected(target.error());
    auto parsed = property_value(Pid::BARLINE_TYPE, Enum{mark.subtype.value_or("normal")});
    if (!parsed) return loia::Unexpected(parsed.error());
    auto checked = settings(mark.props, "BarLine");
    if (!checked) return loia::Unexpected(checked.error());
    auto type = parsed->value<BarLineType>();
    auto repeat = [](BarLineType value) {
        return value == BarLineType::START_REPEAT || value == BarLineType::END_REPEAT || value == BarLineType::END_START_REPEAT;
    };
    if (repeat(type)) return invalid("use SetRepeatBarlines for repeats");
    for (auto it = checked->begin(); it != checked->end(); ++it) {
        if (it->pid != Pid::BARLINE_TYPE) continue;
        type = it->value.value<BarLineType>();
        if (repeat(type)) return invalid("use SetRepeatBarlines for repeats");
        checked->erase(it);
        break;
    }
    return [target = *target, at, type, props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto object = context.object(target);
        if (!object) return loia::Unexpected(object.error());
        auto *measure = engrave::score::to_measure(*object);
        auto *score = measure->score();
        const auto offset = at.offset_explicit ? to_reduced_engine_fraction(at.at.offset) : loia::Optional{measure->ticks()};
        if (!offset || offset->numerator() <= 0 || *offset > measure->ticks())
            return invalid("a barline needs a positive offset within the measure");
        const auto tick = measure->tick() + *offset;
        if (!to_reduced_engine_fraction({tick.numerator64(), tick.denominator64()}))
            return invalid("the barline offset produces an unrepresentable score tick");
        const auto kind = *offset == measure->ticks() ? SegmentType::END_BAR_LINE : SegmentType::BAR_LINE;
        const auto first = at.staff_explicit ? static_cast<loia::usize>(at.at.staff) : 0;
        if (first >= score->nstaves()) return rejected("barline staff outside the score");
        const auto last = at.staff_explicit ? first + 1 : score->nstaves();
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
                    engrave::score::mutate_property(line, Pid::GENERATED, false);
                    engrave::score::mutate_property(line, Pid::BARLINE_TYPE, PropertyValue::from_value(type));
                    engrave::score::mutate_property(line, Pid::GENERATED, false);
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
} // namespace

Result<Step> prepare(EditContext &context, const AddMarking &op) {
    auto mark = op;
    if (auto valid = expand(mark); !valid) return loia::Unexpected(valid.error());
    const auto &type = mark.type;
    const auto line = spanner_name(type);
    auto tremolo = TremoloType::INVALID_TREMOLO;
    if (type == "tremolo") {
        if (!mark.subtype) return invalid("tremolo needs a subtype");
        tremolo = TConv::from_xml(*mark.subtype, tremolo);
        if (tremolo == TremoloType::INVALID_TREMOLO) return invalid("unknown tremolo subtype");
    }
    const bool paired = engrave::score::is_tremolo_two_chord(tremolo);
    if (auto valid = check_fields(mark, line, paired); !valid) return loia::Unexpected(valid.error());
    if (mark.scope) {
        loia::String assignment;
        if (*mark.scope == "instrument")
            assignment = "allInInstrument";
        else if (*mark.scope == "staff")
            assignment = "allInStaff";
        else if (*mark.scope == "voice")
            assignment = "currentVoiceOnly";
        else
            return invalid("scope must be instrument, staff or voice");
        mark.props.emplace_back("voiceAssignment", Enum{loia::move(assignment)});
    }
    if (!line.empty()) return prepare_line(context, mark, line);
    if (paired) return paired_tremolo(context, mark, tremolo);
    if (type == "barline") return barline(context, mark);
    if (type == "clef" || type == "lyric" || type == "tempo") {
        auto target = context.target(*mark.anchor, "anchor", Selector::POSITION);
        if (!target) return loia::Unexpected(target.error());
        if (type == "clef") {
            const auto &name = mark.clef ? *mark.clef : mark.value ? *mark.value : *mark.subtype;
            return prepare_clef(context, *target, name, mark.props);
        }
        if (type == "tempo") {
            if (!mark.text || mark.text->empty()) return invalid("tempo needs text");
            if (mark.rich && !engrave::base::is_valid_xml_fragment(mark.text->view()))
                return invalid("rich text must be a valid XML fragment");
            auto checked = settings(mark.props, "Tempo");
            if (!checked) return loia::Unexpected(checked.error());
            return [target = *target, text = *mark.text, rich = mark.rich,
                    props = loia::move(*checked)](EditContext &context) -> Result<void> {
                engrave::score::Segment *segment = nullptr;
                if (target.is_position()) {
                    const auto at = context.position(target);
                    if (!at) return loia::Unexpected(at.error());
                    const auto found = context.segment(*at, target, false);
                    if (!found) return loia::Unexpected(found.error());
                    if (!(*found)->is_chord_rest_type()) return invalid("anchor: a ChordRest segment is required");
                    segment = *found;
                } else {
                    const auto found = context.chord_rest_at(target);
                    if (!found) return loia::Unexpected(found.error());
                    segment = (*found)->segment();
                }
                auto *tempo = Factory::create_tempo_text(segment);
                auto guard = loia::make_defer([tempo] { delete tempo; });
                tempo->set_track(0);
                tempo->set_follow_text(true);
                if (rich) {
                    if (auto ok = tempo->set_rich_text(engrave::score::RichText{text.view()}); !ok)
                        return loia::Unexpected(loia::move(ok.error()));
                } else {
                    tempo->set_plain_text(engrave::score::PlainText{text.view()});
                }
                for (const Setting &setting : props) set_setting(*tempo, setting);
                engrave::score::Score *score = segment->score();
                guard.dismiss();
                score->add_element_linked(tempo);
                if (auto warning = tempo->update_tempo_with_diagnostic()) {
                    context.warn(loia::move(warning->message));
                }
                context.created(tempo);
                return {};
            };
        }
        if (!mark.text) return invalid("lyric needs text");
        return prepare_lyric(context, *target, *mark.text, {mark.verse, mark.syllabic, mark.melisma}, mark.props, mark.rich);
    }

    Add add{*mark.anchor};
    auto text_type = ArticulationTextType::NO_TEXT;
    if (type == "dynamic") {
        if (!mark.value || mark.value->empty()) return invalid("dynamic needs a value");
        add.type = "Dynamic";
        const bool known = TConv::dynamic_valid(*mark.value);
        add.props.emplace_back("DYNAMIC_TYPE", Enum{known ? *mark.value : loia::String("other-dynamics")});
        if (!known || mark.text) {
            auto xml = marking_xml_text(mark.text.value_or(*mark.value).view(), mark.rich);
            if (!xml) return loia::Unexpected(xml.error());
            add.props.emplace_back("text", loia::move(*xml));
        }
    } else if (type == "articulation" || type == "ornament" || type == "fermata") {
        const bool fermata = type == "fermata";
        const bool ornament = type == "ornament" || mark.ornament.value_or(false);
        if (!fermata && !mark.symbol) return invalid("an articulation or ornament needs a symbol");
        add.type = fermata ? "Fermata" : ornament ? "Ornament" : "Articulation";
        const auto symbol = mark.symbol.value_or("fermataAbove");
        if (!fermata && !ornament) text_type = TConv::from_xml(symbol, ArticulationTextType::NO_TEXT);
        if (text_type == ArticulationTextType::NO_TEXT) add.props.emplace_back("symbol", Enum{loia::String(mark_symbol(symbol, fermata))});
    } else if (type == "text" || type == "harmony") {
        if (!mark.text || mark.text->empty()) return invalid("text is required");
        add.type = type == "harmony" ? loia::String("Harmony") : loia::String(text_name(mark.kind.value_or("staff_text")));
        if (add.type.empty()) return invalid("unknown text kind");
        auto xml = marking_xml_text(mark.text->view(), mark.rich);
        if (!xml) return loia::Unexpected(xml.error());
        add.props.emplace_back("text", loia::move(*xml));
    } else if (type == "arpeggio") {
        add.type = "Arpeggio";
        const auto name = mark.subtype.value_or("normal");
        int index = 0;
        while (index < 6 && arpeggio_token(engrave::score::ArpeggioType(index)) != name) ++index;
        if (index == 6) return invalid("invalid arpeggio subtype");
        add.props.emplace_back("ARPEGGIO_TYPE", loia::i64(index));
    } else if (type == "tremolo") {
        add.type = "TremoloSingleChord";
        add.props.emplace_back("TREMOLO_TYPE", loia::i64(tremolo));
    } else {
        return invalid(loia::format("unknown marking type '{}'", type));
    }
    append_overrides(add.props, mark);
    return prepare_add(context, add, text_type);
}
} // namespace engrave::api
