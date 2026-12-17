// SPDX-License-Identifier: GPL-3.0-only
export module engrave.score.editing:notation;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import :session;

export namespace engrave::score {

bool valid_authored_override(Score &, const AuthoredTarget &, Pid, const PropertyValue &, bool reset);
loia::Optional<PropertyValue> get_authored(const Score &, const AuthoredTarget &, Pid);
bool set_authored(Score &, const AuthoredTarget &, Pid, const PropertyValue &, PropertyFlags = PropertyFlags::NOSTYLE);
bool reset_authored(Score &, const AuthoredTarget &, Pid);
loia::Vec<AuthoredTarget> enumerate_authored(Score &);
loia::Optional<AuthoredTarget> rendered_target(Score &, SourceHandle owner, AuthoredChildKey key, loia::u64 revision,
                                               loia::u64 layout_generation);

void mutate_segment_end_of_measure_change(Segment &segment, bool value);
void mutate_lyric_ticks(Lyrics &lyric, Fraction length);
void mutate_styled_text(TextBase &item, const StyledText &content);
void mutate_exclude_vertical_align(EngravingItem &item, bool exclude);
void mutate_exclude_vertical_align(EngravingItem &item, bool exclude, PropertyFlags flags);
void init_tuplet_display(Tuplet &tuplet, TupletNumberType number, TupletBracketType bracket);
void mutate_note_ghost(Note &note, bool ghost);
void mutate_note_dead(Note &note, bool dead);
void mutate_note_head_group(Note &note, NoteHeadGroup group);
void mutate_note_tpc2(Note &note, int tpc);
void mutate_note_parentheses(Note &note);
void mutate_bend_amount(GuitarBend &bend, int amount);
void mutate_trill_type(Trill &trill, TrillType type);
void mutate_rest_gap(Rest &rest, bool gap);
void reset_rest_beam_mode(Rest &rest);
void mutate_chordrest_duration(ChordRest &cr, Fraction length);
void mutate_chordrest_duration_type(ChordRest &cr, DurationTypeWithDots duration);
void mutate_measure_timesig(Measure &measure, Fraction signature);
void mutate_measure_ticks(Measure &measure, Fraction length);
void mutate_measure_number_mode(Measure &measure, MeasureNumberMode mode);
void mutate_exclude_from_numbering(Measure &measure, bool exclude);
void mutate_repeat_start(Measure &measure, bool repeat);
void mutate_repeat_end(Measure &measure, bool repeat);
void mutate_repeat_count(Measure &measure, int count);
void hide_play_count_text(PlayCountText &text);
void mutate_barline_type(BarLine &line, BarLineType type);
void mutate_local_barline(BarLine &line, BarLineType type, bool generated);
void mutate_spanner_tick(Spanner &line, Fraction tick);
void mutate_spanner_span(Spanner &line, Fraction length);
void mutate_local_spanner_span(Spanner &line, Fraction length);
void mutate_timesig_courtesy(TimeSig &sig, bool show);
void mutate_timesig_sig(TimeSig &sig, Fraction value);
void mutate_timesig_type(TimeSig &sig, TimeSigType type);
void mutate_timesig_numerator(TimeSig &sig, const loia::String &text);
void mutate_timesig_denominator(TimeSig &sig, const loia::String &text);
void mutate_timesig_stretch(TimeSig &sig, Fraction stretch);
void mutate_timesig_groups(TimeSig &sig, const GroupNodes &nodes);
void mark_keysig_authored(KeySig &sig);
void mutate_bracket_column(BracketItem &item, loia::usize column);
void mutate_bracket_span(BracketItem &item, loia::usize span);

struct EditBeam {
    static Beam *promote_group(ChordRest &member);
};

struct EditCapo {
    static void update_notation_for_capo_change(const CapoParams &old_params, const CapoParams &new_params, Staff *staff, int start_tick,
                                                int end_tick);

private:
    struct UpdateCtx {
        const Staff *staff = nullptr;
        const StringData *string_data = nullptr;
        CapoParams params = {};
        int note_offset = 0;
        bool update_ignored_strings = false;
        bool possible_fret_conflict = false;
    };

    static void apply_capo_transpose(int start_tick, int end_tick, UpdateCtx &ctx);
    static void update(Note *note, const UpdateCtx &ctx);
    static void update_string(Note *note, const UpdateCtx &ctx);

    static void handle_mode_change(const CapoParams &old_params, const CapoParams &new_params, int start_tick, int end_tick,
                                   UpdateCtx &ctx);
    static void handle_fret_change(const CapoParams &old_params, const CapoParams &new_params, int start_tick, int end_tick,
                                   UpdateCtx &ctx);
    static void handle_string_changed(const CapoParams &new_params, int start_tick, int end_tick, UpdateCtx &ctx);
    static void handle_active_changed(const CapoParams &new_params, int start_tick, int end_tick, UpdateCtx &ctx);
};

struct EditChord {
    static Note *set_grace_note(Chord *, int pitch, NoteType type, int len, loia::usize index = 0);
    static Note *set_grace_note(Chord *, int pitch, NoteType type, const TDuration &duration, loia::usize index = 0);

