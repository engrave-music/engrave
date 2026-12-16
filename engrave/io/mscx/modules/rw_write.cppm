// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.mscx:write;

import loia;
import engrave.base;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import :xml;

export namespace engrave::score {
struct Audio;
} // namespace engrave::score

export extern "C++" {

    namespace engrave::write470 {
    // Test seam: the next build_write470_plan on this thread records this warning first, so tests can
    // drive warning-identity validation with malformed ids. Production code never sets it.
    loia::Optional<ExportWarning> &warning_identity_test_fault();

    inline void set_warning_identity_test_fault(ExportWarning warning) { warning_identity_test_fault() = loia::move(warning); }
    } // namespace engrave::write470

    namespace engrave::score::write {
    enum struct Disposition470 : loia::u8 {
        PRESERVE,
        CONVERT,
        OMIT_WITH_WARNING,
        REJECT,
    };

    enum struct Feature470Id : loia::u16 {
        PRESERVED = 0,
        UNSUPPORTED_TARGET,
        INVALID_TIE,
        UNSUPPORTED_FEATURE,

        // OMIT_WITH_WARNING (frozen B470_* codes & messages)
        SHARED_PART,
        STAVE_SHARING_LABEL,
        MASK_SLURS_STYLE,
        MASK_TIES_STYLE,
        LYRICS_STACKING_ORDER_STYLE,
        PAGE_LOCK,
        GROUP_BRACKET,
        MMREST_DECORATION,
        TEMPO_BEAT_UNIT,
        INSTRUMENT_GROUP_NAME,

        // CONVERT (defined downgrade / legacy serialization)
        LEGACY_INSTRUMENT_NAMES,
        LEGACY_BRACKET_ATTRIBUTES,
        LEGACY_SPANNER_CONNECTORS,
        LEGACY_NOTE_PAREN_GROUP,
        LEGACY_NOTE_DISPLAY,
        LEGACY_HARMONY_CASE,
        LEGACY_GUITAR_BEND_TYPE,
        LEGACY_BEAM_FRAGMENT,
        LEGACY_SPANNER_SEGMENTS,
        LEGACY_MEASURE_REPEAT_TICK,
        LEGACY_CHORDLINE_OFFSETS,
        LEGACY_PART_TRACK_NAME,
        LEGACY_INLINE_EXCERPTS,
        LEGACY_SPANNER_LINKS,
        LEGACY_PARENTHESIS_LINKS,
        LEGACY_LYRICS_LINE_TRACK,
        LEGACY_NEUTRAL_MASK_OMIT,
        LEGACY_NEUTRAL_EXCLUDE_V_ALIGN,
        LEGACY_NEUTRAL_JIANPU_KEYSIG,
        LEGACY_NEUTRAL_REPEAT_OFFSET,
        LEGACY_NEUTRAL_PARTIAL_LYRICS,
        LEGACY_STAFF_LABEL_OMIT,

        // REJECT (specific 5.0-only constructs refused by planner)
        JIANPU_STAFF_TYPE,
        JIANPU_TEXT_STYLE,
        JIANPU_KEYSIG_NUMBERING,
        ACTIVE_MASK_SLURTIE,
        ACTIVE_SPANNER_TEXT_SPATIUM_DEP,
        ACTIVE_LYRICS_CENTER_BETWEEN_STAVES,
        ACTIVE_PARTIAL_LYRICS_CENTER,
        UNSUPPORTED_TREMOLO_SUBTYPE,
        UNSUPPORTED_TREMOLO_STEM_DIRECTION,
        UNSUPPORTED_BEAM_FRAGMENT,
        UNSUPPORTED_SPANNER_SEGMENT_OVERRIDE,
        UNSUPPORTED_CHORDLINE_OFFSET,
        ACTIVE_HARMONY_EXCLUDE_VERTICAL_ALIGN,
        UNSUPPORTED_HARMONY_CASE,
        ACTIVE_MEASURE_REPEAT_NUMBER_OFFSET,
        UNSUPPORTED_GUITAR_BEND_TYPE,
        UNSUPPORTED_STAFFTYPE_CHANGE_LABEL,
        UNSUPPORTED_BRACKET_TYPE,
        UNSUPPORTED_STAFF_LABEL_POSITION,
        INVALID_INSTRUMENT_LABEL_XML,
        UNSUPPORTED_NOTE_PAREN_GROUP,
        UNSUPPORTED_SPANNER_ENDPOINT,
        AUTHORED_AUTOMATION,
        UNSUPPORTED_EXCERPT_INITIAL_PART_ID,
        UNSUPPORTED_EXCERPT_TRACKLIST,
        UNSUPPORTED_STYLE_VALUE,
        UNSUPPORTED_CHORD_LIST,
        UNSUPPORTED_ELEMENT_TYPE,

        COUNT,
    };

    struct Feature470 {
        Feature470Id id = Feature470Id::PRESERVED;
        Disposition470 disposition = Disposition470::PRESERVE;
        loia::StrView code;
        loia::StrView message;
        loia::StrView object_kind;
    };

    enum struct Sid470Gate : loia::u8 {
        NONE,
        JIANPU,
        NAMES,
        DASHED_BARS,
        LYRICS,
        LYRICS_AND_GRAND_STAFF,
        LYRICS_AND_VOCAL_STAVES,
        DYNAMICS_AND_VOCAL_STAVES,
        SLURS_EXPLICIT,
        TIES_EXPLICIT,
    };

    struct Sid470Entry {
        Disposition470 disposition = Disposition470::PRESERVE;
        Sid470Gate gate = Sid470Gate::NONE;
        Feature470Id owner = Feature470Id::PRESERVED;
    };

    struct ElementType470Entry {
        Disposition470 disposition = Disposition470::REJECT;
        Feature470Id feature = Feature470Id::UNSUPPORTED_ELEMENT_TYPE;
        bool allowed_in_voice = false;
        bool allowed_voice_spanner = false;
    };

    struct Property470Entry {
        ElementType element_type = ElementType::INVALID;
        Pid pid = Pid::END;
        Disposition470 disposition = Disposition470::PRESERVE;
        Feature470Id feature = Feature470Id::PRESERVED;
    };

    const Feature470 &feature_470(Feature470Id id) noexcept;
    loia::Span<const Feature470> all_features_470() noexcept;

    const Sid470Entry &sid_470(Sid sid) noexcept;
    loia::Span<const Sid470Entry> all_sids_470() noexcept;
    loia::Span<const Sid> omitted_warning_sids_470() noexcept;
    bool is_legacy_style_470(Sid sid) noexcept;

    const ElementType470Entry &element_type_470(ElementType type) noexcept;
    loia::Span<const ElementType470Entry> all_element_types_470() noexcept;

    const Property470Entry *property_470(ElementType type, Pid pid) noexcept;
    loia::Span<const Property470Entry> all_property_rules_470() noexcept;

    struct Write470Features {
        bool lyrics = false, slurs = false, ties = false, dynamics = false, dashed_bars = false;
        bool grand_staff = false, vocal_staves = false, names = false, force_names = false, jianpu = false;
    };

    // Absolute endpoints use the reader's measure and chord-local note ordinals.
    // The connector carries destination.to_relative(source), including the destination grace index.
    using Write470Location = Location;

    struct Write470NoteParenMerge {
        loia::Vec<int> note_indices;
        // First source group owns the emitted pair. Later groups contribute missing authored fields.
        loia::Vec<unsigned> source_ordinals;
    };

    using ParenthesisAliases = loia::HashMap<EID, EID>;

    struct Write470SpannerPlacement {
        const Spanner *spanner;
        bool start;
        Write470Location location;
        Write470Location relative_destination;
    };

    using Write470Voice = loia::Pair<const Measure *, track_idx_t>;

    struct Write470InstrumentName {
        bool long_name;
        int position;
        loia::String xml_text;
    };

    struct Write470ScorePlan {
        Write470Features features;
        loia::HashMap<const Chord *, loia::Vec<Write470NoteParenMerge>> note_paren_groups;
        ParenthesisAliases parenthesis_aliases;
        loia::HashMap<const Note *, loia::Vec<Write470SpannerPlacement>> note_connectors;
        loia::HashMap<const ChordRest *, loia::Vec<Write470SpannerPlacement>> chordrest_connectors;
        loia::HashMap<Write470Voice, loia::Vec<Write470SpannerPlacement>> voice_events;
        // Missing lanes up to the highest scheduled voice must have a voice element.
        loia::HashSet<Write470Voice> empty_voice_tracks;
        loia::Vec<loia::Pair<track_idx_t, track_idx_t>> legacy_excerpt_tracks;
        loia::HashMap<const BracketItem *, loia::String> bracket_colors;
        // The owner is the Part, InstrumentChange or StaffState that writes this Instrument.
        loia::HashMap<const EngravingObject *, loia::Vec<Write470InstrumentName>> legacy_instrument_names;
    };

    struct Write470Refusal {
        engrave::ErrorCode code;
        loia::String message;
    };

    struct Write470Plan {
        loia::HashMap<const Score *, Write470ScorePlan> scores;
        loia::Vec<engrave::ExportWarning> warnings;
        loia::Optional<Write470Refusal> refusal;
    };

    // Validators run after feature discovery and may capture the selected score and archive format.
    // A non-empty result refuses the owning score with that diagnostic detail. An active WriteBudget may interrupt traversal via sticky failure.
    using Write470Validator = loia::FnRef<loia::Optional<loia::String>(const Score &, const Write470Features &) const>;
    Write470Plan build_write470_plan(const Score &selected, loia::Optional<Write470Validator> style = loia::nullopt,
                                     loia::Optional<Write470Validator> chord_list = loia::nullopt);

    struct WriteRange {
        MeasureBase *start_measure = nullptr;
        MeasureBase *end_measure = nullptr;
        staff_idx_t start_staff_idx = engrave::base::nidx;
        staff_idx_t end_staff_idx = engrave::base::nidx;

        inline bool operator==(const WriteRange &r) const noexcept {
            return start_measure == r.start_measure && end_measure == r.end_measure && start_staff_idx == r.start_staff_idx &&
                   end_staff_idx == r.end_staff_idx;
        }
    };

    struct WriteContext {
        inline WriteContext(const Score *s, bool clipboard_mode = false) : score_(s), clipboardmode_value(clipboard_mode) {}

        bool omit_environment = false;
        bool embed_style_diff = false;
        int msc_version = Constants::msc_version;
        const Write470Plan *plan_470 = nullptr;

        inline bool is_470() const noexcept { return msc_version == 470; }

        inline bool omits(Feature470Id id) const noexcept {
            return is_470() && feature_470(id).disposition == Disposition470::OMIT_WITH_WARNING;
        }

        inline bool converts(Feature470Id id) const noexcept { return is_470() && feature_470(id).disposition == Disposition470::CONVERT; }

        EID first_emitted_spanner_link(loia::u32 link_group_id, ElementType type, EID eid);

        loia::HashSet<const Segment *> written_segments;
        const loia::BTreeMap<loia::String, loia::String> *metadata_override = nullptr;

        EngravingConfiguration *configuration() const;

        inline Fraction cur_tick() const { return cur_tick_value; }

        inline void set_cur_tick(const Fraction &v) { cur_tick_value = v; }

        inline void inc_cur_tick(const Fraction &v) { cur_tick_value += v; }

        inline Fraction tick_diff() const { return tick_diff_value; }

        inline void set_tick_diff(const Fraction &v) { tick_diff_value = v; }

        inline track_idx_t cur_track() const { return cur_track_value; }

        inline void set_cur_track(track_idx_t v) { cur_track_value = v; }

        inline int track_diff() const { return track_diff_value; }

        inline void set_track_diff(int v) { track_diff_value = v; }

        inline bool clipboardmode() const { return clipboardmode_value; }

        // For a standalone excerpt, resolve link groups to the first member that
        // this writer actually emits, never to an absent master-score element.
        inline void set_standalone(bool value) { standalone_value = value; }

        inline bool standalone() const { return standalone_value; }

        inline EID standalone_link(loia::u32 group_id, EID current) {
            return standalone_links.try_emplace(group_id, current).first->second;
        }

        inline void set_inline_style(bool value) { inline_style_value = value; }

        inline bool inline_style() const { return inline_style_value; }

        inline void set_inline_excerpts(bool value) { inline_excerpts_value = value; }

        inline bool inline_excerpts() const { return inline_excerpts_value; }

        inline void set_transaction_snapshot(bool value) { transaction_snapshot_value = value; }

        inline bool transaction_snapshot() const { return transaction_snapshot_value; }

        inline bool should_write_range() const { return range_value.has_value(); }

        inline const loia::Optional<WriteRange> &range() const { return range_value; }

        inline void set_range(const WriteRange &v) { range_value = v; }

        inline bool operator==(const WriteContext &c) const {
            return cur_tick_value == c.cur_tick_value && tick_diff_value == c.tick_diff_value && cur_track_value == c.cur_track_value &&
                   track_diff_value == c.track_diff_value && clipboardmode_value == c.clipboardmode_value &&
                   standalone_value == c.standalone_value && inline_style_value == c.inline_style_value &&
                   inline_excerpts_value == c.inline_excerpts_value && transaction_snapshot_value == c.transaction_snapshot_value &&
                   omit_environment == c.omit_environment && embed_style_diff == c.embed_style_diff && msc_version == c.msc_version &&
                   plan_470 == c.plan_470 && spanner_links == c.spanner_links && standalone_links == c.standalone_links &&
                   written_segments == c.written_segments && metadata_override == c.metadata_override && range_value == c.range_value;
        }

    private:
        const Score *score_ = nullptr;

        Fraction cur_tick_value{0, 1}; // used to optimize output
        Fraction tick_diff_value{0, 1};
        track_idx_t cur_track_value = engrave::base::nidx;
        int track_diff_value{0}; // saved track is curTrack-trackDiff

        bool clipboardmode_value{false}; // used to modify write() behaviour
        bool standalone_value{false};
        bool inline_style_value{false};
        bool inline_excerpts_value{false};
        bool transaction_snapshot_value{false};
        loia::HashMap<loia::Pair<loia::u32, ElementType>, EID> spanner_links;
        loia::HashMap<loia::u32, EID> standalone_links;

        loia::Optional<WriteRange> range_value;
    };
    } // namespace engrave::score::write

    namespace engrave::score::rw {
    struct WriteInOutData {
        write::WriteContext ctx;

        inline WriteInOutData(const Score *s) : ctx(s) {}
    };
    } // namespace engrave::score::rw

    namespace engrave::score::write {
    struct Writer {
        using Supported = loia::Variant<loia::Monostate>;

        template <typename T>
        static void check_supported_static(T item) {
            if constexpr (loia::is_same_v<T, const EngravingItem *> || loia::is_same_v<T, EngravingItem *>) {
                // supported
            } else {
                [[maybe_unused]] Supported check(item);
            }
        }

        template <typename T>
        void write_item(const T item, XmlWriter &xml) {
#ifndef NDEBUG
            check_supported_static(item);
#endif
            do_write_item(static_cast<const EngravingItem *>(item), xml);
        }

        Writer();

        bool write_score(Score *score, engrave::base::io::IODevice *device, rw::WriteInOutData *out = nullptr);
        bool write_score_470(Score *score, engrave::base::io::IODevice *device, const Write470Plan &plan, bool inline_master_chord_list,
                             const rw::WriteInOutData *inout = nullptr);

        static void write(Score *score, XmlWriter &xml, WriteContext &ctx);

    private:
        static void write(Score *score, XmlWriter &xml, WriteContext &ctx, bool inline_chord_list);
        void do_write_item(const EngravingItem *item, XmlWriter &xml);
    };
    } // namespace engrave::score::write
} // extern "C++"

