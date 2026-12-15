// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.semantic;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::score::semantic {
namespace {

loia::Unexpected<engrave::Error> invalid_arg(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, loia::move(message)});
}

constexpr int signed_index(loia::usize idx) noexcept { return idx == engrave::base::nidx ? -1 : static_cast<int>(idx); }

bool contains_sorted(loia::Span<const int> values, int target) noexcept {
    const auto it = loia::lower_bound(values.begin(), values.end(), target);
    return it != values.end() && *it == target;
}

int mark_payload_rank(ElementType type) noexcept {
    switch (type) {
        case ElementType::DYNAMIC: return 0;
        case ElementType::FERMATA: return 1;
        case ElementType::HARMONY: return 2;
        case ElementType::EXPRESSION:
        case ElementType::STAFF_TEXT:
        case ElementType::SYSTEM_TEXT:
        case ElementType::REHEARSAL_MARK: return 3;
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT: return 4;
        case ElementType::LYRICS: return 5;
        case ElementType::ARPEGGIO:
        case ElementType::CHORD_BRACKET: return 6;
        case ElementType::TREMOLO_SINGLECHORD:
        case ElementType::TREMOLO_TWOCHORD: return 7;
        case ElementType::CLEF: return 8;
        case ElementType::BAR_LINE: return 9;
        default: return 10 + static_cast<int>(type);
    }
}

void append_event_marks(const ChordRest &source, const Segment *segment, Fraction rtick, staff_idx_t staff, voice_idx_t voice,
                        MarkOwner owner, MarkAttachmentView attachment, loia::Vec<MarkView> &out) {
    auto push = [&](const EngravingItem *item) {
        if (!item || item->generated()) return;
        out.push_back(MarkView{
            .item = item,
            .segment = segment,
            .part = item->part(),
            .owner = owner,
            .scope = MarkScope::VOICE,
            .staff = staff,
            .voice = voice,
            .rtick = rtick,
            .link_group = item->link_group_id(),
            .attachment = attachment,
        });
    };
    for (const auto *lyric : source.lyrics()) push(lyric);
    if (!source.is_chord()) return;
    const auto &chord = *to_chord(&source);
    for (const auto *articulation : chord.articulations()) push(articulation);
    push(chord.arpeggio());
    push(chord.tremolo_single_chord());
    if (const auto *tremolo = chord.tremolo_two_chord(); tremolo && tremolo->chord1() == &chord) push(tremolo);
}

MeasureMarksSnapshot build_measure_marks(const Measure &measure) {
    MeasureMarksSnapshot snapshot;
    for (const auto *segment = measure.first(); segment; segment = segment->next()) {
        const Fraction rtick = segment->rtick().reduced();
        if (!segment->is_chord_rest_type()) {
            for (const auto *item : segment->elist()) {
                if (!item || item->generated()) continue;
                snapshot.marks.push_back(MarkView{
                    .item = item,
                    .segment = segment,
                    .part = item->part(),
                    .owner = MarkOwner::SEGMENT_ELEMENT,
                    .scope = MarkScope::STAFF,
                    .staff = item->staff_idx(),
                    .voice = engrave::base::nidx,
                    .rtick = rtick,
                    .link_group = item->link_group_id(),
                });
            }
        }
        for (const auto *annotation : segment->annotations()) {
            if (!annotation || annotation->generated()) continue;
            MarkOwner owner = MarkOwner::SEGMENT_ANNOTATION;
            const EngravingItem *target = annotation;
            if (annotation->is_fret_diagram()) {
                target = to_fret_diagram(annotation)->harmony();
                if (!target || target->generated()) continue;
                owner = MarkOwner::FRET_DIAGRAM;
            }
            const MarkScope scope = mark_scope(*target);
            staff_idx_t staff = engrave::base::nidx;
            voice_idx_t voice = engrave::base::nidx;
            if (scope != MarkScope::SYSTEM) {
                if (target->track() == engrave::base::nidx) continue;
                staff = target->staff_idx();
                if (scope == MarkScope::VOICE) voice = target->voice();
            }
            snapshot.marks.push_back(MarkView{
                .item = target,
                .segment = segment,
                .part = target->part(),
                .owner = owner,
                .scope = scope,
                .staff = staff,
                .voice = voice,
                .rtick = rtick,
                .link_group = target->link_group_id(),
            });
        }
        if (segment->is_chord_rest_type()) {
            for (const auto *item : segment->elist()) {
                if (!item || (!item->is_chord() && !item->is_rest() && !item->is_measure_repeat())) continue;
                if (item->is_rest() && to_rest(item)->is_gap()) continue;
                const auto *cr = to_chord_rest(item);
                const staff_idx_t staff = cr->staff_idx();
                const voice_idx_t voice = cr->voice();
                MarkAttachmentView attachment{.event = cr};
                append_event_marks(*cr, segment, rtick, staff, voice, MarkOwner::CHORD_REST, attachment, snapshot.marks);
                if (!cr->is_chord()) continue;
                const auto &chord = *to_chord(cr);
                for (bool after : loia::Array{false, true}) {
                    int ordinal = 0;
                    const auto graces = after ? chord.grace_notes_after() : chord.grace_notes_before();
                    for (const auto *grace : graces) {
                        attachment.grace = grace;
                        attachment.grace_after = after;
                        attachment.grace_ordinal = ordinal++;
                        append_event_marks(*grace, segment, rtick, staff, voice, MarkOwner::GRACE_CHORD, attachment, snapshot.marks);
                    }
                }
            }
        }
    }
    loia::stable_sort(snapshot.marks.begin(), snapshot.marks.end(), mark_order);
    return snapshot;
}