    static void add_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);
    static void remove_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);

    static bool toggle_articulation(Score *score, EngravingItem *el, Articulation *a);

private:
    static void add_parentheses_to_notes(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);
    static void remove_parentheses_from_note(Chord *chord, Note *note, const NoteParenthesisInfo *group, bool remove_from_linked = true);
    static void clear_parenthesis_group(Chord *chord, loia::Vec<Note *> notes, const NoteParenthesisInfo *group,
                                        bool remove_from_linked = true);
};

void apply_change_span_arpeggio(Chord *chord, Arpeggio *span_arp);
void apply_add_note_parenthesis_info(Chord *chord, NoteParenthesisInfo note_paren_info);
void apply_remove_note_parenthesis_info(Chord *chord, const NoteParenthesisInfo *note_paren_info);
void apply_remove_single_note_parentheses(Chord *chord, Note *note, const NoteParenthesisInfo *group);

struct EditNote {
    static void change_accidental(Score *score, Note *note, AccidentalType accidental);
    static void change_pitch(Score *score, Note *note, int pitch, int tpc1, int tpc2);

private:
    static void change_accidental2(Note *n, int pitch, int tpc);
};

struct EditParentheses {
    static void add_parentheses_to_notes(const loia::Vec<Note *> &notes);
};

void apply_change_spanner_elements(Spanner *s, EngravingItem *se, EngravingItem *ee);
void apply_change_start_end_spanner(Spanner *sp, EngravingItem *s, EngravingItem *e);

void apply_change_tie_jump_point_active(TieJumpPointList *jump_point_list, loia::String id, bool active);

void apply_move_tremolo(Score *s, Fraction c1, Fraction c2, TremoloTwoChord *tr, track_idx_t t);

struct ChordRestNavigateOptions {
    bool skip_grace = false;
    bool skip_measure_repeat_rests = true;
    bool disable_over_repeats = false;
};

