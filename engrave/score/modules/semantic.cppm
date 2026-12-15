// SPDX-License-Identifier: GPL-3.0-only
export module engrave.score.semantic;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

export namespace engrave::score::semantic {

// ---------------------------------------------------------------------------
// Pitch projection
// ---------------------------------------------------------------------------

struct PitchView {
    int stored = 0;
    int notated = 0;
    int sounding = 0;
    int tpc_concert = TPC_INVALID;
    int tpc_written = TPC_INVALID;
};

enum struct StoredPitchDomain : loia::u8 {
    CONCERT,
    WRITTEN,
    SOUNDING,
};

struct StoredPitchRequest {
    int pitch = 0;
    StoredPitchDomain domain = StoredPitchDomain::CONCERT;
    int linked_ottava_offset = 0;
    bool use_staff_links = true;
};

struct ResolvedPitch {
    int stored = 0;
    loia::Optional<int> tpc_concert;
};

PitchView pitch_view(const Note &note) noexcept;
int effective_ottava_offset(const Staff &staff, const Fraction &tick, int linked_ottava_offset = 0, bool use_staff_links = true);
engrave::Result<int> stored_pitch(const Staff &staff, const Fraction &tick, const StoredPitchRequest &request);
engrave::Result<void> validate_pitch_input(const engrave::Pitch &pitch, engrave::PitchDomain domain);
engrave::Result<ResolvedPitch> resolve_stored_pitch(const Staff &staff, const Fraction &tick, const engrave::Pitch &pitch,
                                                    engrave::PitchDomain domain, int linked_ottava_offset = 0, bool use_staff_links = true);
engrave::SpelledPitch spell_pitch(int midi_pitch, int tpc) noexcept;
loia::Pair<int, int> spell_note_tpcs(const Note &note, int stored, loia::Optional<int> concert_tpc = loia::nullopt);

// ---------------------------------------------------------------------------
// Mark & span projection
// ---------------------------------------------------------------------------

enum struct MarkOwner : loia::u8 {
    SEGMENT_ELEMENT,
    SEGMENT_ANNOTATION,
    FRET_DIAGRAM,
    CHORD_REST,
    GRACE_CHORD,
    MEASURE,
};

using MarkScope = engrave::MarkScope;

struct MarkAttachmentView {
    const ChordRest *event = nullptr;
    const Chord *grace = nullptr;
    bool grace_after = false;
    int grace_ordinal = 0;
};

struct MarkView {
    const EngravingItem *item = nullptr;
    const Segment *segment = nullptr;
    const Part *part = nullptr;
    MarkOwner owner = MarkOwner::SEGMENT_ANNOTATION;
    MarkScope scope = MarkScope::STAFF;
    staff_idx_t staff = engrave::base::nidx;
    voice_idx_t voice = engrave::base::nidx;
    Fraction rtick{0, 1};
    loia::u32 link_group = 0;
    loia::Optional<MarkAttachmentView> attachment;
};

struct LinkedMarkKey {
    loia::u32 link_group = 0;
    ElementType type = ElementType::INVALID;
    const Part *part = nullptr;
    loia::i64 num = 0;
    loia::i64 den = 1;

    inline friend bool operator==(const LinkedMarkKey &, const LinkedMarkKey &) noexcept = default;
};

struct LinkedMarkKeyHash {
    using is_avalanching = void;

    inline loia::u64 operator()(const LinkedMarkKey &key) const noexcept {
        loia::u64 h = loia::Hash<loia::u32>{}(key.link_group);
        h = loia::hash_combine(h, loia::Hash<ElementType>{}(key.type));
        h = loia::hash_combine(h, loia::Hash<const void *>{}(key.part));
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(key.num));
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(key.den));
        return h;
    }
};

using LinkedMarkSet = loia::HashSet<LinkedMarkKey, LinkedMarkKeyHash>;

struct MeasureMarksSnapshot {
    loia::Vec<MarkView> marks;
};

struct SpanView {
    const Spanner *spanner = nullptr;
    const Measure *start_measure = nullptr;
    const Measure *end_measure = nullptr;
    loia::i32 start_measure_index = -1;
    loia::i32 end_measure_index = -1;
    Fraction start_offset{0, 1};
    Fraction end_offset{0, 1};
    staff_idx_t start_staff = engrave::base::nidx;
    voice_idx_t start_voice = engrave::base::nidx;
    staff_idx_t end_staff = engrave::base::nidx;
    voice_idx_t end_voice = engrave::base::nidx;
    MarkScope scope = MarkScope::STAFF;
    loia::StrView type_name;
    loia::String subtype;
    bool has_detail = false;
    bool niente = false;
    loia::String direction;
    loia::String text;
    loia::String begin_text;
    loia::String continue_text;
    loia::String end_text;
    loia::String begin_hook;
    loia::String end_hook;
};

MarkScope mark_scope(const EngravingItem &item) noexcept;
engrave::TextMark::Kind mark_text_kind(ElementType type) noexcept;
bool mark_applies_to(const MarkView &mark, staff_idx_t staff, voice_idx_t voice) noexcept;
bool mark_applies_to_selection(const MarkView &mark, loia::Span<const int> staves, loia::Span<const int> voices) noexcept;
bool mark_link_accept(const MarkView &mark, LinkedMarkSet &seen);
bool mark_order(const MarkView &a, const MarkView &b) noexcept;

loia::Arc<const MeasureMarksSnapshot> measure_marks(const Measure &measure);
loia::Vec<MarkView> marks_at(const Measure &measure, Fraction rtick, staff_idx_t staff, voice_idx_t voice, bool voice_explicit = false,
                             bool include_system = true);

bool span_applies_to_selection(const Spanner &source, loia::Span<const int> staves, loia::Span<const int> voices) noexcept;
bool span_order(const SpanView &a, const SpanView &b) noexcept;

// Revision-keyed projection cache diagnostics & control.
struct ProjectionCacheStats {
    loia::u64 hits = 0;
    loia::u64 misses = 0;
    loia::u64 bypasses = 0;
    loia::u64 invalidations = 0;
};

ProjectionCacheStats projection_cache_stats() noexcept;
void reset_projection_cache_stats() noexcept;
void clear_projection_cache() noexcept;

} // namespace engrave::score::semantic
