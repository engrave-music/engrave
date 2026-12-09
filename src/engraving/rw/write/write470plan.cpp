// SPDX-License-Identifier: GPL-3.0-only
#include "write470plan.h"

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/try.h>
#include <loia/utility.h>

#include "engraving/automation/automationdata.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/bracketitem.h"
#include "engraving/dom/bsymbol.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/instrchange.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/laissezvib.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measurerepeat.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/partialtie.h"
#include "engraving/dom/rangelock.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staffstate.h"
#include "engraving/dom/stafftypechange.h"
#include "engraving/infrastructure/domchildren.h"
#include "engraving/style/styletypes.h"
#include "engraving/types/typesconv.h"
#include "global/io/writebudget.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/types/text_ops.h"
#include "write470_effects.h"
#include "write470diagnostics.h"

namespace engrave::testing {
Write470Progress write470_progress() noexcept {
    auto result = progress;
    if (auto *budget = muse::io::active_write_budget) result.working_bytes = budget->charged;
    return result;
}
} // namespace engrave::testing

namespace mu::engraving::write {
namespace {
using ::engrave::ExportWarning;
using ::engrave::ExportWarningObject;
using ::engrave::ErrorCode;

bool budget_failed() noexcept {
    auto *budget = muse::io::active_write_budget;
    return budget && budget->failed();
}

bool poll() {
    ++::engrave::testing::progress.units;
    auto *budget = muse::io::active_write_budget;
    return !budget || budget->poll();
}

bool charge(loia::usize bytes) {
    auto *budget = muse::io::active_write_budget;
    return !budget || budget->charge(bytes);
}

// Local bottom-up stable merge sort with cooperative write-budget polling.
template <class T, class Comp>
bool stable_sort_with_poll(loia::Vec<T> &items, Comp comp) {
    const loia::usize n = items.size();
    if (n <= 1) return true;
    loia::Vec<T> scratch;
    if (!charge(n * sizeof(T))) return false;
    scratch.reserve(n);
    for (loia::usize width = 1; width < n; width *= 2) {
        scratch.clear();
        for (loia::usize left = 0; left < n; left += 2 * width) {
            const loia::usize mid = loia::min(left + width, n);
            const loia::usize right = loia::min(left + 2 * width, n);
            loia::usize i = left;
            loia::usize j = mid;
            while (i < mid && j < right) {
                if (!poll()) return false;
                if (comp(items[j], items[i])) {
                    scratch.push_back(loia::move(items[j++]));
                } else {
                    scratch.push_back(loia::move(items[i++]));
                }
            }
            while (i < mid) scratch.push_back(loia::move(items[i++]));
            while (j < right) scratch.push_back(loia::move(items[j++]));
        }
        loia::swap(items, scratch);
    }
    return true;
}

loia::Expected<loia::String, loia::String> eid_to_string(const EID &eid) {
    if (!eid.is_valid()) return loia::err(loia::String("4.70 source warning has an invalid EID"));
    char buf[EID::max_str_size];
    char *end = eid.to_chars(buf, buf + sizeof(buf));
    return loia::String(buf, static_cast<loia::usize>(end - buf));
}

template <class T>
void dedup_sorted(loia::Vec<T> &values) {
    if (values.empty()) return;
    loia::usize write = 1;
    for (loia::usize read = 1; read < values.size(); ++read) {
        if (!(values[write - 1] == values[read])) {
            values[write++] = loia::move(values[read]);
        }
    }
    values.resize(write);
}

bool lyrics_center_between_staves(const Lyrics &lyrics) {
    const auto policy = lyrics.center_between_staves();
    if (policy == AutoOnOff::OFF) return false;
    const auto *other_staff = lyrics.staff_to_center_against(lyrics.place_above());
    if (!other_staff) return false;
    if (policy == AutoOnOff::ON) return true;
    if (other_staff->part() == lyrics.part()) {
        return lyrics.style().style_b(Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF) &&
               lyrics.part()->instrument()->is_normally_multi_stave_instrument();
    }
    return lyrics.style().style_b(Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES);
}

bool valid_tie_locator(loia::StrView id) {
    for (const char *prefix : loia::Array<const char *, 5>{"locator:score:", "measure:", "tick:", "track:", "note:"}) {
        if (!id.starts_with(prefix)) return false;
        id.remove_prefix(loia::StrView(prefix).size());
        const auto slash = id.find('/');
        if (!slash || *slash == 0 || id.substr(0, *slash).find_first_not_of("0123456789").has_value()) return false;
        id.remove_prefix(*slash + 1);
    }
    return id == "tieFor";
}

struct WarningKey {
    loia::String code;
    loia::String kind;
    loia::String id;
    loia::String message;

    friend bool operator==(const WarningKey &, const WarningKey &) noexcept = default;
};

struct WarningKeyHash {
    using is_avalanching = void;

    loia::u64 operator()(const WarningKey &key) const noexcept {
        loia::u64 h = loia::Hash<loia::String>{}(key.code);
        h = loia::hash_combine(h, loia::Hash<loia::String>{}(key.kind));
        h = loia::hash_combine(h, loia::Hash<loia::String>{}(key.id));
        h = loia::hash_combine(h, loia::Hash<loia::String>{}(key.message));
        return h;
    }
};

loia::Expected<void, loia::String> normalize_warnings(loia::Vec<ExportWarning> &warnings) {
    loia::HashSet<WarningKey, WarningKeyHash> seen;
    loia::Vec<ExportWarning> unique;
    for (auto &w : warnings) {
        if (!poll()) return {};
        if (!w.object || w.object->kind.empty() || w.object->id.empty())
            return loia::err(loia::String("4.70 source warning has no identity"));
        const loia::StrView id = w.object->id.view();
        bool valid = (w.object->kind == "tie" && valid_tie_locator(id)) || (w.object->kind == "request" && id.starts_with("version:"));
        if (w.object->kind == "page_lock") {
            const auto separator = id.find("..");
            valid = separator && EID::from_std_string(id.substr(0, *separator)).is_valid() &&
                    EID::from_std_string(id.substr(*separator + 2)).is_valid();
        } else if (w.object->kind == "group_bracket") {
            const auto separator = id.find(':');
            valid = separator && EID::from_std_string(id.substr(0, *separator)).is_valid() && *separator + 1 < id.size() &&
                    !id.find_first_not_of("0123456789", *separator + 1).has_value();
        } else
            valid = valid || EID::from_std_string(id).is_valid();
        if (!valid) return loia::err(loia::String("4.70 source warning has an invalid identity"));
        if (w.code == "B470_UNSUPPORTED_FEATURE") w.message = "Cannot write 4.70: the source feature has no defined downgrade.";
        if (seen.insert(WarningKey{w.code, w.object->kind, loia::String(id), w.message}).second) unique.push_back(loia::move(w));
    }
    warnings = loia::move(unique);
    return {};
}

struct LossySink {
    loia::Vec<ExportWarning> &degraded;
    loia::Vec<ExportWarning> &blocked;
    loia::Optional<loia::String> &invalid_error;

    bool stopped() const noexcept { return invalid_error.has_value() || budget_failed(); }

    void fail_invalid(loia::String message) {
        if (!invalid_error) invalid_error = loia::move(message);
    }