struct ScoreCacheKey {
    loia::u64 document_id = 0;
    DomId score_dom_id{};

    inline friend bool operator==(const ScoreCacheKey &, const ScoreCacheKey &) noexcept = default;
};

constexpr loia::u64 dom_id_key(DomId id) noexcept { return (static_cast<loia::u64>(id.slot) << 32) | static_cast<loia::u64>(id.gen_type); }

struct ScoreCacheKeyHash {
    using is_avalanching = void;

    inline loia::u64 operator()(const ScoreCacheKey &key) const noexcept {
        return loia::hash_combine(loia::Hash<loia::u64>{}(key.document_id), loia::Hash<loia::u64>{}(dom_id_key(key.score_dom_id)));
    }
};

struct ScoreCacheEpoch {
    loia::u64 source_revision = 0;
    loia::u64 projection_epoch = 0;
    loia::u64 normalize_generation = 0;
    loia::u64 style_revision = 0;

    inline friend bool operator==(const ScoreCacheEpoch &, const ScoreCacheEpoch &) noexcept = default;
};

struct MeasureCacheEntry {
    loia::u64 structure_sig = 0;
    loia::Arc<const MeasureMarksSnapshot> snapshot;
};

struct ScoreProjectionCacheEntry {
    ScoreCacheEpoch epoch;
    loia::u64 lru_clock = 0;
    loia::HashMap<loia::u64, MeasureCacheEntry> measures;
};

loia::u64 measure_structure_signature(const Measure &measure) noexcept {
    loia::u64 h = 0x9e3779b97f4a7c15ULL;
    for (const auto *seg = measure.first(); seg; seg = seg->next()) {
        h = loia::hash_combine(h, dom_id_key(seg->dom_id()));
        h = loia::hash_combine(h, static_cast<loia::u64>(seg->elist_ids().size()));
        h = loia::hash_combine(h, static_cast<loia::u64>(seg->annotation_ids().size()));
    }
    return h;
}

struct ThreadProjectionCache {
    static constexpr loia::usize max_scores = 16;

    loia::HashMap<ScoreCacheKey, ScoreProjectionCacheEntry, ScoreCacheKeyHash> scores;
    loia::u64 clock = 0;
    ProjectionCacheStats stats;

    void evict_if_full() {
        if (scores.size() < max_scores) return;
        ScoreCacheKey oldest_key{};
        loia::u64 oldest_clock = loia::max_value<loia::u64>();
        bool found = false;
        for (const auto &[key, entry] : scores) {
            if (!found || entry.lru_clock < oldest_clock) {
                oldest_key = key;
                oldest_clock = entry.lru_clock;
                found = true;
            }
        }
        if (found) scores.erase(oldest_key);
    }
};

ThreadProjectionCache &thread_cache() noexcept {
    thread_local ThreadProjectionCache cache;
    return cache;
}

