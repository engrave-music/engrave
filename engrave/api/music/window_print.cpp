module engrave;

import loia;
import engrave.api.internal;

namespace engrave {
namespace {

using loia::StrView;

// Escapes backslash, the quote, ASCII controls and the Unicode line breaks NEL, LS and PS, so
// authored text never breaks a line or closes its quotes.
loia::String escape_text(StrView text, char quote = 0) {
    loia::String out;
    out.reserve(text.size());
    for (loia::usize i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        const auto rest = text.substr(i);
        if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else if (c < 0x20 || c == 0x7f) {
            static constexpr char hex[] = "0123456789abcdef";
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 0x0f];
        } else if (c == '\\' || (quote && c == static_cast<unsigned char>(quote))) {
            out += '\\';
            out += static_cast<char>(c);
        } else if (rest.starts_with("\xc2\x85")) {
            out += "\\u0085";
            i += 1;
        } else if (rest.starts_with("\xe2\x80\xa8") || rest.starts_with("\xe2\x80\xa9")) {
            out += rest[2] == '\xa8' ? "\\u2028" : "\\u2029";
            i += 2;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// Authored text is always quoted and escaped, so it can never start a line such as a fake "Bar".
loia::String quote_text(StrView text) { return '"' + escape_text(text, '"') + '"'; }

bool is_token(StrView text) {
    return !text.empty() && loia::all_of(text.begin(), text.end(), [](char c) { return loia::is_ascii_alnum(c) || c == '_'; });
}

Fraction add(Fraction a, Fraction b) {
    const auto common = loia::gcd(a.den, b.den);
    return {a.num * (b.den / common) + b.num * (a.den / common), a.den * (b.den / common)};
}

Fraction multiply(Fraction a, Fraction b) {
    const auto g1 = loia::gcd(a.num, b.den);
    const auto g2 = loia::gcd(b.num, a.den);
    return {(a.num / g1) * (b.num / g2), (a.den / g2) * (b.den / g1)};
}

// "s1v2", "s1" or "" for whichever of the staff and voice indices is set.
loia::String track(int staff, int voice) {
    loia::String out;
    if (staff >= 0) loia::format_to(out, "s{}", staff + 1);
    if (voice >= 0) loia::format_to(out, "v{}", voice + 1);
    return out;
}

void detail(loia::String &label, StrView key, const loia::Optional<loia::String> &text, bool quoted = true) {
    if (text && !text->empty()) loia::format_to(label, " {}={}", key, quoted ? quote_text(*text) : *text);
}

constexpr StrView separator = " \xc2\xb7 ";
constexpr StrView line_heading = "Spanners:";
constexpr StrView volta_heading = "Voltas:";
constexpr loia::usize tail_heading_overhead = line_heading.size() + volta_heading.size() + 1;

struct Formatter {
    bool ids = false;
    loia::i32 first_measure = 0;
    const loia::BTreeMap<ElementId, TupletMusic> *tuplets = nullptr;
    ReadPitchMode pitch_mode = ReadPitchMode::CONCERT;

    loia::String tag(ElementId id) const { return ids ? "#" + to_string(id) : loia::String{}; }

    loia::String tag(const loia::Optional<ElementId> &id) const { return id ? tag(*id) : loia::String{}; }

    // An endpoint's bar is numbered in the selected score even outside the window; -1 means that score lacks the bar.
    static loia::String place(const Position &p) {
        const auto where = track(p.staff, p.voice);
        loia::String bar;
        if (p.measure_index < 0) {
            bar = "?";
        } else if (p.printed_measure >= 0 && p.printed_measure != static_cast<loia::i64>(p.measure_index) + 1) {
            bar = loia::format("b{}(m{})", p.printed_measure, static_cast<loia::i64>(p.measure_index) + 1);
        } else {
            bar = loia::format("{}", static_cast<loia::i64>(p.measure_index) + 1);
        }
        return loia::format("{}@{}{}", bar, format_fraction(p.offset), where.empty() ? loia::String{} : "(" + where + ")");
    }

    const TupletMusic *tuplet(ElementId id) const {
        if (!tuplets) return nullptr;
        const auto it = tuplets->find(id);
        return it == tuplets->end() ? nullptr : &it->second;
    }

    loia::String chord(const loia::Vec<NoteMusic> &notes) const {
        loia::String label;
        for (const auto &note : notes) {
            loia::String token;
            if (const auto *pitch = loia::get_if<PitchedNote>(&note.pitch)) {
                if (pitch_mode == ReadPitchMode::WRITTEN) {
                    token = format_spelled_pitch(pitch->written);
                } else if (pitch_mode == ReadPitchMode::BOTH && !(pitch->concert == pitch->written)) {
                    token = loia::format("{}({})", format_spelled_pitch(pitch->concert), format_spelled_pitch(pitch->written));
                } else {
                    token = format_spelled_pitch(pitch->concert);
                }
            } else {
                token = loia::format("d{}", loia::get<DrumNote>(note.pitch).key);
            }
            if (note.attrs.ghost) token += "(ghost)";
            if (note.attrs.dead) token += "(dead)";
            if (note.attrs.head) loia::format_to(token, "(head={})", *note.attrs.head);
            if (note.incoming) token = (ids ? "~" + tag(note.incoming->tie) + ":" : loia::String("~")) + token;
            token += tag(note.id);
            if (note.outgoing) token += "~" + tag(note.outgoing->tie);
            if (!label.empty()) label += " ";
            label += token;
        }
        return notes.size() > 1 ? "[" + label + "]" : label;
    }

    // Each grace is followed by a space, so the group can lead an event as it is.
    loia::String graces(const loia::Vec<GraceMusic> &group) const {
        loia::String label;
        for (const auto &grace : group) {
            loia::format_to(label, "{}({}:{}){} ", grace_kind_token(grace.kind), chord(grace.notes),
                            format_fraction(grace.written_duration), tag(grace.chord));
        }
        return label;
    }

    loia::String point(const MarkBody &body, const loia::Optional<MarkAnchor> &end) const {
        return loia::visit(
            [&](const auto &mark) -> loia::String {
                using T = loia::remove_cvref_t<decltype(mark)>;
                if constexpr (loia::SameAs<T, DynamicMark>) {
                    auto label = is_token(mark.value) ? mark.value : "dynamic " + quote_text(mark.value);
                    if (mark.custom_text) label += " " + quote_text(*mark.custom_text);
                    return label;
                } else if constexpr (loia::SameAs<T, FermataMark>) {
                    return "fermata(" + mark.symbol + ")";
                } else if constexpr (loia::SameAs<T, HarmonyMark>) {
                    return "harmony " + quote_text(mark.text);
                } else if constexpr (loia::SameAs<T, TextMark>) {
                    return loia::format("{} {}", text_kind_token(mark.kind), quote_text(mark.text));
                } else if constexpr (loia::SameAs<T, ArticulationMark>) {
                    return (mark.ornament ? "ornament(" : "artic(") + mark.symbol + ")";
                } else if constexpr (loia::SameAs<T, LyricMark>) {
                    auto label = loia::format("lyric[{}] {}", static_cast<loia::i64>(mark.verse.value_or(0)) + 1, quote_text(mark.text));
                    if (mark.syllabic != "single") label += " " + mark.syllabic;
                    if (mark.melisma_ticks) label += " melisma=" + format_fraction(*mark.melisma_ticks);
                    return label;
                } else if constexpr (loia::SameAs<T, ArpeggioMark>) {
                    return "arpeggio(" + mark.subtype + ")";
                } else if constexpr (loia::SameAs<T, TremoloMark>) {
                    auto label = "tremolo(" + mark.subtype + ")";
                    if (mark.two_chord && end) label += "-" + place(end->at);
                    return label;
                } else if constexpr (loia::SameAs<T, ClefMark>) {
                    return "clef(" + mark.clef + ")";
                } else if constexpr (loia::SameAs<T, BarlineMark>) {
                    return "barline(" + mark.subtype + ")";
                } else {
                    return {}; // Lines are listed after the bars.
                }
            },
            body);
    }

    // Staff and voice appear only where the scope has them. An instrument-wide mark keeps the staff it is anchored on.
    loia::String mark(const Mark &mark) const {
        const auto &at = mark.start.at;
        loia::String prefix;
        switch (mark.scope) {
            case MarkScope::SYSTEM: break;
            case MarkScope::INSTRUMENT: {
                const auto anchor = track(at.staff, -1);
                prefix = anchor.empty() ? loia::String("inst ") : "inst(" + anchor + ") ";
                break;
            }
            case MarkScope::STAFF: prefix = track(at.staff, -1) + " "; break;
            case MarkScope::VOICE: prefix = track(at.staff, at.voice) + " "; break;
        }
        loia::String grace;
        if (const auto &g = mark.start.grace) grace = loia::format("grace({}:{}) ", g->after ? "after" : "before", g->ordinal + 1);
        return loia::format("{}@{} {}{}{}", prefix, format_fraction(at.offset), grace, point(mark.body, mark.end), tag(mark.id));
    }

    loia::String span(StrView type, StrView subtype, const loia::Optional<ElementId> &id, const Position &start,
                      const Position &end) const {
        const bool continued = start.measure_index >= 0 && start.measure_index < first_measure;
        const auto name = subtype.empty() ? loia::String(type) : loia::format("{}({})", type, subtype);
        return loia::format("{}{}{} {}-{}", continued ? "\xe2\x86\x90" : "", name, tag(id), place(start), place(end));
    }

    loia::String line(const Mark &mark) const {
        const auto label = [&](StrView type, StrView subtype = {}) {
            return span(type, subtype, mark.id, mark.start.at, mark.end ? mark.end->at : mark.start.at);
        };
        return loia::visit(
            [&](const auto &body) -> loia::String {
                using T = loia::remove_cvref_t<decltype(body)>;
                if constexpr (loia::SameAs<T, SlurMark>) {
                    auto out = label("Slur");
                    if (body.direction) out += " " + *body.direction;
                    return out;
                } else if constexpr (loia::SameAs<T, HairpinMark>) {
                    auto out = label("HairPin", body.subtype);
                    if (body.niente) out += " niente";
                    detail(out, "begin_text", body.begin_text);
                    detail(out, "continue_text", body.continue_text);
                    return out;
                } else if constexpr (loia::SameAs<T, GlissandoMark>) {
                    auto out = label("Glissando", body.subtype);
                    detail(out, "text", body.text);
                    return out;
                } else if constexpr (loia::SameAs<T, TrillMark>) {
                    return label("Trill", body.subtype);
                } else if constexpr (loia::SameAs<T, OttavaMark>) {
                    auto out = label("Ottava", body.subtype);
                    detail(out, "begin_text", body.begin_text);
                    detail(out, "continue_text", body.continue_text);
                    detail(out, "end_text", body.end_text);
                    return out;
                } else if constexpr (loia::SameAs<T, PedalMark> || loia::SameAs<T, TextLineMark>) {
                    auto out = label(loia::SameAs<T, PedalMark> ? "Pedal" : "TextLine");
                    detail(out, "begin_text", body.begin_text);
                    detail(out, "continue_text", body.continue_text);
                    detail(out, "end_text", body.end_text);
                    detail(out, "begin_hook", body.begin_hook, false);
                    detail(out, "end_hook", body.end_hook, false);
                    return out;
                } else if constexpr (loia::SameAs<T, OtherLineMark>) {
                    return label(body.type, body.subtype ? body.subtype->view() : StrView{});
                } else {
                    return {}; // Point marks are listed in their bar.
                }
            },
            mark.body);
    }

    loia::String volta(const VoltaMusic &volta) const {
        auto out = span("Volta", {}, volta.id, volta.start, volta.end) + " endings=[";
        for (loia::usize i = 0; i < volta.endings.size(); ++i) loia::format_to(out, "{}{}", i ? "," : "", volta.endings[i]);
        return out + (volta.closed ? "] closed" : "] open");
    }

    loia::String voice(const VoiceEvents &voice) const {
        auto out = loia::format("\n  s{}v{}", voice.staff + 1, voice.voice + 1);
        Fraction end;
        loia::Span<const ElementId> open;
        for (const auto &event : voice.events) {
            const auto path = event.tuplet_path.as_span();
            loia::usize shared = 0;
            while (shared < open.size() && shared < path.size() && open[shared] == path[shared]) ++shared;
            out.append_repeated(')', open.size() - shared);
            out += " ";
            if (event.offset != end) out += "@" + format_fraction(event.offset) + " ";
            Fraction expected = event.written_duration;
            for (loia::usize depth = 0; depth < path.size(); ++depth) {
                const auto *group = tuplet(path[depth]);
                if (!group) continue;
                if (depth >= shared) loia::format_to(out, "{}:{}{}(", group->actual, group->normal, tag(group->id));
                expected = multiply(expected, {group->normal, group->actual});
            }
            loia::String token = "r", before, after;
            if (const auto *rest = loia::get_if<RestMusic>(&event.body)) {
                if (rest->measure_repeat_count) token = loia::format("repeat({})", *rest->measure_repeat_count);
            } else {
                const auto &body = loia::get<ChordMusic>(event.body);
                token = chord(body.notes);
                before = graces(body.before);
                after = graces(body.after);
            }
            loia::format_to(out, "{}{}:{}{}", before, token, format_fraction(event.written_duration), tag(event.id));
            if (!after.empty()) {
                out += " ";
                out += after.view().substr(0, after.size() - 1);
            }
            if (expected != event.elapsed_duration) out += "(elapsed=" + format_fraction(event.elapsed_duration) + ")";
            end = add(event.offset, event.elapsed_duration);
            open = path;
        }
        out.append_repeated(')', open.size());
        return out;
    }

    loia::String bar(const MeasureMusic &m) const {
        loia::String out;
        if (m.measure.pickup) {
            out = loia::format("Bar 0{} (pickup, m{}) len={}", tag(m.measure.id), m.measure.index + 1, format_fraction(m.measure.duration));
        } else if (m.measure.printed_measure > 0 && m.measure.printed_measure != m.measure.index + 1) {
            out = loia::format("Bar {}{} (m{}) len={}", m.measure.printed_measure, tag(m.measure.id), m.measure.index + 1,
                               format_fraction(m.measure.duration));
        } else {
            out = loia::format("Bar {}{} len={}", m.measure.index + 1, tag(m.measure.id), format_fraction(m.measure.duration));
        }
        if (m.layout_break) loia::format_to(out, " break={}", *m.layout_break);
        if (m.repeat_start) out += " |:";
        for (const auto &s : m.signature_changes) {
            const auto offset = format_fraction(add(s.tick, {-m.measure.tick.num, m.measure.tick.den}));
            if (s.timesig) {
                loia::format_to(out, " time(s{})={}@{}{}", s.staff + 1, format_fraction(*s.timesig, false), offset, tag(s.id));
            } else if (s.type == "KeySig") {
                const auto wkey = s.written_key.value_or(s.key);
                if (pitch_mode == ReadPitchMode::WRITTEN) {
                    loia::format_to(out, " key(s{})={}@{}{}", s.staff + 1, wkey, offset, tag(s.id));
                } else if (pitch_mode == ReadPitchMode::BOTH && wkey != s.key) {
                    loia::format_to(out, " key(s{})={}/{}@{}{}", s.staff + 1, s.key, wkey, offset, tag(s.id));
                } else {
                    loia::format_to(out, " key(s{})={}@{}{}", s.staff + 1, s.key, offset, tag(s.id));
                }
            } else if (s.type == "Tempo") {
                const auto words = s.text.empty() ? loia::String{} : quote_text(s.text) + " ";
                loia::format_to(out, " tempo={}{}bpm@{}{}", words, s.bpm, offset, tag(s.id));
            }
        }
        if (m.repeat_end) out += m.repeat_count > 2 ? loia::format(" :|x{}", m.repeat_count) : loia::String(" :|");
        if (!m.markings.empty()) {
            out += "\n  marks:";
            StrView between = " ";
            for (const auto &row : m.markings) {
                out += between;
                out += mark(row);
                between = separator;
            }
        }
        for (const auto &row : m.voices) out += voice(row);
        out += "\n";
        return out;
    }
};

// A line is printed with the bar it starts in, or with the first bar when it starts before the window.
struct Row {
    loia::usize bar;
    loia::String label;
};

} // namespace

extern "C++" {
namespace api {

WindowTextBuilder::WindowTextBuilder(const WindowPrintOptions &options, loia::i32 first_measure)
    : ids_(options.ids), max_bytes_(options.max_bytes), first_measure_(first_measure), pitch_mode_(options.pitch_mode) {}

void WindowTextBuilder::write_header(const ScoreSel &score, loia::Span<const StaffContext> staves) {
    if (score.excerpt) text_ += "Excerpt " + to_string(*score.excerpt) + "\n";
    for (const auto &s : staves) {
        const auto clef = s.clef.empty() ? loia::String{} : " clef=" + s.clef;
        loia::String transpose;
        if (s.transpose.chromatic != 0)
            transpose = loia::format(" transpose={}", s.transpose.chromatic);
        else if (s.transpose.diatonic != 0)
            transpose = loia::format(" transpose={}/{}", s.transpose.diatonic, s.transpose.chromatic);
        loia::String key_str;
        if (pitch_mode_ == ReadPitchMode::WRITTEN) {
            key_str = loia::format("{}", s.written_key);
        } else if (pitch_mode_ == ReadPitchMode::BOTH && s.written_key != s.key) {
            key_str = loia::format("{}/{}", s.key, s.written_key);
        } else {
            key_str = loia::format("{}", s.key);
        }
        const loia::StrView mode_tag = pitch_mode_ == ReadPitchMode::WRITTEN ? " pitch=written" :
                                       pitch_mode_ == ReadPitchMode::BOTH    ? " pitch=both" :
                                                                               "";
        loia::format_to(text_, "Staff {} {}{} time={} key={}{}{}\n", s.staff + 1, escape_text(s.part_name), clef,
                        format_fraction(s.time_sig, false), key_str, transpose, mode_tag);
    }
}

void WindowTextBuilder::add_tuplet(const TupletMusic &tuplet) { tuplets_.emplace(tuplet.id, tuplet); }

void WindowTextBuilder::erase_tuplet(ElementId id) { tuplets_.erase(id); }

loia::String WindowTextBuilder::format_line(const Mark &mark) const { return Formatter{ids_, first_measure_, nullptr}.line(mark); }

loia::String WindowTextBuilder::format_volta(const VoltaMusic &volta) const {
    return Formatter{ids_, first_measure_, nullptr}.volta(volta);
}

loia::usize WindowTextBuilder::tail_item_bytes(loia::usize label_bytes) noexcept { return separator.size() + label_bytes; }

loia::usize WindowTextBuilder::line_tail_bytes(const Mark &mark) const { return tail_item_bytes(format_line(mark).size()); }

loia::usize WindowTextBuilder::volta_tail_bytes(const VoltaMusic &volta) const { return tail_item_bytes(format_volta(volta).size()); }

bool WindowTextBuilder::budget_exhausted() const noexcept { return max_bytes_ > 0 && printed_ > 0 && text_.size() + tail_ >= max_bytes_; }

loia::String WindowTextBuilder::format_bar(const MeasureMusic &measure) const {
    return Formatter{ids_, first_measure_, &tuplets_, pitch_mode_}.bar(measure);
}

bool WindowTextBuilder::try_append_bar(const MeasureMusic &measure, loia::usize owned_tail_bytes) {
    const auto bar = format_bar(measure);
    const auto next_tail = (owned_tail_bytes && !tail_) ? tail_heading_overhead : tail_;
    if (max_bytes_ && printed_ && text_.size() + bar.size() + next_tail + owned_tail_bytes > max_bytes_) {
        return false;
    }
    tail_ = next_tail + owned_tail_bytes;
    text_ += bar;
    ++printed_;
    return true;
}

WindowText WindowTextBuilder::finish(loia::Span<const Mark> spanners, loia::Span<const VoltaMusic> voltas,
                                     loia::Optional<loia::i32> next_measure) {
    loia::Vec<loia::String> lines;
    lines.reserve(spanners.size());
    for (const auto &span : spanners) lines.push_back(format_line(span));
    loia::Vec<loia::String> volta_labels;
    volta_labels.reserve(voltas.size());
    for (const auto &v : voltas) volta_labels.push_back(format_volta(v));
    return finish_labels(lines.as_span(), volta_labels.as_span(), next_measure);
}

WindowText WindowTextBuilder::finish_labels(loia::Span<const loia::String> lines, loia::Span<const loia::String> voltas,
                                            loia::Optional<loia::i32> next_measure) {
    const auto section = [&](StrView heading, loia::Span<const loia::String> rows) {
        StrView between = " ";
        for (const auto &label : rows) {
            if (between.size() == 1) text_ += heading;
            text_ += between;
            text_ += label;
            between = separator;
        }
        return between.size() != 1;
    };
    if (section(line_heading, lines)) text_ += "\n";
    section(volta_heading, voltas);
    if (text_.ends_with('\n')) text_.pop_back();
    return WindowText{loia::move(text_), next_measure};
}

} // namespace api
} // extern "C++"

WindowText print_window(const MusicWindow &window, const WindowPrintOptions &options) {
    const auto first = window.measures.empty() ? 0 : window.measures.front().measure.index;
    api::WindowTextBuilder builder{options, first};
    builder.write_header(window.score, window.staves.as_span());
    for (const auto &row : window.tuplets) builder.add_tuplet(row);

    const auto bars = window.measures.size();
    const auto owner = [&](const Position &start) -> loia::usize {
        if (!bars) return 0;
        const auto offset = static_cast<loia::i64>(start.measure_index) - first;
        return offset < 0 ? 0 : loia::min(static_cast<loia::usize>(offset), bars - 1);
    };
    loia::Vec<Row> lines, voltas;
    lines.reserve(window.spanners.size());
    for (const auto &span : window.spanners) lines.push_back({owner(span.start.at), builder.format_line(span)});
    voltas.reserve(window.voltas.size());
    for (const auto &volta : window.voltas) voltas.push_back({owner(volta.start), builder.format_volta(volta)});

    auto bytes_by_bar = loia::Vec<loia::usize>::filled(bars, 0);
    if (bars) {
        for (const auto &row : lines) bytes_by_bar[row.bar] += api::WindowTextBuilder::tail_item_bytes(row.label.size());
        for (const auto &row : voltas) bytes_by_bar[row.bar] += api::WindowTextBuilder::tail_item_bytes(row.label.size());
    }

    loia::Optional<loia::i32> next_measure;
    loia::usize printed = 0;
    for (; printed < bars; ++printed) {
        if (!builder.try_append_bar(window.measures[printed], bytes_by_bar[printed])) {
            next_measure = window.measures[printed].measure.index;
            break;
        }
    }

    loia::Vec<loia::String> kept_lines, kept_voltas;
    kept_lines.reserve(lines.size());
    for (auto &row : lines) {
        if (printed == bars || row.bar < printed) kept_lines.push_back(loia::move(row.label));
    }
    kept_voltas.reserve(voltas.size());
    for (auto &row : voltas) {
        if (printed == bars || row.bar < printed) kept_voltas.push_back(loia::move(row.label));
    }
    return builder.finish_labels(kept_lines.as_span(), kept_voltas.as_span(), next_measure);
}

} // namespace engrave