    void record(ExportWarning warning, bool default_refuse, bool charge_warning = false) {
        if (stopped()) return;
        if (charge_warning && !charge(2 * sizeof(ExportWarning) + 192)) return;
        const LossyAction action = loia::perform<OnLossyFeature>(OnLossyFeature::Request{&warning});
        const bool refuse = action == LossyAction::Refuse || (action == LossyAction::Default && default_refuse);
        if (refuse) {
            blocked.push_back(loia::move(warning));
        } else {
            degraded.push_back(loia::move(warning));
        }
    }
};

ExportWarning instrument_group_warning(loia::String part_eid) {
    return {"B470_INSTRUMENT_GROUP_NAME_DROPPED", "Instrument group-name override was removed.",
            ExportWarningObject{"part", loia::move(part_eid)}};
}

void warn_active_instrument_groups(const Score &score, LossySink &sink) {
    if (sink.stopped()) return;
    const auto enabled = [&](const loia::String &group) {
        const Sid sid = (group == "woodwinds" || group == "brass") ? Sid::WINDS_NAME_BY_GROUP :
                        group == "vocals"                          ? Sid::VOCALS_NAME_BY_GROUP :
                        group == "strings"                         ? Sid::STRINGS_NAME_BY_GROUP :
                                                                     Sid::OTHERS_NAME_BY_GROUP;
        return score.style().style_b(sid);
    };
    loia::Vec<int> ticks = loia::Vec<int>::of(0);
    for (const auto *part : score.parts()) {
        for (const auto &[tick, instrument] : part->instruments()) {
            if (!poll()) return;
            if (tick > 0) ticks.push_back(tick);
        }
    }
    loia::sort(ticks.begin(), ticks.end());
    dedup_sorted(ticks);
    auto grouped = loia::Vec<bool>::filled(score.parts().size(), false);
    for (const auto tick : ticks) {
        const Instrument *group_start = nullptr;
        loia::usize group_start_index = 0;
        for (loia::usize index = 0; index < grouped.size(); ++index) {
            if (!poll()) return;
            const auto *part = score.parts()[index];
            const auto *instrument = part->instrument(mu::engraving::Fraction::from_ticks(tick));
            const auto &label = instrument->instrument_label();
            if (part->is_shared_part() || !label.allow_group_name()) {
                group_start = nullptr;
                continue;
            }
            if (group_start) {
                const auto &start_label = group_start->instrument_label();
                if (group_start->id() != instrument->id() ||
                    (label.use_custom_group_name() && (label.custom_name_long_group() != start_label.custom_name_long_group() ||
                                                       label.custom_name_short_group() != start_label.custom_name_short_group())))
                    group_start = nullptr;
            }
            if (!part->show() || part->visible_staves_count() == 0) continue;
            if (!group_start) {
                group_start = instrument;
                group_start_index = index;
            } else if (enabled(instrument->group())) {
                grouped[group_start_index] = true;
                grouped[index] = true;
            }
        }
    }
    for (loia::usize index = 0; index < grouped.size(); ++index) {
        if (sink.stopped()) return;
        if (grouped[index]) {
            auto part_eid = eid_to_string(score.parts()[index]->eid());
            if (!part_eid) {
                sink.fail_invalid(loia::move(part_eid.error()));
                return;
            }
            sink.record(instrument_group_warning(loia::move(*part_eid)), /*default_refuse=*/false);
        }
    }
}

loia::Expected<ExportWarningObject, loia::String> invalid_tie_identity(const Note &note, const Tie &tie, loia::usize measure_index,
                                                                       loia::usize note_index) {
    if (tie.eid().is_valid()) {
        LOIA_TRY_LET(auto eid_str, eid_to_string(tie.eid()));
        return ExportWarningObject{"tie", loia::move(eid_str)};
    }
    // A tie need not have an EID. Prefer its nearest addressable owner.
    for (const EngravingObject *owner = &note; owner; owner = owner->parent()) {
        if (!poll()) return ExportWarningObject{};
        if (owner->eid().is_valid()) {
            loia::String kind(owner->type_name());
            for (char &c : kind) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            LOIA_TRY_LET(auto eid_str, eid_to_string(owner->eid()));
            return ExportWarningObject{loia::move(kind), loia::move(eid_str)};
        }
    }
    // Locators use document order even when the selected excerpt is written alone.
    const auto *score = note.score();
    loia::usize score_index = 0;
    if (!score->is_master()) {
        for (const auto *excerpt : score->master_score()->excerpts()) {
            if (!poll()) return ExportWarningObject{};
            if (!excerpt->excerpt_score()) continue;
            ++score_index;
            if (excerpt->excerpt_score() == score) break;
        }
    }
    return ExportWarningObject{"tie", loia::format("locator:score:{}/measure:{}/tick:{}/track:{}/note:{}/tieFor", score_index,
                                                   measure_index, note.tick().ticks(), note.track(), note_index)};
}

void check_chord_ties(const Chord &chord, loia::usize measure_index, loia::Vec<ExportWarning> &degraded,
                      loia::Vec<ExportWarning> &tie_refusals, loia::Optional<loia::String> &invalid_error) {
    for (loia::usize i = 0; i < chord.notes().size(); ++i) {
        if (invalid_error || !poll()) return;
        const auto &note = *chord.notes()[i];
        const auto *tie = note.tie_for();
        if (tie && tie->start_note() && tie->end_note() && tie->start_note()->ppitch() != tie->end_note()->ppitch()) {
            if (!charge(2 * sizeof(ExportWarning) + 256)) return;
            auto id = invalid_tie_identity(note, *tie, measure_index, i);
            if (budget_failed()) return;
            if (!id) {
                if (!invalid_error) invalid_error = loia::move(id.error());
                return;
            }
            ExportWarning warning{"B470_INVALID_TIE", "Cannot write 4.70: tied notes have different pitches.", loia::move(*id)};
            const LossyAction action = loia::perform<OnLossyFeature>(OnLossyFeature::Request{&warning});
            if (action == LossyAction::Warn) {
                degraded.push_back(loia::move(warning));
            } else {
                tie_refusals.push_back(loia::move(warning));
            }
        }
    }
    for (const auto *grace : chord.grace_notes()) {
        if (invalid_error || !poll()) return;
        check_chord_ties(*grace, measure_index, degraded, tie_refusals, invalid_error);
        if (invalid_error || budget_failed()) return;
    }
}

void check_score_ties(const Score &score, loia::Vec<ExportWarning> &degraded, loia::Vec<ExportWarning> &tie_refusals,
                      loia::Optional<loia::String> &invalid_error) {
    loia::usize measure_index = 0;
    for (const auto *base = score.first(); base; base = base->next()) {
        if (invalid_error || !poll()) return;
        if (!base->is_measure()) continue;
        for (const auto *segment = to_measure(base)->first(); segment; segment = segment->next()) {
            if (invalid_error || !poll()) return;
            if (!segment->is_chord_rest_type()) continue;
            for (const auto *item : segment->elist()) {
                if (invalid_error || !poll()) return;
                if (item && item->is_chord()) {
                    check_chord_ties(*to_chord(item), measure_index, degraded, tie_refusals, invalid_error);
                    if (invalid_error || budget_failed()) return;
                }
            }
        }
        ++measure_index;
    }
}

loia::String warning_kind(loia::StrView name) {
    loia::String kind;
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') {
            if (!kind.empty()) kind.push_back('_');
            c += 'a' - 'A';
        }
        kind.push_back(c);
    }
    return kind;
}

loia::Expected<ExportWarningObject, loia::String> identity(const EngravingObject &item) {
    for (auto *owner = &item; owner; owner = owner->parent()) {
        if (!owner->eid().is_valid()) continue;
        LOIA_TRY_LET(auto eid_str, eid_to_string(owner->eid()));
        return ExportWarningObject{warning_kind(owner->type_name()), loia::move(eid_str)};
    }
    if (item.score() && item.score()->eid().is_valid()) {
        LOIA_TRY_LET(auto eid_str, eid_to_string(item.score()->eid()));
        return ExportWarningObject{"score", loia::move(eid_str)};
    }
    return loia::err(loia::String("4.70 source warning has no addressable enclosing object"));
}

void unsupported(LossySink &sink, ExportWarningObject owner, loia::StrView detail) {
    sink.record({"B470_UNSUPPORTED_FEATURE", loia::format("4.70 cannot represent {}", detail), loia::move(owner)},
                /*default_refuse=*/true, /*charge_warning=*/true);
}

void unsupported(LossySink &sink, const EngravingObject &item, loia::StrView detail) {
    if (sink.stopped()) return;
    auto owner = identity(item);
    if (!owner) {
        sink.fail_invalid(loia::move(owner.error()));
        return;
    }
    unsupported(sink, loia::move(*owner), detail);
}

bool valid_xml_entity(loia::StrView text, loia::usize amp) noexcept {
    const auto semi = text.find(';', amp + 1);
    if (!semi || *semi == amp + 1) return false;
    const loia::StrView ref = text.substr(amp + 1, *semi - amp - 1);
    if (ref == "amp" || ref == "lt" || ref == "gt" || ref == "quot" || ref == "apos") return true;
    if (ref.size() >= 2 && ref[0] == '#') {
        const bool hex = ref[1] == 'x' || ref[1] == 'X';
        const loia::usize start = hex ? 2 : 1;
        if (start == ref.size()) return false;
        loia::u32 cp = 0;
        for (loia::usize i = start; i < ref.size(); ++i) {
            const char c = ref[i];
            loia::u32 digit = 0;
            if (c >= '0' && c <= '9')
                digit = static_cast<loia::u32>(c - '0');
            else if (hex && c >= 'a' && c <= 'f')
                digit = static_cast<loia::u32>(10 + (c - 'a'));
            else if (hex && c >= 'A' && c <= 'F')
                digit = static_cast<loia::u32>(10 + (c - 'A'));
            else
                return false;
            cp = cp * (hex ? 16u : 10u) + digit;
            if (cp > 0x10FFFFu) return false;
        }
        if (cp == 0 || (cp < 0x20u && cp != 0x09u && cp != 0x0Au && cp != 0x0Du)) return false;
        if (cp >= 0xD800u && cp <= 0xDFFFu) return false;
        return true;
    }
    return false;
}