struct Navigation {
    static ChordRest *next_chord_rest(ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static const ChordRest *next_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static ChordRest *prev_chord_rest(ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static const ChordRest *prev_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static Lyrics *last_lyrics_in_measure(const Segment *seg, const staff_idx_t staff_idx, const int no, const PlacementV &placement);
    static Lyrics *prev_lyrics(const Lyrics *lyrics);
    static Lyrics *next_lyrics(const Lyrics *lyrics);
};

struct NoteInput {
    static Note *add_note_to_chord(Score *score, Chord *chord, const NoteVal &note_val, bool force_accidental = false,
                                   const loia::FlatSet<SymId> &articulation_ids = {});
};

struct PropertySetting {
    void apply_initial(EngravingItem &item) const;

    inline bool is_verse() const { return pid == Pid::VERSE; }

    inline bool is_harmony_type() const { return pid == Pid::HARMONY_TYPE; }

    inline bool is_text() const { return pid == Pid::TEXT; }

    Pid pid = Pid::END;
    PropertyValue value;
};

struct SplitRests {
    loia::Vec<Rest *> left;
    loia::Vec<Rest *> right;
    Segment *start_segment = nullptr;
};

struct EditRests {
    static bool has_authored_attachments(const Rest &target);
    static ChordRest *covering(Measure &measure, const Fraction &tick, track_idx_t track);
    static loia::Optional<Fraction> split_duration(const Fraction &length, const Fraction &unit);
    static engrave::Result<SplitRests> split_at(Measure &measure, const Fraction &tick, track_idx_t track, Rest *covering, Tuplet *tuplet);
};

// Explicit time-domain wrappers separating written (notated, pre-tuplet/stretch)
// durations from elapsed score-time spans.
struct WrittenDuration {
    Fraction value;

    bool operator==(const WrittenDuration &) const noexcept = default;
    auto operator<=>(const WrittenDuration &) const noexcept = default;
};

struct ElapsedDuration {
    Fraction value;

    bool operator==(const ElapsedDuration &) const noexcept = default;
    auto operator<=>(const ElapsedDuration &) const noexcept = default;
};

ElapsedDuration elapsed_duration(WrittenDuration duration, const Tuplet *tuplet, const Staff &staff, Fraction tick);
loia::Optional<WrittenDuration> written_duration_from_elapsed(ElapsedDuration duration, const Tuplet *tuplet, const Staff &staff,
                                                              Fraction tick);
bool is_exact_duration_list(const Fraction &span);

enum struct GracePolicy : loia::u8 { KEEP_ON_SUCCESSOR, REPLACE, REJECT_IF_PRESENT };
enum struct AttachmentPolicy : loia::u8 { REJECT, CARRY_COMPATIBLE, DROP_REPORTED };
enum struct TupletPlaceholder : loia::u8 { NONE, REST_ONSET, CHORD_ONSET };

struct RhythmRequest {
    enum struct Kind : loia::u8 { ENTER, RESIZE };

    Kind kind = Kind::ENTER;
    Score *score = nullptr;
    track_idx_t track = 0;
    Fraction tick;
    WrittenDuration duration;
    ChordRest *source = nullptr;
    loia::Vec<NoteVal> notes;
    const Drumset *kit = nullptr;
    GracePolicy graces = GracePolicy::KEEP_ON_SUCCESSOR;
    AttachmentPolicy attachments = AttachmentPolicy::REJECT;
    bool may_cross_barline = true;
    TupletPlaceholder tuplet_placeholder = TupletPlaceholder::NONE;
};

loia::String format_edit_location(const Score &score, Fraction tick);

// Clear a half-open interval in one measure, preserving the designated
// onset when extending an existing event or wrapping it in a tuplet.
void clear_track_span(Segment &start, track_idx_t track, Fraction stop, Tuplet *scope, ChordRest *retain = nullptr,
                      bool tail_as_rest = false, loia::Vec<engrave::Diagnostic> *warnings = nullptr, loia::StrView overwrite_reason = "");
void clear_measure_track(Measure &measure, track_idx_t track);

struct RhythmSlice {
    Measure *measure = nullptr;
    Fraction start;
    Fraction stop;
    WrittenDuration written;
    ElapsedDuration elapsed;
    loia::Vec<TDuration> pieces;
};

struct RhythmPlan {
    RhythmRequest::Kind kind = RhythmRequest::Kind::ENTER;
    Score *score = nullptr;
    Measure *measure = nullptr;
    Segment *start_segment = nullptr;
    ChordRest *source = nullptr;
    Rest *covering_rest = nullptr;
    Tuplet *tuplet = nullptr;
    track_idx_t track = 0;
    Fraction tick;
    WrittenDuration duration;
    ElapsedDuration total_elapsed;
    loia::Vec<NoteVal> notes;
    const Drumset *kit = nullptr;
    GracePolicy graces = GracePolicy::KEEP_ON_SUCCESSOR;
    AttachmentPolicy attachments = AttachmentPolicy::REJECT;
    TupletPlaceholder tuplet_placeholder = TupletPlaceholder::NONE;
    bool open_voice = false;
    bool crosses_barline = false;
    bool appends_measures = false;
    bool noop_full_measure_rest = false;
    bool measure_local = false;
    loia::Vec<RhythmSlice> slices;
    loia::Vec<engrave::Diagnostic> warnings;
};

struct RhythmApplied {
    loia::Vec<ChordRest *> chord_rests;
    loia::Vec<Note *> notes;
    loia::Vec<EngravingItem *> created;
    loia::Vec<engrave::Diagnostic> warnings;
};

engrave::Result<RhythmPlan> plan_rhythm(const RhythmRequest &request);
engrave::Result<RhythmApplied> apply_rhythm(const RhythmPlan &plan, MutationSession &session);

struct LyricSpec {
    StyledText content;
    loia::Optional<int> verse;
    LyricsSyllabic syllabic = LyricsSyllabic::SINGLE;
    Fraction melisma{0, 1};
    loia::Span<const PropertySetting> props;
};

struct EditLyrics {
    static constexpr int max_verses = 64;
    static engrave::Result<int> select_verse(ChordRest &cr, const LyricSpec &spec);
    static Lyrics *insert_at(ChordRest &cr, const LyricSpec &spec, int number);
    static engrave::Result<Lyrics *> insert(ChordRest &cr, const LyricSpec &spec);
};

struct HarmonySpec {
    loia::Span<const PropertySetting> props;
    Segment *existing_segment = nullptr;
    bool create_missing_segment = false;
};

struct HarmonyAdded {
    Harmony *harmony = nullptr;
    Segment *created_segment = nullptr;
    loia::Vec<engrave::Diagnostic> warnings;
};

struct EditHarmony {
    static engrave::Result<void> validate_initial_text(loia::StrView raw_text);
    static engrave::Result<HarmonyAdded> create(Measure &measure, Fraction rtick, track_idx_t track, const HarmonySpec &spec);
};

struct Transpose {
    static void transpose_keys(Score *score, staff_idx_t staff_start, staff_idx_t staff_end, const Fraction &ts, const Fraction &tick_end,
                               bool flip);

    static void transposition_changed(Score *score, Part *part, Interval old_v, Fraction tick_start = {0, 1}, Fraction tick_end = {-1, 1});

    static Key transpose_key(Key old_key, const Interval &interval, PreferSharpFlat prefer = PreferSharpFlat::NONE);
    static int transpose_tpc(int tpc, Interval interval, bool use_double_sharps_flats);

    static void transpose_harmony(Harmony *harmony, Interval interval, bool double_sharp_flat = true);
    static void do_transpose_harmony(Harmony *harmony, Interval interval, bool double_sharp_flat = true);
};

} // namespace engrave::score