export namespace engrave::score {
struct MscSaver {
    bool write_mscz(MasterScore *score, MscWriter &msc_writer, const write::WriteContext *ctx = nullptr);
};
} // namespace engrave::score

export namespace engrave::score::write {
struct TWrite {
    TWrite() = default;

    static void write_item(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write_items(DomHandleRange<EngravingItem> items, XmlWriter &xml, WriteContext &ctx);

    static void write(const Accidental *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ambitus *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const ChordBracket *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Articulation *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Audio *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const BagpipeEmbellishment *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const BarLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Beam *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Bend *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const VBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Breath *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Chord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const ChordLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Clef *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Capo *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Dynamic *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Expression *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Fermata *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FiguredBass *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FiguredBassItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Fingering *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FretDiagram *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Glissando *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const GradualTempoChange *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Groups *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const GuitarBend *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Hairpin *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HammerOnPullOff *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Harmony *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HarmonicMark *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HarpPedalDiagram *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Image *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Instrument *item, XmlWriter &xml, WriteContext &ctx, const Part *part, const EngravingObject *owner = nullptr);
    static void write(const InstrChannel *item, XmlWriter &xml, const Part *part, bool omit_environment = false);
    static void write(const InstrumentChange *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Jump *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const KeySig *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const LaissezVib *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LayoutBreak *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LetRing *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Location *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Lyrics *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LyricsLine *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Marker *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MeasureNumber *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MeasureRepeat *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MidiArticulation *item, XmlWriter &xml);
    static void write_decoration(const Measure &, const MMRestDecoration &, XmlWriter &, WriteContext &);
    static void write(const MMRest *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MMRestRange *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const NamedEventList *item, XmlWriter &xml, loia::StrView n);
    static void write(const Note *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteEvent *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteHead *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ornament *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ottava *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Page *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PalmMute *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Parenthesis *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Part *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SharedPart *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PartialTie *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PartialLyricsLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Pedal *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PickScrape *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PlayCountText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PlayTechAnnotation *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Rasgueado *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const RehearsalMark *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Rest *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Segment *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Slur *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Spacer *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Staff *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffState *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaveSharingLabel *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffType *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffTypeChange *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Sticking *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StringData *item, XmlWriter &xml);
    static void write(const StringTunings *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Symbol *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FSymbol *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const System *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SystemDivider *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SystemText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SoundFlag *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Tapping *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TempoText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Text *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TextLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Tie *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TimeSig *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloSingleChord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloTwoChord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloBar *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Trill *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Tuplet *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Vibrato *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Volta *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const WhammyBar *item, XmlWriter &xml, WriteContext &ctx);

    static void write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t st, track_idx_t et, Segment *sseg, Segment *eseg, bool, bool);
    static void write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t st, track_idx_t et, const loia::Vec<Segment *> &segments,
                               bool, bool);