bool is_valid_xml_fragment(loia::StrView fragment) {
    if (fragment.find("]]>").has_value()) return false;
    // pugixml accepts bare '&' under parse_default; validate entity syntax explicitly.
    for (loia::usize i = 0; i < fragment.size(); ++i) {
        if (fragment[i] == '&' && !valid_xml_entity(fragment, i)) return false;
    }
    loia::String wrapped;
    wrapped.reserve(fragment.size() + 7);
    wrapped.append("<n>");
    wrapped.append(fragment);
    wrapped.append("</n>");
    muse::XmlStreamReader reader(wrapped.view());
    if (reader.is_error()) return false;
    if (reader.read_next() != muse::XmlStreamReader::START_ELEMENT || reader.name() != "n") return false;
    int depth = 1;
    while (depth > 0) {
        if (!poll()) return false;
        const auto tok = reader.read_next();
        if (reader.is_error()) return false;
        switch (tok) {
            case muse::XmlStreamReader::START_ELEMENT: ++depth; break;
            case muse::XmlStreamReader::END_ELEMENT: --depth; break;
            case muse::XmlStreamReader::CHARACTERS:
            case muse::XmlStreamReader::COMMENT: break;
            default: return false;
        }
    }
    return reader.read_next() == muse::XmlStreamReader::END_DOCUMENT && !reader.is_error();
}

loia::String &resolve_instrument_name_tokens(loia::String &str, const loia::String &name, const loia::String &transposition,
                                             const loia::String &number) {
    static constexpr loia::StrView name_value = "$name";
    static constexpr loia::StrView transp = "$transposition";
    static constexpr loia::StrView number_value = "$number";

    muse::text_ops::replace_in_place(str, name_value, name);
    muse::text_ops::replace_in_place(str, transp, transposition);

    if (!number.empty()) {
        muse::text_ops::replace_in_place(str, number_value, number);
    } else if (str.contains(" $number")) {
        muse::text_ops::remove_all(str, " $number");
    } else if (str.contains("$number ")) {
        muse::text_ops::remove_all(str, "$number ");
    } else if (str.contains("$number")) {
        muse::text_ops::remove_all(str, "$number");
    }

    return str;
}

loia::String formatted_instrument_name_470(const Instrument &instrument, const MStyle &style, bool long_names) {
    const auto &label = instrument.instrument_label();
    const bool trailing_dot = style.style_b(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE);
    if (label.use_custom_name()) {
        return long_names ? label.custom_name_long() : label.custom_name_short();
    }

    const loia::String instr_name = long_names ? instrument.long_name() : instrument.short_name();

    bool show_transpo = long_names ? label.show_transposition_long() : label.show_transposition_short();
    show_transpo &=
        style.style_b(long_names ? Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG : Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT);
    const loia::String transposition = show_transpo ? instrument.transposition() : loia::String();

    const bool show_number = long_names ? label.show_number_long() : label.show_number_short();
    loia::String number = instrument.number() > 0 && show_number ? muse::text_ops::number(instrument.number()) : loia::String();

    const InstrumentNamesFormat name_format =
        style.style_v(long_names ? Sid::INSTRUMENT_NAMES_FORMAT_LONG : Sid::INSTRUMENT_NAMES_FORMAT_SHORT).value<InstrumentNamesFormat>();

    const bool add_trailing_dot = trailing_dot && (transposition.empty() || name_format == InstrumentNamesFormat::NAME_IN_TRANSP_NUM ||
                                                   name_format == InstrumentNamesFormat::TRANSP_NAME_NUM);
    if (add_trailing_dot) {
        number += '.';
    }

    if (transposition.empty()) {
        loia::String result = instr_name;
        if (!number.empty()) {
            result += " " + number;
        }
        return result;
    }

    switch (name_format) {
        case InstrumentNamesFormat::NAME_IN_TRANSP_NUM:
            return instr_name + " in " + transposition + (number.empty() ? loia::String() : " " + number);
        case InstrumentNamesFormat::NAME_NUM_IN_TRANSP:
            return instr_name + (number.empty() ? loia::String() : " " + number) + " in " + transposition;
        case InstrumentNamesFormat::TRANSP_NAME_NUM:
            return transposition + " " + instr_name + (number.empty() ? loia::String() : " " + number);
        default: {
            // Style custom format strings are stored as plain text; escape literals before substituting XML-escaped label tokens.
            loia::String result = muse::text_ops::xml_escape(
                style.style_st(long_names ? Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG : Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT));
            return resolve_instrument_name_tokens(result, instr_name, transposition, number);
        }
    }
}

struct LegacyNote {
    const Note *note;
    int pitch, string, line;
};

loia::Vec<LegacyNote> legacy_notes(const Chord &chord) {
    const bool tab = chord.staff()->staff_type(Fraction(0, 1))->is_tab_staff();
    loia::Vec<LegacyNote> notes;
    if (!charge(chord.notes().size() * sizeof(LegacyNote))) return notes;
    notes.reserve(chord.notes().size());
    for (const auto *note : chord.notes()) {
        if (!poll()) return notes;
        // The writer omits the derived line. Only a fixed line survives serialization.
        LegacyNote entry{note, note->pitch(), note->string(), note->fixed() ? note->fixed_line() : invalid_line};
        auto insert = notes.begin();
        while (insert != notes.end() && !(tab ? entry.string > insert->string : entry.pitch <= insert->pitch)) {
            if (!poll()) return notes;
            ++insert;
        }
        if (!tab && insert != notes.end() && insert->pitch == entry.pitch && entry.line >= insert->line) ++insert;
        notes.insert(insert, entry);
    }
    return notes;
}

bool sort_legacy_percussion_notes(loia::Vec<LegacyNote> &notes, const Chord &chord) {
    const Fraction zero(0, 1);
    if (chord.staff()->staff_type(zero)->group() != StaffGroup::PERCUSSION) return true;
    const auto *drums = chord.part()->instrument(zero)->drumset();
    int previous_tied = -1;
    for (auto &entry : notes) {
        if (!poll()) return false;
        if (!drums || !drums->is_valid(entry.pitch))
            entry.line = 0;
        else if (!entry.note->fixed())
            entry.line = drums->line(entry.pitch);
        if (entry.note->incoming_partial_tie()) {
            if (previous_tied == entry.pitch) return false;
            previous_tied = entry.pitch;
        }
    }
    // Unison order is observable through NoteIdx. Both writer and reader (Chord::sort_notes) use stable sort.
    return stable_sort_with_poll(notes, [](const LegacyNote &a, const LegacyNote &b) {
        if (a.line != b.line) return a.line > b.line;
        if (a.pitch != b.pitch) return a.pitch < b.pitch;
        return a.note->incoming_partial_tie() && !b.note->incoming_partial_tie();
    });
}

struct ScorePlanner {
    const Score &score;
    Write470ScorePlan &plan;
    LossySink &sink;
    loia::Vec<const Measure *> measures;
    loia::HashMap<const EngravingItem *, Location> locations;
    loia::Vec<const Note *> emitted_notes;
    loia::HashSet<const EngravingItem *> visited;
    loia::HashSet<Write470Voice> occupied;

    bool stopped() const noexcept { return sink.stopped(); }

    void reject(const EngravingObject &item, loia::StrView detail) { unsupported(sink, item, detail); }

    void warn(ExportWarning warning) { sink.record(loia::move(warning), /*default_refuse=*/false); }