bool can_use_cache(const Score *score, const MasterScore *master, const Measure &measure) noexcept {
    if (!score || !master) return false;
    if (score->dom_id().is_null() || measure.dom_id().is_null()) return false;
    if (score->normalize_state.dirty() || score->normalize_state.repair_dirty()) return false;
    if (const auto *session = master->mutation_session(); session && session->is_active()) return false;
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Pitch projection
// ---------------------------------------------------------------------------

PitchView pitch_view(const Note &note) noexcept {
    const int stored = note.pitch();
    const int tpc_concert = note.tpc1();
    const int tpc_written = note.tpc2();
    const Staff *staff = note.staff();
    const Chord *chord = note.chord();
    if (!staff || !chord) return {stored, stored, stored, tpc_concert, tpc_written};
    const Fraction tick = chord->tick();
    if (staff->is_drum_staff(tick)) return {stored, stored, stored, tpc_concert, tpc_written};
    const auto transpose = staff->transpose(tick);
    const int notated = stored - transpose.chromatic;
    // Ottavas change the octave without respelling the pitch class. Playback-only capos do not.
    const int sounding = stored + staff->pitch_offset(tick) + note.linked_ottava_pitch_offset();
    return {stored, notated, sounding, tpc_concert, tpc_written};
}

int effective_ottava_offset(const Staff &staff, const Fraction &tick, int linked_ottava_offset, bool use_staff_links) {
    if (staff.is_drum_staff(tick)) return 0;
    if (const int offset = staff.pitch_offset(tick); offset != 0) return offset;
    if (linked_ottava_offset != 0) return linked_ottava_offset;
    if (use_staff_links && staff.has_links()) {
        for (const auto *link : staff.link_list()) {
            if (!link || !link->is_staff()) continue;
            if (const int offset = to_staff(link)->pitch_offset(tick); offset != 0) return offset;
        }
    }
    return 0;
}

engrave::Result<int> stored_pitch(const Staff &staff, const Fraction &tick, const StoredPitchRequest &request) {
    const bool drums = staff.is_drum_staff(tick);
    loia::i64 midi = request.pitch;
    if (!drums) {
        switch (request.domain) {
            case StoredPitchDomain::CONCERT:
            case StoredPitchDomain::SOUNDING:
                midi -= effective_ottava_offset(staff, tick, request.linked_ottava_offset, request.use_staff_links);
                break;
            case StoredPitchDomain::WRITTEN: midi += staff.transpose(tick).chromatic; break;
        }
    }
    if (midi < min_pitch || midi > max_pitch) return invalid_arg("the concert pitch is outside MIDI range");
    return static_cast<int>(midi);
}

engrave::Result<void> validate_pitch_input(const engrave::Pitch &pitch, engrave::PitchDomain domain) {
    if (domain != engrave::PitchDomain::Concert && domain != engrave::PitchDomain::Written) return invalid_arg("unknown pitch domain");
    if (!pitch.spelled) {
        if (!pitch_is_valid(pitch.pitch)) return invalid_arg(loia::format("{} is not a pitch", pitch.pitch));
        if (pitch.tpc && !tpc_is_valid(*pitch.tpc)) return invalid_arg(loia::format("{} is not a tonal pitch class", *pitch.tpc));
        if (pitch.tpc && (pitch.pitch - tpc2pitch(*pitch.tpc)) % pitch_delta_octave != 0)
            return invalid_arg("the MIDI pitch and tonal pitch class disagree");
        return {};
    }
    if (pitch.tpc) return invalid_arg("spelled and tpc are mutually exclusive");
    const auto &spelled = pitch.spelled;
    const auto step = static_cast<int>(spelled->step);
    if (step < 0 || step >= step_delta_octave || spelled->alter < -3 || spelled->alter > 3)
        return invalid_arg("a pitch needs a step from C through B and an alteration from -3 through 3");
    return {};
}

engrave::Result<ResolvedPitch> resolve_stored_pitch(const Staff &staff, const Fraction &tick, const engrave::Pitch &pitch,
                                                    engrave::PitchDomain domain, int linked_ottava_offset, bool use_staff_links) {
    if (auto valid = validate_pitch_input(pitch, domain); !valid) return loia::Unexpected(valid.error());
    if (!pitch.spelled) {
        auto midi = stored_pitch(staff, tick,
                                 StoredPitchRequest{.pitch = pitch.pitch,
                                                    .domain = StoredPitchDomain::SOUNDING,
                                                    .linked_ottava_offset = linked_ottava_offset,
                                                    .use_staff_links = use_staff_links});
        if (!midi) return loia::Unexpected(midi.error());
        return ResolvedPitch{*midi, pitch.tpc};
    }
    const auto &spelled = pitch.spelled;
    const auto step = static_cast<int>(spelled->step);
    const int tpc = step2tpc(step, static_cast<AccidentalVal>(spelled->alter));
    const loia::i64 base_midi = (static_cast<loia::i64>(spelled->octave) + 1) * pitch_delta_octave + tpc2pitch(tpc);
    if (base_midi < loia::min_value<int>() + 256 || base_midi > loia::max_value<int>() - 256)
        return invalid_arg("the concert pitch is outside MIDI range");
    const auto stored_domain = domain == engrave::PitchDomain::Written ? StoredPitchDomain::WRITTEN : StoredPitchDomain::CONCERT;
    auto midi = stored_pitch(staff, tick,
                             StoredPitchRequest{.pitch = static_cast<int>(base_midi),
                                                .domain = stored_domain,
                                                .linked_ottava_offset = linked_ottava_offset,
                                                .use_staff_links = use_staff_links});
    if (!midi) return loia::Unexpected(midi.error());

    int concert_tpc = tpc;
    if (domain == engrave::PitchDomain::Written) {
        const auto interval = staff.transpose(tick);
        concert_tpc = Transpose::transpose_tpc(tpc, interval, true);
        auto inverse = interval;
        inverse.flip();
        if (Transpose::transpose_tpc(concert_tpc, inverse, true) != tpc)
            return invalid_arg("the written pitch cannot retain its spelling under this transposition");
    }
    return ResolvedPitch{*midi, concert_tpc};
}

engrave::SpelledPitch spell_pitch(int midi_pitch, int tpc) noexcept {
    if (!tpc_is_valid(tpc)) {
        tpc = pitch2tpc(midi_pitch, Key::C, Prefer::NEAREST);
    }
    return {static_cast<engrave::StepName>(tpc2step(tpc)), static_cast<int>(tpc2alter(tpc)),
            (midi_pitch - tpc2pitch(tpc)) / pitch_delta_octave - 1};
}

loia::Pair<int, int> spell_note_tpcs(const Note &note, int stored, loia::Optional<int> concert_tpc) {
    const int tpc1 = concert_tpc.value_or(note.tpc1default(stored));
    Interval interval = note.staff()->transpose(note.chord()->tick());
    int tpc2 = tpc1;
    if (!interval.is_zero()) {
        interval.flip();
        tpc2 = Transpose::transpose_tpc(tpc1, interval, true);
    }
    return {tpc1, tpc2};
}

// ---------------------------------------------------------------------------
// Mark & span projection
// ---------------------------------------------------------------------------

MarkScope mark_scope(const EngravingItem &item) noexcept {
    const auto type = item.type();
    if (item.system_flag() || type == ElementType::TEMPO_TEXT || type == ElementType::SYSTEM_TEXT || type == ElementType::REHEARSAL_MARK)
        return MarkScope::SYSTEM;
    if (type == ElementType::DYNAMIC || type == ElementType::EXPRESSION) {
        switch (static_cast<const TextBase &>(item).voice_assignment()) {
            case VoiceAssignment::ALL_VOICE_IN_INSTRUMENT: return MarkScope::INSTRUMENT;
            case VoiceAssignment::CURRENT_VOICE_ONLY: return MarkScope::VOICE;
            case VoiceAssignment::ALL_VOICE_IN_STAFF: break;
        }
    }
    return MarkScope::STAFF;
}

engrave::TextMark::Kind mark_text_kind(ElementType type) noexcept {
    if (type == ElementType::STAFF_TEXT) return engrave::TextMark::Kind::STAFF;
    if (type == ElementType::SYSTEM_TEXT) return engrave::TextMark::Kind::SYSTEM;
    if (type == ElementType::REHEARSAL_MARK) return engrave::TextMark::Kind::REHEARSAL;
    return engrave::TextMark::Kind::EXPRESSION;
}

bool mark_applies_to(const MarkView &mark, staff_idx_t staff, voice_idx_t voice) noexcept {
    switch (mark.scope) {
        case MarkScope::SYSTEM: return true;
        case MarkScope::INSTRUMENT: {
            if (!mark.part) return mark.staff == staff;
            const auto range = mark.part->track_range();
            const auto track = staff2track(staff, voice);
            return track >= range.start_track && track < range.end_track;
        }
        case MarkScope::STAFF: return mark.staff == staff;
        case MarkScope::VOICE: return mark.staff == staff && mark.voice == voice;
    }
    return false;
}

bool mark_applies_to_selection(const MarkView &mark, loia::Span<const int> staves, loia::Span<const int> voices) noexcept {
    if (mark.scope == MarkScope::SYSTEM) return !staves.empty();
    if (mark.scope == MarkScope::STAFF) return contains_sorted(staves, signed_index(mark.staff));
    if (mark.scope == MarkScope::VOICE)
        return contains_sorted(staves, signed_index(mark.staff)) && contains_sorted(voices, signed_index(mark.voice));
    // MarkScope::INSTRUMENT
    for (int s : staves) {
        for (int v : voices) {
            if (mark_applies_to(mark, static_cast<staff_idx_t>(s), static_cast<voice_idx_t>(v))) return true;
        }
    }
    return false;
}

bool mark_link_accept(const MarkView &mark, LinkedMarkSet &seen) {
    if (mark.scope != MarkScope::SYSTEM && mark.scope != MarkScope::INSTRUMENT) return true;
    if (mark.link_group == 0 || !mark.item) return true;
    const Fraction tick = mark.item->tick().reduced();
    const Part *part = mark.scope == MarkScope::INSTRUMENT ? mark.part : nullptr;
    return seen.insert(LinkedMarkKey{mark.link_group, mark.item->type(), part, tick.numerator64(), tick.denominator64()}).second;
}

bool mark_order(const MarkView &a, const MarkView &b) noexcept {
    if (a.rtick != b.rtick) return a.rtick < b.rtick;
    if (a.scope != b.scope) return a.scope < b.scope;
    const int sa = signed_index(a.staff);
    const int sb = signed_index(b.staff);
    if (sa != sb) return sa < sb;
    const int va = signed_index(a.voice);
    const int vb = signed_index(b.voice);
    if (va != vb) return va < vb;
    const ElementType ta = a.item ? a.item->type() : ElementType::INVALID;
    const ElementType tb = b.item ? b.item->type() : ElementType::INVALID;
    const int ra = mark_payload_rank(ta);
    const int rb = mark_payload_rank(tb);
    if (ra != rb) return ra < rb;
    if (ra == 3) {
        const auto ka = mark_text_kind(ta);
        const auto kb = mark_text_kind(tb);
        if (ka != kb) return ka < kb;
    }
    if (ta == ElementType::LYRICS && tb == ElementType::LYRICS) return to_lyrics(a.item)->verse() < to_lyrics(b.item)->verse();
    // Equal keys retain DOM order.
    return false;
}

loia::Arc<const MeasureMarksSnapshot> measure_marks(const Measure &measure) {
    const Score *score = measure.score();
    const MasterScore *master = score ? score->master_score() : nullptr;
    auto &cache = thread_cache();
    if (!can_use_cache(score, master, measure)) {
        ++cache.stats.bypasses;
        return loia::make_arc<MeasureMarksSnapshot>(build_measure_marks(measure));
    }

    const ScoreCacheKey key{master->document_id(), score->dom_id()};
    const ScoreCacheEpoch epoch{master->source_revision(), master->projection_epoch(), score->normalize_state.generation,
                                score->style().revision()};
    const loia::u64 measure_key = dom_id_key(measure.dom_id());

    auto it = cache.scores.find(key);
    if (it == cache.scores.end()) {
        cache.evict_if_full();
        it = cache.scores.emplace(key, ScoreProjectionCacheEntry{.epoch = epoch, .lru_clock = ++cache.clock}).first;
    } else {
        it->second.lru_clock = ++cache.clock;
        if (!(it->second.epoch == epoch)) {
            ++cache.stats.invalidations;
            it->second.measures.clear();
            it->second.epoch = epoch;
        }
    }

    auto &measures = it->second.measures;
    const loia::u64 sig = measure_structure_signature(measure);
    if (const auto found = measures.find(measure_key); found != measures.end()) {
        if (found->second.structure_sig == sig) {
            ++cache.stats.hits;
            return found->second.snapshot;
        }
        ++cache.stats.invalidations;
        ++cache.stats.misses;
        auto snapshot = loia::make_arc<MeasureMarksSnapshot>(build_measure_marks(measure));
        found->second = MeasureCacheEntry{sig, snapshot};
        return snapshot;
    }

    ++cache.stats.misses;
    auto snapshot = loia::make_arc<MeasureMarksSnapshot>(build_measure_marks(measure));
    measures.emplace(measure_key, MeasureCacheEntry{sig, snapshot});
    return snapshot;
}

loia::Vec<MarkView> marks_at(const Measure &measure, Fraction rtick, staff_idx_t staff, voice_idx_t voice, bool voice_explicit,
                             bool include_system) {
    rtick.reduce();
    const auto snapshot = measure_marks(measure);
    loia::Vec<MarkView> result;
    LinkedMarkSet seen_links;
    const track_idx_t track = staff2track(staff, voice);
    for (const auto &mark : snapshot->marks) {
        if (mark.rtick != rtick || !mark.item) continue;
        switch (mark.owner) {
            case MarkOwner::SEGMENT_ELEMENT:
                if (mark.staff != staff) continue;
                break;
            case MarkOwner::SEGMENT_ANNOTATION:
            case MarkOwner::FRET_DIAGRAM:
                if (mark.scope == MarkScope::SYSTEM) {
                    if (!include_system) continue;
                } else {
                    if (mark.staff != staff) continue;
                    if (voice_explicit && mark.item->track() != track) continue;
                }
                if (!mark_link_accept(mark, seen_links)) continue;
                break;
            case MarkOwner::CHORD_REST:
            case MarkOwner::GRACE_CHORD:
                if (mark.staff != staff || mark.voice != voice) continue;
                break;
            case MarkOwner::MEASURE:
                if (mark.scope != MarkScope::SYSTEM && mark.staff != staff) continue;
                break;
        }
        result.push_back(mark);
    }
    return result;
}

bool span_applies_to_selection(const Spanner &source, loia::Span<const int> staves, loia::Span<const int> voices) noexcept {
    if (source.system_flag() || source.is_volta()) return true;
    if (source.has_voice_assignment_properties()) {
        for (int s : staves) {
            for (int v : voices) {
                if (source.element_applies_to_track(staff2track(static_cast<staff_idx_t>(s), static_cast<voice_idx_t>(v)))) return true;
            }
        }
        return false;
    }
    const bool staff_wide = source.anchor() == Spanner::Anchor::SEGMENT && !source.is_voice_specific();
    auto matches = [&](track_idx_t track) noexcept {
        return track == engrave::base::nidx || (contains_sorted(staves, static_cast<int>(track2staff(track))) &&
                                                (staff_wide || contains_sorted(voices, static_cast<int>(track2voice(track)))));
    };
    return matches(source.track()) || matches(source.effective_track2());
}

bool span_order(const SpanView &a, const SpanView &b) noexcept {
    if (a.start_measure_index != b.start_measure_index) return a.start_measure_index < b.start_measure_index;
    if (a.start_offset != b.start_offset) return a.start_offset < b.start_offset;
    if (a.end_measure_index != b.end_measure_index) return a.end_measure_index < b.end_measure_index;
    if (a.end_offset != b.end_offset) return a.end_offset < b.end_offset;
    const int as = signed_index(a.start_staff), bs = signed_index(b.start_staff);
    if (as != bs) return as < bs;
    const int av = signed_index(a.start_voice), bv = signed_index(b.start_voice);
    if (av != bv) return av < bv;
    const int aes = signed_index(a.end_staff), bes = signed_index(b.end_staff);
    if (aes != bes) return aes < bes;
    const int aev = signed_index(a.end_voice), bev = signed_index(b.end_voice);
    if (aev != bev) return aev < bev;
    if (a.type_name != b.type_name) return a.type_name < b.type_name;
    if (a.subtype.view() != b.subtype.view()) return a.subtype.view() < b.subtype.view();
    if (a.has_detail != b.has_detail) return !a.has_detail && b.has_detail;
    if (!a.has_detail) return false;
    if (a.niente != b.niente) return a.niente < b.niente;
    for (const auto field : loia::Array{&SpanView::direction, &SpanView::text, &SpanView::begin_text, &SpanView::continue_text,
                                        &SpanView::end_text, &SpanView::begin_hook, &SpanView::end_hook}) {
        const auto left = (a.*field).view();
        const auto right = (b.*field).view();
        if (left != right) return left < right;
    }
    return false;
}

ProjectionCacheStats projection_cache_stats() noexcept { return thread_cache().stats; }

void reset_projection_cache_stats() noexcept { thread_cache().stats = {}; }

void clear_projection_cache() noexcept {
    auto &cache = thread_cache();
    cache.scores.clear();
    cache.clock = 0;
}

} // namespace engrave::score::semantic