    static void write_property(const EngravingItem *item, XmlWriter &xml, Pid pid, bool force = false);

    static void write_page_locks(const Score *score, XmlWriter &xml);
    static void write_system_locks(const Score *score, XmlWriter &xml);
    static void write_system_dividers(const Score *score, XmlWriter &xml, WriteContext &ctx);

    static void write_score_spanners(const Score *score, XmlWriter &xml, WriteContext &ctx);
    static void write_score_spanners(const Score *score, track_idx_t start_track, track_idx_t end_track, Segment *start_segment,
                                     Segment *end_segment, XmlWriter &xml, WriteContext &ctx);

    static void write_item_eid(const EngravingObject *item, XmlWriter &xml);
    static void write_item_link(const EngravingObject *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const StaffLabel &item, XmlWriter &xml);
    static void write(const InstrumentLabel &item, XmlWriter &xml);

private:
    static void write_styled_properties(const EngravingItem *item, XmlWriter &xml);

    static void write_item_properties(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write_box_properties(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Articulation *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const HBox *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const ChordRest *item, XmlWriter &xml, WriteContext &ctx);
    static void write_chord_rest_beam(const ChordRest *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const Part *part, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const Rest *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const SlurTie *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const SLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Spanner *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const BSymbol *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const TextLineBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const TextBase *item, XmlWriter &xml, WriteContext &ctx, bool write_text);

    static void write_tuplet_start(DurationElement *item, XmlWriter &xml, WriteContext &ctx);
    static void write_tuplet_end(DurationElement *item, XmlWriter &xml, WriteContext &ctx);

    static void write_page_lock(const RangeLock *page_lock, XmlWriter &xml);
    static void write_system_lock(const RangeLock *system_lock, XmlWriter &xml);

    static void write_properties(const StaffLabel &item, XmlWriter &xml);
    static void write_properties(const InstrumentLabel &item, XmlWriter &xml);

    static void write(const BracketItem *item, XmlWriter &xml, WriteContext &ctx);
};
} // namespace engrave::score::write