    void merge_parentheses(const Chord &chord, Write470NoteParenMerge &group, unsigned ordinal) {
        const auto &table = chord.authored_overrides;
        for (auto role : loia::Array{AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
            if (stopped()) return;
            AuthoredChildKey incoming{role, ordinal, 0, 1};
            const auto *carrier = table.carrier(incoming);
            auto conflict = [&] {
                constexpr loia::StrView detail = "duplicate NoteParenGroup with conflicting parenthesis properties";
                if (carrier && carrier->legacy_eid.is_valid()) {
                    auto eid_str = eid_to_string(carrier->legacy_eid);
                    if (!eid_str) {
                        sink.fail_invalid(loia::move(eid_str.error()));
                        return;
                    }
                    unsupported(sink, ExportWarningObject{"parenthesis", loia::move(*eid_str)}, detail);
                } else
                    reject(chord, detail);
            };
            EID kept = EID::invalid();
            for (auto prior : group.source_ordinals) {
                if (stopped() || !poll()) return;
                AuthoredChildKey existing{role, prior, 0, 1};
                if (auto *first = table.carrier(existing)) {
                    if (!kept.is_valid()) kept = first->legacy_eid;
                    if (carrier && carrier->track != muse::nidx && first->track != muse::nidx && carrier->track != chord.track() &&
                        first->track != chord.track() && carrier->track != first->track)
                        conflict();
                }
                for (const auto &entry : table.entries) {
                    if (stopped() || !poll()) return;
                    if (entry.child != incoming || entry.flags == PropertyFlags::STYLED || !entry.value.is_valid()) continue;
                    const auto *original = table.find(existing, entry.pid);
                    if (original && original->flags != PropertyFlags::STYLED && original->value.is_valid() &&
                        (original->value != entry.value || original->unit != entry.unit))
                        conflict();
                }
            }
            if (stopped()) return;
            if (kept.is_valid() && carrier && carrier->legacy_eid.is_valid() && carrier->legacy_eid != kept) {
                const EID from = carrier->legacy_eid;
                if (plan.parenthesis_aliases.find(from) == plan.parenthesis_aliases.end()) {
                    EID target = kept;
                    const loia::usize limit = plan.parenthesis_aliases.size();
                    loia::usize steps = 0;
                    bool cycles = false;
                    while (steps <= limit) {
                        if (!poll()) return;
                        if (target == from) {
                            cycles = true;
                            break;
                        }
                        const auto it = plan.parenthesis_aliases.find(target);
                        if (it == plan.parenthesis_aliases.end() || it->second == target) break;
                        target = it->second;
                        ++steps;
                    }
                    if (!cycles && target != from && steps <= limit) plan.parenthesis_aliases.emplace(from, target);
                }
            }
        }
        group.source_ordinals.push_back(ordinal);
    }

    void parentheses(const Chord &chord, const loia::Vec<LegacyNote> &notes) {
        if (stopped()) return;
        auto &groups = plan.note_paren_groups[&chord];
        auto covering = loia::Vec<int>::filled(notes.size(), -1);
        loia::Vec<loia::Vec<int>> member_sets;
        unsigned ordinal = 0;
        for (const auto &source : chord.note_parentheses()) {
            if (stopped()) return;
            loia::Vec<int> indices;
            for (const auto *note : source.notes()) {
                if (stopped() || !poll()) return;
                auto found = locations.find(note);
                if (found == locations.end() || note->chord() != &chord)
                    reject(chord, "NoteParenGroup/NoteEID");
                else
                    indices.push_back(found->second.note());
            }
            if (stopped()) return;
            // Membership ignores ordering, but the emitted NoteIdx sequence follows the source.
            auto members = indices;
            loia::sort(members.begin(), members.end());
            dedup_sorted(members);
            int existing = -1;
            for (auto index : members)
                if (covering[index] >= 0) {
                    existing = covering[index];
                    break;
                }
            if (indices.empty())
                reject(chord, "empty NoteParenGroup");
            else if (existing < 0) {
                for (auto index : members) covering[index] = static_cast<int>(groups.size());
                member_sets.push_back(loia::move(members));
                groups.push_back({loia::move(indices), loia::Vec<unsigned>::of(ordinal)});
            } else if (member_sets[existing] == members)
                merge_parentheses(chord, groups[existing], ordinal);
            else
                reject(chord, "overlapping NoteParenGroups with different note sets");
            ++ordinal;
        }
    }

    void index_chord(const Chord &chord, Location at) {
        if (stopped() || chord.notes().empty()) return;
        int grace = 0;
        for (auto *child : chord.grace_notes()) {
            auto where = at;
            where.set_grace_index(grace++);
            index_chord(*child, where);
            if (stopped()) return;
        }
        locations.emplace(&chord, at);
        auto notes = legacy_notes(chord);
        if (stopped()) return;
        if (!chord.note_parentheses().empty()) {
            const bool sorted = sort_legacy_percussion_notes(notes, chord);
            if (stopped()) return;
            if (!sorted) reject(chord, "NoteParenGroup on percussion unisons with ambiguous incoming ties");
        }
        int ordinal = 0;
        for (const auto &entry : notes) {
            at.set_note(ordinal++);
            locations.emplace(entry.note, at);
        }
        for (auto *note : chord.notes()) emitted_notes.push_back(note);
        if (!chord.note_parentheses().empty()) parentheses(chord, notes);
    }

    void check_staff_type(const StaffType &type, const EngravingObject &owner) {
        plan.features.jianpu |= type.is_jianpu_staff();
        if (type.is_jianpu_staff()) reject(owner, "Jianpu StaffType");
        if (type.is_tab_staff() && type.fret_use_text_style() && type.fret_text_style() == TextStyleType::JIANPU_NUMBER)
            reject(owner, "StaffType/fretTextStyle jianpu_number");
    }

    void instrument(const EngravingObject &owner, const Instrument &instrument, const Part &part, Fraction tick) {
        if (stopped()) return;
        const auto &label = instrument.instrument_label();
        if (!label.empty() && (!label.allow_group_name() || label.use_custom_group_name() || !label.custom_name_long_group().empty() ||
                               !label.custom_name_short_group().empty())) {
            auto part_eid = eid_to_string(part.eid());
            if (!part_eid) {
                sink.fail_invalid(loia::move(part_eid.error()));
                return;
            }
            warn(instrument_group_warning(loia::move(*part_eid)));
            if (stopped()) return;
        }
        auto &out = plan.legacy_instrument_names[&owner];
        const auto &staves = part.staves();
        const auto &style = score.style();
        bool hide_auto = false;
        if (style.style_b(Sid::HIDE_INSTRUMENT_NAME_IF_ONE_INSTRUMENT) && score.visible_part_count() <= 1 && !part.is_shared_part()) {
            for (auto *staff : staves) {
                const auto policy = staff->staff_type(tick)->instrument_label_visibility();
                hide_auto |= policy == InstrumentLabelVisibility::LONG || policy == InstrumentLabelVisibility::SHORT;
            }
        }
        auto add = [&](bool long_name, int pos, loia::String value) {
            if (stopped() || value.empty()) return;
            muse::text_ops::replace_in_place(value, "\n", "<br/>");
            const bool valid = is_valid_xml_fragment(value.view());
            if (stopped()) return;
            if (!valid) {
                reject(owner, "invalid instrument label XML");
                return;
            }
            out.push_back({long_name, pos, loia::move(value)});
        };
        for (bool long_name : loia::Array{true, false}) {
            if (stopped()) return;
            const auto visible = [&](InstrumentLabelVisibility v) {
                return v != InstrumentLabelVisibility::HIDE && !(v == InstrumentLabelVisibility::AUTO && hide_auto);
            };
            const auto use_long = [&](InstrumentLabelVisibility v) {
                return v == InstrumentLabelVisibility::AUTO ? long_name : v == InstrumentLabelVisibility::LONG;
            };
            auto primary =
                staves.empty() ? InstrumentLabelVisibility::AUTO : staves.front()->staff_type(tick)->instrument_label_visibility();
            if (visible(primary)) add(long_name, 0, formatted_instrument_name_470(instrument, style, use_long(primary)));
            for (loia::usize i = 0; i < staves.size(); ++i) {
                if (stopped() || !poll()) return;
                const auto *type = staves[i]->staff_type(tick);
                auto v = type->instrument_label_visibility();
                if (!visible(v)) continue;
                const auto &staff_label = type->staff_label();
                const auto &value = use_long(v) ? staff_label.long_name() : staff_label.short_name();
                if (i < 3)
                    add(long_name, static_cast<int>(2 * i + 1), value);
                else if (!value.empty())
                    reject(owner, "StaffLabel position");
            }
        }
    }

    void parts() {
        const Fraction zero(0, 1);
        for (const auto *part : score.parts()) {
            if (stopped() || !poll()) return;
            if (part->is_shared_part()) {
                auto part_eid = eid_to_string(part->eid());
                if (!part_eid) {
                    sink.fail_invalid(loia::move(part_eid.error()));
                    return;
                }
                warn({"B470_SHARED_PART_DROPPED",
                      "Shared-part mapping was removed; its staves and content were retained as ordinary parts.",
                      ExportWarningObject{"shared_part", loia::move(*part_eid)}});
                if (stopped()) return;
            }
            plan.features.grand_staff |= part->nstaves() > 1;
            const auto &initial = *part->instrument();
            plan.features.vocal_staves |= initial.group() == "vocals";
            plan.features.names |= !initial.instrument_label().empty();
            for (const auto *staff : part->staves()) {
                if (stopped()) return;
                const auto *type = staff->staff_type(zero);
                check_staff_type(*type, *staff);
                plan.features.names |= !type->staff_label().empty();
                auto v = type->instrument_label_visibility();
                plan.features.force_names |= v == InstrumentLabelVisibility::LONG || v == InstrumentLabelVisibility::SHORT;
                for (const auto *bracket : score.brackets(staff->idx())) {
                    if (stopped() || !poll()) return;
                    if (bracket->bracket_type() == BracketType::GROUP) {
                        auto staff_eid = eid_to_string(staff->eid());
                        if (!staff_eid) {
                            sink.fail_invalid(loia::move(staff_eid.error()));
                            return;
                        }
                        warn({"B470_GROUP_BRACKET_DROPPED", "Group bracket was removed.",
                              ExportWarningObject{"group_bracket", loia::format("{}:{}", *staff_eid, bracket->column())}});
                    } else if (bracket->bracket_type() != BracketType::NO_BRACKET) {
                        if (bracket->bracket_type() < BracketType::NORMAL || bracket->bracket_type() > BracketType::LINE)
                            reject(*staff, "BracketItem/type");
                        const auto color = bracket->color();
                        if (color != bracket->property_default(Pid::COLOR).value<muse::Color>())
                            plan.bracket_colors.emplace(
                                bracket,
                                color.alpha() == 255 ?
                                    loia::format("#{:02x}{:02x}{:02x}", color.red(), color.green(), color.blue()) :
                                    loia::format("#{:02x}{:02x}{:02x}{:02x}", color.alpha(), color.red(), color.green(), color.blue()));
                    }
                }
            }
            instrument(*part, initial, *part, zero);
        }
    }

    void fragments(const AuthoredOverrideTable &table, int direction, const EngravingItem &owner) {
        unsigned next = 0;
        for (const auto &entry : table.entries) {
            if (stopped() || !poll()) return;
            if (entry.child.role != AuthoredChildRole::BEAM_FRAGMENT || entry.pid != Pid::BEAM_POS) continue;
            if (entry.child.direction != direction) {
                reject(owner, loia::format("{}/Fragment@direction", owner.type_name()));
                return;
            }
            if (entry.child.ordinal != next++) {
                reject(owner, "nonconsecutive Beam/Fragment overrides");
                return;
            }
        }
    }

    void line_segments(const Spanner &sp, AuthoredChildRole role) {
        const auto *table = authored_override_table(&sp);
        if (!table) return;
        loia::usize seg_count = 0;
        if (role == AuthoredChildRole::HOLD_LINE && sp.is_guitar_bend()) {
            seg_count = to_guitar_bend(&sp)->hold_segments().size();
        } else if (!sp.is_slur_tie()) {
            seg_count = static_cast<const SLine *>(&sp)->value_line_segment_count();
        }
        const auto detail = [&] { return loia::format("{}/Segment overrides", sp.type_name()); };
        loia::usize next = 0;
        for (const auto &carrier : table->carriers) {
            if (stopped() || !poll()) return;
            auto key = carrier.child;
            if (key.role != role || (role == AuthoredChildRole::HOLD_LINE && key.subordinal != 1)) continue;
            if (key.ordinal < next) {
                reject(sp, detail());
                return;
            }
            if (key.ordinal > next) {
                if (seg_count > 0) {
                    if (key.ordinal >= seg_count) {
                        reject(sp, detail());
                        return;
                    }
                } else {
                    if (key.ordinal >= measures.size()) {
                        reject(sp, detail());
                        return;
                    }
                    if (auto *subtype = table->find(key, Pid::SUBTYPE)) {
                        auto value = static_cast<SpannerSegmentType>(subtype->value.to_int());
                        if (value != SpannerSegmentType::MIDDLE && value != SpannerSegmentType::END) {
                            reject(sp, detail());
                            return;
                        }
                    }
                }
            }
            next = static_cast<loia::usize>(key.ordinal) + 1;
        }
    }

    void inspect(const EngravingItem *item) {
        if (stopped() || !item || item->is_layout_copy() || !visited.insert(item).second) return;
        if (!poll() || !charge(sizeof(EngravingItem *) * 4)) return;
        if (item->is_harmony() && to_harmony(item)->chords().empty()) return;
        if (item->is_stave_sharing_label()) {
            auto owner = identity(*item);
            if (!owner) {
                sink.fail_invalid(loia::move(owner.error()));
                return;
            }
            warn({"B470_STAVE_SHARING_LABEL_DROPPED", "Stave-sharing label was removed.", loia::move(*owner)});
            return;
        }
        if (auto *table = authored_override_table(item)) {
            for (const auto &entry : table->entries) {
                if (stopped() || !poll()) return;
                if (entry.flags == PropertyFlags::STYLED || !entry.value.is_valid()) continue;
                const bool bad_jianpu = entry.pid == Pid::TEXT_STYLE && entry.value.value<TextStyleType>() == TextStyleType::JIANPU_NUMBER;
                bool bad_mask = false;
                if (entry.pid == Pid::MASK_SLURTIE) {
                    const auto mask = entry.value.value<AutoOnOff>();
                    bad_mask = mask != AutoOnOff::AUTO && !(mask == AutoOnOff::OFF && !score.style().style_b(Sid::MASK_TIES));
                }
                if (bad_jianpu || bad_mask) {
                    const auto *carrier = table->carrier(entry.child);
                    const loia::StrView owner_type = carrier ? TConv::to_xml(carrier->type) : loia::StrView(item->type_name());
                    const loia::String detail =
                        bad_jianpu ? loia::format("{}/style jianpu_number", owner_type) : loia::format("{}/maskSlurTie", owner_type);
                    if (carrier && carrier->legacy_eid.is_valid()) {
                        // The authored child is the source object even after its transient DOM item is gone.
                        auto kind = warning_kind(TConv::to_xml(carrier->type));
                        auto eid_str = eid_to_string(carrier->legacy_eid);
                        if (!eid_str) {
                            sink.fail_invalid(loia::move(eid_str.error()));
                            return;
                        }
                        unsupported(sink, ExportWarningObject{loia::move(kind), loia::move(*eid_str)}, detail);
                    } else
                        reject(*item, detail);
                }
            }
        }
        if (stopped()) return;
        auto &features = plan.features;
        if (item->is_text_base() && to_text_base(item)->text_style_type() == TextStyleType::JIANPU_NUMBER)
            reject(*item, loia::format("{}/style jianpu_number", item->type_name()));
        if (item->is_slur_tie()) {
            auto mask = to_slur_tie(item)->mask_slur_tie();
            if (mask != AutoOnOff::AUTO &&
                !(mask == AutoOnOff::OFF && !score.style().style_b(item->is_slur() ? Sid::MASK_SLURS : Sid::MASK_TIES)))
                reject(*item, loia::format("{}/maskSlurTie", item->type_name()));
        }
        if (item->is_spanner() && !item->is_hairpin() && !item->is_ottava() && !item->is_pedal() && !item->is_volta()) {
            constexpr auto pid = Pid::TEXT_SIZE_SPATIUM_DEPENDENT;
            const bool writes_property =
                item->is_text_line_base() ||
                loia::any_of(item->styled_properties()->begin(), item->styled_properties()->end(),
                             [](const StyledProperty &p) noexcept { return p.pid == Pid::TEXT_SIZE_SPATIUM_DEPENDENT; });
            if (writes_property && !item->is_styled(pid) && item->get_property(pid) != item->property_default(pid))
                reject(*item, loia::format("{}/textSizeIsSpatiumDependent", item->type_name()));
        }
        if (item->is_spanner() && !item->is_slur_tie()) {
            line_segments(*to_spanner(item), AuthoredChildRole::SPANNER_SEGMENT);
            if (item->is_guitar_bend()) line_segments(*to_spanner(item), AuthoredChildRole::HOLD_LINE);
        }
        switch (item->type()) {
            case ElementType::LYRICS: {
                features.lyrics = true;
                const auto *lyrics = to_lyrics(item);
                if (lyrics_center_between_staves(*lyrics)) reject(*item, "Lyrics/centerBetweenStaves");
                if (const auto *line = lyrics->separator(); line && !line->generated()) inspect(line);
                break;
            }
            case ElementType::PARTIAL_LYRICSLINE:
                features.lyrics = true;
                if (score.nstaves() > 1 && to_partial_lyrics_line(item)->center_between_staves() == AutoOnOff::ON)
                    reject(*item, "PartialLyricsLine/centerBetweenStaves");
                break;
            case ElementType::SLUR:
            case ElementType::HAMMER_ON_PULL_OFF: features.slurs = true; break;
            case ElementType::TIE:
            case ElementType::PARTIAL_TIE:
            case ElementType::LAISSEZ_VIB: features.ties = true; break;
            case ElementType::HAIRPIN:
            case ElementType::PEDAL:
            case ElementType::DYNAMIC:
            case ElementType::EXPRESSION: features.dynamics = true; break;
            case ElementType::BAR_LINE: {
                const auto *bar = to_bar_line(item);
                features.dashed_bars |= bar->bar_line_type() == BarLineType::DASHED;
                for (auto *child : bar->el()) inspect(child);
                break;
            }
            case ElementType::TREMOLO_SINGLECHORD: {
                auto type = static_cast<const TremoloSingleChord *>(item)->tremolo_type();
                if (!(type >= TremoloType::R8 && type <= TremoloType::R64) && type != TremoloType::BUZZ_ROLL)
                    reject(*item, loia::format("TremoloSingleChord subtype {}", TConv::to_xml(type)));
                break;
            }
            case ElementType::TREMOLO_TWOCHORD: {
                auto *t = static_cast<const TremoloTwoChord *>(item);
                if (t->tremolo_type() < TremoloType::C8 || t->tremolo_type() > TremoloType::C64)
                    reject(*item, loia::format("TremoloTwoChord subtype {}", TConv::to_xml(t->tremolo_type())));
                if (t->get_property(Pid::STEM_DIRECTION) != t->property_default(Pid::STEM_DIRECTION))
                    reject(*item, "TremoloTwoChord/StemDirection");
                fragments(t->authored_overrides, t->direction_idx(), *item);
                break;
            }
            case ElementType::BEAM: {
                auto *b = to_beam(item);
                fragments(b->authored_overrides, b->direction_idx(), *item);
                break;
            }
            case ElementType::CHORDLINE: {
                auto *line = to_chord_line(item);
                if (line->chord_line_type() != ChordLineType::NOTYPE && !line->is_wavy() && line->has_source_offsets()) {
                    const auto offsets_res = line->xml_source_offsets();
                    if (!offsets_res) {
                        reject(*item, loia::String(offsets_res.error()));
                        break;
                    }
                    const auto &offsets = *offsets_res;
                    for (unsigned i = 0; i < 4; ++i)
                        if ((!line->is_straight() || i == 0 || i == 3) && !offsets[i].is_null())
                            reject(*item, loia::format("ChordLine/o{}", i + 1));
                }
                break;
            }
            case ElementType::KEYSIG:
                if (to_key_sig(item)->jianpu_numbering() != JianpuNumbering::FOLLOW_SCORE_KEY) reject(*item, "KeySig Jianpu numbering");
                break;
            case ElementType::HARMONY:
                if (item->get_property(Pid::EXCLUDE_VERTICAL_ALIGN).to_bool()) reject(*item, "Harmony/excludeVerticalAlign");
                if (to_harmony(item)->root_case() < NoteCaseType::AUTO || to_harmony(item)->root_case() > NoteCaseType::UPPER)
                    reject(*item, "Harmony/rootCase");
                if (to_harmony(item)->bass_case() < NoteCaseType::AUTO || to_harmony(item)->bass_case() > NoteCaseType::UPPER)
                    reject(*item, "Harmony/bassCase");
                break;
            case ElementType::MEASURE_REPEAT:
                if (!to_measure_repeat(item)->number_offset().is_zero()) reject(*item, "MeasureRepeat/measureRepeatNumberOffset");
                break;
            case ElementType::GUITAR_BEND:
                if (to_guitar_bend(item)->bend_type() > GuitarBendType::SCOOP) reject(*item, "GuitarBend/guitarBendType");
                break;
            case ElementType::STAFFTYPE_CHANGE: {
                auto *change = to_staff_type_change(item);
                if (auto *type = change->staff_type()) {
                    check_staff_type(*type, *item);
                    auto *initial = change->staff()->staff_type(Fraction(0, 1));
                    if (type->staff_label() != initial->staff_label() ||
                        type->instrument_label_visibility() != initial->instrument_label_visibility())
                        reject(*item, "StaffTypeChange staff label or instrument label visibility");
                }
                break;
            }
            case ElementType::INSTRUMENT_CHANGE:
                instrument(*item, *to_instrument_change(item)->instrument(), *item->part(), item->tick());
                break;
            case ElementType::STAFF_STATE:
                if (auto *state = to_staff_state(item); state->staff_state_type() == StaffStateType::INSTRUMENT)
                    instrument(*item, *state->instrument(), *state->part(), state->tick());
                break;
            case ElementType::NOTE: {
                auto *note = to_note(item);
                inspect(note->incoming_partial_tie());
                inspect(note->outgoing_partial_tie());
                inspect(note->laissez_vib());
                break;
            }
            case ElementType::SYMBOL:
            case ElementType::FSYMBOL:
                for (auto *leaf : static_cast<const BSymbol *>(item)->leafs()) inspect(leaf);
                break;
            case ElementType::ORNAMENT: inspect(to_ornament(item)->cue_note_chord()); break;
            case ElementType::ACCIDENTAL:
            case ElementType::AMBITUS:
            case ElementType::ARPEGGIO:
            case ElementType::ARTICULATION:
            case ElementType::BAGPIPE_EMBELLISHMENT:
            case ElementType::BEND:
            case ElementType::HBOX:
            case ElementType::VBOX:
            case ElementType::FBOX:
            case ElementType::TBOX:
            case ElementType::BREATH:
            case ElementType::CHORD:
            case ElementType::CHORD_BRACKET:
            case ElementType::CLEF:
            case ElementType::CAPO:
            case ElementType::FERMATA:
            case ElementType::FIGURED_BASS:
            case ElementType::FIGURED_BASS_ITEM:
            case ElementType::FINGERING:
            case ElementType::FRET_DIAGRAM:
            case ElementType::GLISSANDO:
            case ElementType::GRADUAL_TEMPO_CHANGE:
            case ElementType::HARMONIC_MARK:
            case ElementType::HARP_DIAGRAM:
            case ElementType::HOOK:
            case ElementType::JUMP:
            case ElementType::LAYOUT_BREAK:
            case ElementType::LET_RING:
            case ElementType::LYRICSLINE:
            case ElementType::MARKER:
            case ElementType::MEASURE_NUMBER:
            case ElementType::MMREST_RANGE:
            case ElementType::NOTEDOT:
            case ElementType::NOTELINE:
            case ElementType::OTTAVA:
            case ElementType::PALM_MUTE:
            case ElementType::PARENTHESIS:
            case ElementType::PICK_SCRAPE:
            case ElementType::PLAY_COUNT_TEXT:
            case ElementType::PLAYTECH_ANNOTATION:
            case ElementType::RASGUEADO:
            case ElementType::REHEARSAL_MARK:
            case ElementType::REST:
            case ElementType::SPACER:
            case ElementType::STAFF_TEXT:
            case ElementType::STEM:
            case ElementType::STEM_SLASH:
            case ElementType::STICKING:
            case ElementType::STRING_TUNINGS:
            case ElementType::SYSTEM_DIVIDER:
            case ElementType::SYSTEM_TEXT:
            case ElementType::SOUND_FLAG:
            case ElementType::TAPPING:
            case ElementType::TAPPING_TEXT:
            case ElementType::TEMPO_TEXT:
            case ElementType::TEXT:
            case ElementType::TEXTLINE:
            case ElementType::TIMESIG:
            case ElementType::TREMOLOBAR:
            case ElementType::TRILL:
            case ElementType::TUPLET:
            case ElementType::VIBRATO:
            case ElementType::VOLTA:
            case ElementType::WHAMMY_BAR:
            case ElementType::DEAD_SLAPPED: break;
            default:
                reject(*item, loia::format("{}/{}", item->parent() ? item->parent()->type_name() : "Score", item->type_name()));
                return;
        }
        if (item->is_chord_rest()) {
            const auto *cr = to_chord_rest(item);
            if (const auto *beam = cr->authored_beam(); beam && !beam->generated()) inspect(beam);
            for (auto *tuplet = cr->tuplet(); tuplet; tuplet = tuplet->tuplet()) inspect(tuplet);
        }
        for_each_owned_item_child(*item, [&](const EngravingItem *child) { inspect(child); });
    }

    static bool voice_item(ElementType type) {
        switch (type) {
            case ElementType::CLEF:
            case ElementType::KEYSIG:
            case ElementType::TIMESIG:
            case ElementType::CHORD:
            case ElementType::REST:
            case ElementType::TUPLET:
            case ElementType::BEAM:
            case ElementType::DYNAMIC:
            case ElementType::TEMPO_TEXT:
            case ElementType::TEXT:
            case ElementType::STAFF_TEXT:
            case ElementType::SYSTEM_TEXT:
            case ElementType::EXPRESSION:
            case ElementType::REHEARSAL_MARK:
            case ElementType::PLAYTECH_ANNOTATION:
            case ElementType::LYRICS:
            case ElementType::ARTICULATION:
            case ElementType::ORNAMENT:
            case ElementType::ARPEGGIO:
            case ElementType::FERMATA:
            case ElementType::BAR_LINE:
            case ElementType::BREATH:
            case ElementType::FRET_DIAGRAM:
            case ElementType::HARMONY:
            case ElementType::FINGERING:
            case ElementType::FIGURED_BASS:
            case ElementType::STICKING:
            case ElementType::AMBITUS:
            case ElementType::CAPO:
            case ElementType::HARP_DIAGRAM:
            case ElementType::STAFFTYPE_CHANGE:
            case ElementType::STAFF_STATE:
            case ElementType::STRING_TUNINGS:
            case ElementType::SYMBOL:
            case ElementType::FSYMBOL:
            case ElementType::MEASURE_NUMBER:
            case ElementType::MMREST_RANGE:
            case ElementType::PLAY_COUNT_TEXT:
            case ElementType::BEND:
            case ElementType::WHAMMY_BAR:
            case ElementType::TREMOLOBAR:
            case ElementType::CHORDLINE:
            case ElementType::INSTRUMENT_CHANGE:
            case ElementType::MARKER:
            case ElementType::JUMP:
            case ElementType::SPACER:
            case ElementType::MEASURE_REPEAT:
            case ElementType::LAYOUT_BREAK:
            case ElementType::STAVE_SHARING_LABEL: return true;
            default: return false;
        }
    }

    void notation() {
        for (auto *m = score.first_measure(); m; m = m->next_measure()) {
            if (stopped() || !poll() || !charge(2 * sizeof(m))) return;
            measures.push_back(m);
        }
        for (staff_idx_t staff = 0; staff < score.nstaves(); ++staff) {
            int ordinal = 0;
            for (auto *base = score.first(); base; base = base->next()) {
                if (stopped() || !poll()) return;
                if (!base->is_measure()) {
                    if (!staff) inspect(base);
                    continue;
                }
                const auto *measure = to_measure(base);
                for (auto *item : measure->el()) {
                    if (stopped()) return;
                    if (!item->generated() && (item->staff_idx() == staff || (!staff && item->system_flag()))) inspect(item);
                }
                const auto &row = measure->mstaves()[staff];
                if (auto *n = row.measure_number(); n && !n->generated()) inspect(n);
                if (auto *r = row.mm_range_text(); r && !r->generated()) inspect(r);
                for (track_idx_t track = staff * voices; track < (staff + 1) * voices; ++track) {
                    for (auto *seg = measure->first(); seg; seg = seg->next()) {
                        if (stopped() || !poll()) return;
                        auto visit = [&](const EngravingItem *item) {
                            if (stopped() || !item || item->generated() || item->is_layout_copy()) return;
                            occupied.insert({measure, track});
                            if (!voice_item(item->type())) reject(*item, loia::format("voice/{}", item->type_name()));
                            inspect(item);
                        };
                        for (auto *a : seg->annotations())
                            if (a->track() == track) visit(a);
                        const auto *item = seg->element(track);
                        visit(item);
                        if (stopped() || !item || item->generated() || !item->is_chord_rest()) continue;
                        auto loc = Location::absolute();
                        loc.set_measure(ordinal);
                        loc.set_track(static_cast<int>(track));
                        loc.set_frac(seg->tick() - measure->tick());
                        if (item->is_chord())
                            index_chord(*to_chord(item), loc);
                        else if (item->type() == ElementType::REST && !to_rest(item)->is_gap())
                            locations.emplace(item, loc);
                    }
                }
                ++ordinal;
            }
        }
    }

    loia::Optional<Location> voice_endpoint(Fraction tick, track_idx_t track) const {
        if (track / voices >= score.nstaves()) return loia::nullopt;
        auto it = loia::upper_bound(measures.begin(), measures.end(), tick,
                                    [](const Fraction &t, const Measure *m) noexcept { return t < m->tick(); });
        if (it == measures.begin()) return loia::nullopt;
        --it;
        if (tick > (*it)->end_tick()) return loia::nullopt;
        auto loc = Location::absolute();
        loc.set_track(static_cast<int>(track));
        loc.set_measure(static_cast<int>(it - measures.begin()));
        loc.set_frac(tick - (*it)->tick());
        return loc;
    }

    static bool voice_spanner(ElementType type) {
        switch (type) {
            case ElementType::HAIRPIN:
            case ElementType::PEDAL:
            case ElementType::OTTAVA:
            case ElementType::TRILL:
            case ElementType::TEXTLINE:
            case ElementType::GRADUAL_TEMPO_CHANGE:
            case ElementType::LET_RING:
            case ElementType::PALM_MUTE:
            case ElementType::VIBRATO:
            case ElementType::WHAMMY_BAR:
            case ElementType::PICK_SCRAPE:
            case ElementType::PARTIAL_LYRICSLINE:
            case ElementType::HARMONIC_MARK:
            case ElementType::RASGUEADO:
            case ElementType::VOLTA: return true;
            default: return false;
        }
    }

    void place(const Spanner &sp, bool start, const EngravingItem *owner, Location here, Location other) {
        other.to_relative(here);
        Write470SpannerPlacement event{&sp, start, here, other};
        if (!charge(2 * sizeof(event))) return;
        if (!owner) {
            const auto track = static_cast<track_idx_t>(here.track());
            const auto *measure = measures[here.measure()];
            for (auto t = track - track % voices; t <= track; ++t)
                if (!occupied.contains({measure, t})) plan.empty_voice_tracks.insert({measure, t});
            plan.voice_events[{measure, track}].push_back(event);
        } else if (owner->is_note())
            plan.note_connectors[to_note(owner)].push_back(event);
        else
            plan.chordrest_connectors[to_chord_rest(owner)].push_back(event);
    }

    void pair(const Spanner &sp, const Note *back) {
        if (stopped() || !poll()) return;
        auto *start = sp.start_element();
        auto *end = sp.end_element();
        if (sp.is_slur() && (sp.generated() || !start || !end ||
                             (start == end && to_slur(&sp)->partial_spanner_direction() == PartialSpannerDirection::NONE)))
            return;
        inspect(&sp);
        if (stopped()) return;
        const auto endpoint_detail = [&] { return loia::format("{} endpoint mapping", sp.type_name()); };
        if (sp.score() != &score || !sp.eid().is_valid()) {
            reject(sp, endpoint_detail());
            return;
        }
        auto anchor = sp.anchor();
        if (anchor == Spanner::Anchor::NOTE || anchor == Spanner::Anchor::CHORDREST) {
            auto a = locations.find(start), b = locations.find(end);
            if (a == locations.end() || b == locations.end() || !start->eid().is_valid() || !end->eid().is_valid()) {
                reject(sp, endpoint_detail());
                return;
            }
            if (anchor == Spanner::Anchor::NOTE) {
                if (!start->is_note() || !end->is_note() ||
                    !(sp.type() == ElementType::TIE || sp.is_glissando() || sp.is_note_line() || sp.is_guitar_bend() ||
                      sp.type() == ElementType::TEXTLINE)) {
                    reject(sp, endpoint_detail());
                    return;
                }
                const auto *first = to_note(start);
                if (back && (back != end || (sp.is_tie() ? first->tie_for_non_partial() != &sp :
                                                           !muse::contains(first->spanner_for_ids(), SpannerId{sp.dom_id()})))) {
                    reject(sp, endpoint_detail());
                    return;
                }
            } else if (!start->is_chord_rest() || !end->is_chord_rest() ||
                       (sp.type() != ElementType::SLUR && sp.type() != ElementType::HAMMER_ON_PULL_OFF)) {
                reject(sp, endpoint_detail());
                return;
            }
            place(sp, true, start, a->second, b->second);
            if (stopped()) return;
            place(sp, false, end, b->second, a->second);
            return;
        }
        if (back || !voice_spanner(sp.type())) {
            reject(sp, endpoint_detail());
            return;
        }
        auto a = voice_endpoint(sp.tick(), sp.track());
        auto b =
            voice_endpoint(sp.is_volta() && end && end->is_measure() ? to_measure(end)->end_tick() : sp.tick2(), sp.effective_track2());
        if (!a || !b) {
            reject(sp, endpoint_detail());
            return;
        }
        place(sp, true, nullptr, *a, *b);
        if (stopped()) return;
        place(sp, false, nullptr, *b, *a);
    }

    void connectors() {
        loia::HashSet<const Spanner *> pending;
        for (auto [tick, sp] : score.spanner_map().map()) {
            if (stopped() || !poll()) return;
            if (!sp->generated()) pending.insert(sp);
        }
        for (auto [tick, sp] : score.spanner_map().map()) {
            if (stopped() || !poll()) return;
            if (!pending.contains(sp)) continue;
            if (sp->has_links()) {
                auto *main = to_spanner(sp->main_linked_element());
                if (pending.erase(main)) pair(*main, nullptr);
                if (stopped()) return;
            }
            if (pending.erase(sp)) pair(*sp, nullptr);
        }
        for (const auto *note : emitted_notes) {
            if (stopped() || !poll()) return;
            if (const auto *tie = note->tie_for_non_partial()) {
                const auto *end = tie->end_element();
                if (!end || !end->is_note() || !locations.contains(end) || to_note(end)->tie_back_non_partial() != tie)
                    reject(*tie, "Tie endpoint mapping");
            }
            for (const auto *sp : note->spanner_for()) {
                if (stopped()) return;
                const auto *end = sp->end_element();
                if (!end || !end->is_note() || !locations.contains(end)) {
                    reject(*sp, loia::format("{} endpoint mapping", sp->type_name()));
                    continue;
                }
                const auto &back = to_note(end)->spanner_back();
                if (loia::find(back.begin(), back.end(), sp) == back.end())
                    reject(*sp, loia::format("{} endpoint mapping", sp->type_name()));
            }
            if (stopped()) return;
            if (auto *tie = note->tie_back_non_partial()) pair(*tie, note);
            for (auto *sp : note->spanner_back()) {
                if (stopped()) return;
                pair(*sp, note);
            }
        }
        for (auto &[key, events] : plan.voice_events) {
            if (stopped()) return;
            // Pairs with the same tick retain the source map's order, start before end.
            if (!stable_sort_with_poll(events, [](const auto &a, const auto &b) { return a.location.frac() < b.location.frac(); })) return;
        }
    }
};

bool legacy_excerpt_tracks(const Excerpt &excerpt, Write470ScorePlan &plan) {
    const Score &score = *excerpt.excerpt_score();
    const auto tracks = excerpt.compute_tracks_mapping();
    if (tracks.empty() || tracks.size() == excerpt.nstaves() * voices) return true;

    const auto *master = score.master_score();
    const auto source_track_count = master->nstaves() * voices;
    const auto destination_track_count = score.nstaves() * voices;
    if (!charge(destination_track_count * sizeof(track_idx_t) + master->nstaves())) return false;
    auto source_tracks = loia::Vec<track_idx_t>::filled(destination_track_count, muse::nidx);
    for (auto [src, dst] : tracks) {
        if (!poll()) return false;
        plan.legacy_excerpt_tracks.push_back({src, dst});
        if (src >= source_track_count || dst >= destination_track_count || source_tracks[dst] != muse::nidx) return false;
        source_tracks[dst] = src;
    }

    // The 4.7.6 reader initially allocates staff IDs in file order. It applies
    // Tracklist to those IDs, then reconciles IDs from links and rebuilds tracks.
    auto assigned = loia::Vec<bool>::filled(master->nstaves(), false);
    for (const auto *staff : score.staves()) {
        if (!poll()) return false;
        const auto local = staff->idx();
        auto linked = local;
        if (staff->has_links()) {
            for (const auto *item : staff->link_list()) {
                if (!poll()) return false;
                if (item->score() != master) continue;
                const auto index = static_cast<const Staff *>(item)->idx();
                if (assigned[index]) continue;
                assigned[index] = true;
                linked = index;
                break;
            }
        }

        const auto first = local * voices;
        auto next = first;
        if (linked < master->nstaves()) {
            for (voice_idx_t voice = 0; voice < voices; ++voice) {
                if (local < master->nstaves() && source_tracks[next] != first + voice) continue;
                if (source_tracks[next] != linked * voices + voice) return false;
                ++next;
            }
        }
        for (; next < first + voices; ++next)
            if (source_tracks[next] != muse::nidx) return false;
    }
    return true;
}

void page_locks(const Score &score, LossySink &sink) {
    for (const auto &lock : score.page_locks()->all_locks()) {
        if (sink.stopped() || !poll()) return;
        auto start_eid = eid_to_string(lock.start_mb()->eid());
        if (!start_eid) {
            sink.fail_invalid(loia::move(start_eid.error()));
            return;
        }
        auto end_eid = eid_to_string(lock.end_mb()->eid());
        if (!end_eid) {
            sink.fail_invalid(loia::move(end_eid.error()));
            return;
        }
        sink.record({"B470_PAGE_LOCK_DROPPED", "Page lock was removed.",
                     ExportWarningObject{"page_lock", loia::format("{}..{}", *start_eid, *end_eid)}},
                    /*default_refuse=*/false);
    }
}

struct ProgressScope {
    ::engrave::testing::Write470Progress saved = ::engrave::testing::progress;

    ProgressScope() { ::engrave::testing::progress = {::engrave::testing::Write470Progress::Stage::CONVERTING}; }

    ~ProgressScope() { ::engrave::testing::progress = saved; }
};

Write470Plan invalid_plan(loia::String message) {
    Write470Plan result;
    result.refusal = Write470Refusal{ErrorCode::INVALID_ARGUMENT, loia::move(message)};
    return result;
}
} // namespace

Write470Plan build_write470_plan(const Score &selected, loia::Optional<Write470Validator> style,
                                 loia::Optional<Write470Validator> chord_list) {
    ProgressScope progress;
    Write470Plan result;
    if (!poll()) return Write470Plan{};
    if (auto &fault = ::engrave::write470::warning_identity_test_fault(); fault) {
        result.warnings.push_back(loia::move(*fault));
        fault.reset();
        if (auto norm = normalize_warnings(result.warnings); !norm) return invalid_plan(loia::move(norm.error()));
        if (budget_failed()) return Write470Plan{};
    }
    loia::Vec<loia::Pair<const Score *, const Excerpt *>> scores;
    scores.push_back({&selected, nullptr});
    if (selected.is_master())
        for (auto *e : selected.master_score()->excerpts()) {
            if (!poll()) return Write470Plan{};
            if (auto *excerpt = e->excerpt_score()) scores.push_back({excerpt, e});
        }
    loia::Optional<loia::String> invalid_error;
    loia::Vec<ExportWarning> tie_refusals;
    for (const auto &[score, excerpt] : scores) {
        check_score_ties(*score, result.warnings, tie_refusals, invalid_error);
        if (budget_failed()) return Write470Plan{};
        if (invalid_error) return invalid_plan(loia::move(*invalid_error));
    }
    if (!tie_refusals.empty()) {
        for (auto &warning : tie_refusals) result.warnings.push_back(loia::move(warning));
        if (auto norm = normalize_warnings(result.warnings); !norm) return invalid_plan(loia::move(norm.error()));
        if (budget_failed()) return Write470Plan{};
        result.refusal = Write470Refusal{ErrorCode::UNSUPPORTED, "Cannot write 4.70: tied notes have different pitches."};
        return result;
    }
    loia::Vec<ExportWarning> blocked;
    LossySink sink{result.warnings, blocked, invalid_error};
    if (const auto automation = selected.master_score()->automation_data()) {
        bool authored = false;
        for (const auto &[key, curve] : (*automation)->curves()) {
            for (const auto &[tick, point] : curve) {
                if (!poll()) return Write470Plan{};
                if (!point.generated) {
                    authored = true;
                    break;
                }
            }
            if (authored) break;
        }
        if (authored) {
            unsupported(sink, selected, "an authored automation curve");
            if (budget_failed()) return Write470Plan{};
            if (invalid_error) return invalid_plan(loia::move(*invalid_error));
        }
    }
    for (const auto &[score, excerpt] : scores) {
        if (!poll() || !charge(sizeof(Write470ScorePlan))) return Write470Plan{};
        auto &plan = result.scores[score];
        ScorePlanner planner{*score, plan, sink};
        if (excerpt) {
            auto id = excerpt->initial_part_id();
            if (id.is_valid() && id.to_uint64() > loia::max_value<int>())
                planner.reject(*score, "initialPartId outside the legacy integer range");
            if (sink.stopped()) break;
            const bool tracks_ok = legacy_excerpt_tracks(*excerpt, plan);
            if (sink.stopped()) break;
            if (!tracks_ok) planner.reject(*score, "embedded excerpt Tracklist that changes when read by 4.7.6");
        }
        if (sink.stopped()) break;
        planner.parts();
        if (sink.stopped()) break;
        planner.notation();
        if (sink.stopped()) break;
        planner.connectors();
        if (sink.stopped()) break;
        if (style) {
            auto detail = (*style)(*score, plan.features);
            if (sink.stopped()) break;
            if (detail) planner.reject(*score, *detail);
        }
        if (sink.stopped()) break;
        if (chord_list) {
            auto detail = (*chord_list)(*score, plan.features);
            if (sink.stopped()) break;
            if (detail) planner.reject(*score, *detail);
        }
        if (sink.stopped()) break;
        if (score != &selected) page_locks(*score, sink);
        if (sink.stopped()) break;
    }
    if (budget_failed()) return Write470Plan{};
    if (invalid_error) return invalid_plan(loia::move(*invalid_error));

    page_locks(selected, sink);
    if (budget_failed()) return Write470Plan{};
    if (invalid_error) return invalid_plan(loia::move(*invalid_error));

    for (const auto &[score, excerpt] : scores) {
        warn_active_instrument_groups(*score, sink);
        if (budget_failed()) return Write470Plan{};
        if (invalid_error) return invalid_plan(loia::move(*invalid_error));
    }
    if (!blocked.empty()) {
        loia::String message = "This score contains content the 4.70 writer cannot convert.";
        for (const auto &warning : result.warnings) {
            if (!poll()) return Write470Plan{};
            message.push_back('\n');
            message.append(warning.message);
        }
        for (auto &warning : blocked) {
            if (!poll()) return Write470Plan{};
            message.push_back('\n');
            message.append(warning.message);
            if (warning.code == "B470_UNSUPPORTED_FEATURE")
                warning.message = "Cannot write 4.70: the source feature has no defined downgrade.";
            result.warnings.push_back(loia::move(warning));
        }
        result.refusal = Write470Refusal{ErrorCode::UNSUPPORTED, loia::move(message)};
    }
    if (auto norm = normalize_warnings(result.warnings); !norm) return invalid_plan(loia::move(norm.error()));
    if (budget_failed()) return Write470Plan{};
    return result;
}
} // namespace mu::engraving::write

namespace engrave::write470 {
loia::Optional<ExportWarning> &warning_identity_test_fault() {
    thread_local loia::Optional<ExportWarning> fault;
    return fault;
}
} // namespace engrave::write470
