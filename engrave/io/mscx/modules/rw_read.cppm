// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.mscx:read;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import :xml;

export namespace engrave::score {
struct Audio;
struct AuthoredChildReadState;
} // namespace engrave::score

export namespace engrave::score::compat {
struct TremoloCompat;
} // namespace engrave::score::compat

export namespace engrave::score::read {
struct ConnectorInfoReader;

struct TextStyleMap {
    loia::String name;
    TextStyleType ss;
};

struct ReadContext {
    ReadContext(Score *score, int format_version, bool input_paste_mode = false);
    ~ReadContext();

    Score *score() const;
    void set_score(Score *score);

    const MStyle &style() const;
    EngravingFontsProvider *engraving_fonts() const;

    inline bool paste_mode() const { return paste_mode_value; }

    bool repair_pitch = true;
    bool transaction_snapshot = false;
    loia::HashMap<const EngravingItem *, AuthoredChildKey> child_keys;

    int msc_version() const;

    // Excerpts can have a different score version from the file that supplied their XML.
    inline bool is_legacy_format() const { return format_version_ < 500; }

    int file_division() const;
    int file_division(int t) const;

    double spatium() const;
    void set_spatium(double v);

    inline void set_properties_to_skip(const PropertyIdSet &properties_to_skip) { properties_to_skip_ = properties_to_skip; }

    inline bool should_skip_property(Pid pid) const { return engrave::base::contains(properties_to_skip_, pid); }

    DummyParent *dummy() const;

    Staff *staff(staff_idx_t n);

    bool is_same_score(const EngravingObject *obj) const;

    inline Fraction tick() const { return tick_value + tick_offset_value; }

    Fraction rtick() const;

    inline Fraction tick_offset() const { return tick_offset_value; }

    void set_tick(const Fraction &f);
    void inc_tick(const Fraction &f);

    inline void set_tick_offset(const Fraction &val) { tick_offset_value = val; }

    inline track_idx_t track() const { return track_value + track_offset_value; }

    inline void set_track_offset(int val) { track_offset_value = val; }

    inline int track_offset() const { return track_offset_value; }

    inline void set_track(track_idx_t val) { track_value = val; }

    inline void set_current_measure(Measure *m) { cur_measure = m; }

    inline Measure *current_measure() const { return cur_measure; }

    inline void set_last_measure(Measure *m) { last_measure_value = m; }

    inline Measure *last_measure() const { return last_measure_value; }

    inline void set_current_measure_index(int idx) { cur_measure_idx = idx; }

    inline int current_measure_index() const { return cur_measure_idx; }

    inline Interval transpose() const { return transpose_value; }

    inline void set_transpose_chromatic(loia::i8 v) { transpose_value.chromatic = v; }

    inline void set_transpose_diatonic(loia::i8 v) { transpose_value.diatonic = v; }

    inline TracksMap &tracks() { return tracks_value; }

    loia::BTreeMap<Measure *, OwnedPtr<Measure>> legacy_mmrests;

    struct PendingDecoration {
        Measure *first;
        staff_idx_t staff;
        loia::usize index;
        EID last;
    };

    loia::Vec<PendingDecoration> pending_decorations;

    inline Fraction time_sig_for_next_measure() { return time_sig_for_next_measure_; }

    inline void set_time_sig_for_next_measure(Fraction time_sig) { time_sig_for_next_measure_ = time_sig; }

    Location location(bool force_abs_frac = false) const;
    void fill_location(Location &, bool force_abs_frac = false) const;
    void set_location(const Location &); // sets a new reading point, taking into account its type (absolute or relative).

    void add_mm_rest_end_measure_eid(Measure *mmrest, EID last_measure_eid);
    void set_mm_rest_end_measures();

    void register_pasted_eid(const EID &clipboard_eid, const EID &file_eid);
    EID resolve_pasted_eid(const EID &clipboard_eid) const;

    void add_note_anchored_spanner_start_el(Spanner *spanner, EID start_element_eid);
    void add_note_anchored_spanner_end_el(Spanner *spanner, EID end_element_eid);
    void connect_note_anchored_spanners();

    void add_connector_info_later(loia::Box<ConnectorInfoReader> connector);
    void check_connectors();
    void reconnect_broken_connectors();
    void clear_orphaned_connectors();

private:
    void add_connector_info(loia::Box<ConnectorInfoReader> connector);
    void remove_connector(const ConnectorInfoReader *connector);

    Score *score_;
    const int format_version_;

    loia::Vec<loia::Box<ConnectorInfoReader>> connectors;
    loia::Vec<loia::Box<ConnectorInfoReader>> pending_connectors;

    bool paste_mode_value = false; // modifies read behaviour on paste operation

    Fraction tick_value{Fraction(0, 1)};
    Fraction tick_offset_value{Fraction(0, 1)};
    int int_tick = 0;

    int track_offset_value = 0;
    track_idx_t track_value = 0;

    Measure *cur_measure = nullptr;
    Measure *last_measure_value = nullptr;
    int cur_measure_idx = 0;

    Interval transpose_value;
    TracksMap tracks_value;

    PropertyIdSet properties_to_skip_;

    Fraction time_sig_for_next_measure_ = Fraction(0, 1);

    loia::HashMap<Measure *, EID> mm_rest_end_measures_;

    // On pasting we must create new EIDs for the elements, as the serialized EIDs could be used elsewhere in the score
    // This map preserves the link between the old EID used to reference items within the section of the score which was copied and the newly created EID
    loia::HashMap<EID, EID> pasted_ei_ds_;

    loia::BTreeMap<Spanner *, loia::Pair<EID, EID>> incomplete_note_anchored_spanners_;
};

struct TRead {
    TRead() = default;

    // factory
    static void read_item(EngravingItem *el, XmlReader &xml, ReadContext &ctx);

    // types
    static void read(TextBase *t, XmlReader &xml, ReadContext &ctx);
    static void read(TempoText *t, XmlReader &xml, ReadContext &ctx);
    static void read(Dynamic *d, XmlReader &xml, ReadContext &ctx);
    static void read(SystemText *t, XmlReader &xml, ReadContext &ctx);
    static void read(RehearsalMark *m, XmlReader &xml, ReadContext &ctx);
    static void read(Image *i, XmlReader &xml, ReadContext &ctx);
    static void read(Ambitus *a, XmlReader &xml, ReadContext &ctx);
    static void read(Accidental *a, XmlReader &xml, ReadContext &ctx);
    static void read(Jump *j, XmlReader &xml, ReadContext &ctx);
    static void read(MMRestRange *r, XmlReader &xml, ReadContext &ctx);
    static void read(Arpeggio *a, XmlReader &xml, ReadContext &ctx);
    static void read(ChordBracket *b, XmlReader &e, ReadContext &ctx);
    static void read(Articulation *a, XmlReader &xml, ReadContext &ctx);
    static void read(Audio *a, XmlReader &xml, ReadContext &ctx);

    static void read(BagpipeEmbellishment *b, XmlReader &xml, ReadContext &ctx);
    static void read(BarLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(Beam *b, XmlReader &xml, ReadContext &ctx);
    static void read(Bend *b, XmlReader &xml, ReadContext &ctx);
    static void read(Box *b, XmlReader &xml, ReadContext &ctx);
    static void read(HBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(VBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(FBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(TBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(Breath *b, XmlReader &xml, ReadContext &ctx);

    static void read(Chord *ch, XmlReader &xml, ReadContext &ctx);
    static void read(ChordLine *l, XmlReader &xml, ReadContext &ctx);
    /// @param isHeader receives whether the clef belongs in a header clef segment
    static void read(Clef *c, XmlReader &xml, ReadContext &ctx, bool *is_header = nullptr);
    static void read(Capo *c, XmlReader &xml, ReadContext &ctx);

    static void read(Excerpt *item, XmlReader &xml, ReadContext &ctx);
    static void read(Expression *item, XmlReader &xml, ReadContext &ctx);

    static void read(Fermata *f, XmlReader &xml, ReadContext &ctx);
    static void read(FiguredBass *b, XmlReader &xml, ReadContext &ctx);
    static void read(FiguredBassItem *i, XmlReader &xml, ReadContext &ctx);
    static void read(Fingering *f, XmlReader &xml, ReadContext &ctx);
    static void read(FretDiagram *d, XmlReader &xml, ReadContext &ctx);

    static void read(Glissando *g, XmlReader &xml, ReadContext &ctx);
    static void read(GradualTempoChange *c, XmlReader &xml, ReadContext &ctx);
    static void read(Groups *g, XmlReader &xml, ReadContext &ctx);
    static void read(GuitarBend *g, XmlReader &xml, ReadContext &ctx);
    static void read_authored_guitar_bend_hold(GuitarBend &owner, XmlReader &xml, ReadContext &ctx);

    static void read(Hairpin *h, XmlReader &xml, ReadContext &ctx);
    static void read(HammerOnPullOff *h, XmlReader &xml, ReadContext &ctx);
    static void read(Harmony *h, XmlReader &xml, ReadContext &ctx);
    static void read(HarpPedalDiagram *h, XmlReader &xml, ReadContext &ctx);
    static void read(HarmonicMark *h, XmlReader &xml, ReadContext &ctx);
    static void read_authored_hook(Chord *owner, XmlReader &xml, ReadContext &ctx);

    static void read(Instrument *item, XmlReader &xml, ReadContext &ctx, Part *part);
    static void read(InstrChannel *item, XmlReader &e, Part *part, ChannelRef ref = {});
    static void read(InstrumentChange *c, XmlReader &xml, ReadContext &ctx);

    static void read(KeyList *item, XmlReader &xml, ReadContext &ctx);
    static void read(KeySig *s, XmlReader &xml, ReadContext &ctx);

    static void read(LaissezVib *lv, XmlReader &xml, ReadContext &ctx);
    static void read(LayoutBreak *b, XmlReader &xml, ReadContext &ctx);
    static void read(LetRing *r, XmlReader &xml, ReadContext &ctx);
    static void read(Location *l, XmlReader &xml, ReadContext &ctx);
    static void read(Lyrics *l, XmlReader &xml, ReadContext &ctx);
    static void read(LyricsLine *l, XmlReader &xml, ReadContext &ctx);

    static void read(Marker *m, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureNumber *n, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureNumberBase *b, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureRepeat *r, XmlReader &xml, ReadContext &ctx);
    static void read(MidiArticulation *item, XmlReader &xml);
    static void read(MMRest *r, XmlReader &xml, ReadContext &ctx);

    static void read(Note *n, XmlReader &xml, ReadContext &ctx);
    static void read(NoteEvent *item, XmlReader &xml, ReadContext &ctx);
    static void read_authored_dot(EngravingItem *owner, XmlReader &xml, ReadContext &ctx);
    static void read(NoteHead *h, XmlReader &xml, ReadContext &ctx);
    static void read(NoteLine *nl, XmlReader &xml, ReadContext &ctx);
    static void read(Ornament *o, XmlReader &xml, ReadContext &ctx);
    static void read(Ottava *o, XmlReader &xml, ReadContext &ctx);

    static void read(Page *p, XmlReader &xml, ReadContext &ctx);
    static void read(PalmMute *p, XmlReader &xml, ReadContext &ctx);
    static void read(Parenthesis *p, XmlReader &xml, ReadContext &ctx);
    static void read(Part *p, XmlReader &xml, ReadContext &ctx);
    static void read(SharedPart *p, XmlReader &xml, ReadContext &ctx);
    static void read(PartialLyricsLine *p, XmlReader &xml, ReadContext &ctx);
    static void read(PartialTie *p, XmlReader &xml, ReadContext &ctx);
    static void read(Pedal *p, XmlReader &xml, ReadContext &ctx);
    static void read(PlayCountText *t, XmlReader &xml, ReadContext &ctx);
    static void read(PlayTechAnnotation *a, XmlReader &xml, ReadContext &ctx);

    static void read(Rasgueado *r, XmlReader &xml, ReadContext &ctx);
    static void read(Rest *r, XmlReader &xml, ReadContext &ctx);

    static void read(Segment *s, XmlReader &xml, ReadContext &ctx);
    static void read(SLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(Slur *s, XmlReader &xml, ReadContext &ctx);
    static void read(SlurTie *s, XmlReader &xml, ReadContext &ctx);
    static void read(Spacer *s, XmlReader &xml, ReadContext &ctx);
    static void read(Staff *s, XmlReader &xml, ReadContext &ctx);
    static void read(StaffState *s, XmlReader &xml, ReadContext &ctx);
    static void read(StaffText *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaveSharingLabel *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffTextBase *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffType *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffTypeChange *c, XmlReader &xml, ReadContext &ctx);
    static void read(Sticking *s, XmlReader &xml, ReadContext &ctx);
    static void read_authored_stem(Chord *owner, XmlReader &xml, ReadContext &ctx);
    static void read_authored_stem_slash(Chord *owner, XmlReader &xml, ReadContext &ctx);
    static void read(StringData *item, XmlReader &xml);
    static void read(StringTunings *s, XmlReader &xml, ReadContext &ctx);
    static void read(System *s, XmlReader &xml, ReadContext &ctx);
    static void read(SystemDivider *d, XmlReader &xml, ReadContext &ctx);
    static void read(Symbol *sym, XmlReader &xml, ReadContext &ctx);
    static void read(SoundFlag *sym, XmlReader &xml, ReadContext &ctx);
    static void read(FSymbol *sym, XmlReader &xml, ReadContext &ctx);

    static void read(Tapping *t, XmlReader &xml, ReadContext &ctx);
    static void read_authored_tapping_half_slur(Tapping &owner, XmlReader &xml, ReadContext &ctx);
    static void read(Text *t, XmlReader &xml, ReadContext &ctx);
    static void read(TextLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(TextLineBase *b, XmlReader &xml, ReadContext &ctx);
    static void read(Tie *t, XmlReader &xml, ReadContext &ctx);
    static void read(TimeSig *s, XmlReader &xml, ReadContext &ctx);
    static void read(TremoloTwoChord *t, XmlReader &xml, ReadContext &ctx);
    static void read(TremoloSingleChord *t, XmlReader &xml, ReadContext &ctx);

    static void read(TremoloBar *b, XmlReader &xml, ReadContext &ctx);
    static void read(Trill *t, XmlReader &xml, ReadContext &ctx);
    static void read(Tuplet *t, XmlReader &xml, ReadContext &ctx);
    static void read(Vibrato *v, XmlReader &xml, ReadContext &ctx);
    static void read(Volta *v, XmlReader &xml, ReadContext &ctx);

    // compat
    static void read(compat::TremoloCompat *tc, XmlReader &xml, ReadContext &ctx);

    // temp compat
    static PropertyValue read_property_value(Pid type, XmlReader &e, ReadContext &ctx);
    static bool read_property(EngravingItem *item, loia::StrView, XmlReader &, ReadContext &, Pid);
    static void read_property(EngravingItem *item, XmlReader &, ReadContext &, Pid);
    static bool read_styled_property(EngravingItem *item, loia::StrView tag, XmlReader &xml, ReadContext &ctx);

    static bool read_item_properties(EngravingItem *item, XmlReader &xml, ReadContext &ctx);
    static bool read_authored_property(AuthoredChildReadState &state, loia::StrView tag, XmlReader &xml, ReadContext &ctx, Pid pid,
                                       PropertyFlags flags = PropertyFlags::NOSTYLE);
    static bool read_authored_item_property(AuthoredChildReadState &state, XmlReader &xml, ReadContext &ctx);
    static bool read_authored_nested_spanner_property(AuthoredChildReadState &state, XmlReader &xml, ReadContext &ctx);
    static void read_authored_segment_text(EngravingItem &owner, AuthoredChildKey key, ElementType type, TextStyleType default_style,
                                           bool on_staff, XmlReader &xml, ReadContext &ctx);
    static void read_authored_line_segment(EngravingItem &owner, AuthoredChildKey key, ElementType seg_type, bool on_staff,
                                           bool has_styled_min_distance, XmlReader &xml, ReadContext &ctx);
    static void read_authored_slur_tie_segment(EngravingItem &owner, AuthoredChildKey key, ElementType seg_type, XmlReader &xml,
                                               ReadContext &ctx);
    static bool read_box_properties(Box *b, XmlReader &xml, ReadContext &ctx);
    static bool read_text_properties(TextBase *t, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Ambitus *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Arpeggio *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Articulation *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(BSymbol *sym, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Chord *ch, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(ChordRest *ch, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Clef *c, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Fermata *f, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Instrument *item, XmlReader &xml, ReadContext &ctx, Part *part, bool *custom_drumset);

    static bool read_properties(Lyrics *l, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(MMRest *r, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(MeasureNumberBase *r, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(MeasureBase *b, XmlReader &xml, ReadContext &ctx);

    static void read(NamedEventList *item, XmlReader &xml);
    static bool read_properties(Note *n, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Ornament *o, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Ottava *o, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Part *p, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(SLine *l, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Slur *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(SlurTie *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Spanner *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Staff *s, XmlReader &e, ReadContext &ctx);

    static bool read_properties(TextLineBase *b, XmlReader &e, ReadContext &ctx);
    static bool read_properties(Volta *v, XmlReader &e, ReadContext &ctx);

    static void read_spanner(XmlReader &e, ReadContext &ctx, EngravingItem *current, track_idx_t track);

    static void read_page_locks(Score *score, XmlReader &e);
    static void read_system_locks(Score *score, XmlReader &e);
    static void read_system_dividers(Score *score, XmlReader &e, ReadContext &ctx);

    static void read_score_spanners(Score *score, XmlReader &e, ReadContext &ctx);

    static void read_item_eid(EngravingObject *item, XmlReader &xml, ReadContext &ctx);
    static void read_item_link(EngravingItem *item, XmlReader &xml, ReadContext &ctx);

    static loia::String read_legacy_staff_name(XmlReader &xml);

    static void read_staff_label(StaffLabel &item, XmlReader &xml);
    static void read_instrument_label(InstrumentLabel &item, XmlReader &xml);

private:
    static bool read_properties(Box *b, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(HBox *b, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(TextBase *t, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(StaffTextBase *t, XmlReader &xml, ReadContext &ctx);

    static void read_page_lock(Score *score, XmlReader &e);
    static void read_system_lock(Score *score, XmlReader &e);

    static loia::String line_break_from_tag(const loia::String &str);

    static void read_note_paren_group(Chord *ch, XmlReader &e, ReadContext &ctx);

    static bool read_properties(StaffLabel &item, XmlReader &xml);
    static bool read_properties(InstrumentLabel &item, XmlReader &xml);

    static void read(BracketItem *b, XmlReader &xml, ReadContext &ctx);
};
} // namespace engrave::score::read

export extern "C++" {

    namespace engrave::score {

    namespace rw {
    struct ReadLinks {
        LinksIndexer links_indexer;
    };

    struct ReadInOutData {
        // for master - out
        // for excerpt - in
        ReadLinks links;
        loia::Optional<double> overridden_spatium = loia::nullopt;
        PropertyIdSet properties_to_skip;
        bool repair_pitch = true;
        bool transaction_snapshot = false;

        // out
        loia::Optional<double> original_spatium = loia::nullopt;
    };

    struct Reader {
        inline explicit Reader(int format_version) : format_version_(format_version) {}

        EngravingResult<void> read_score_file(Score *score, XmlReader &xml, ReadInOutData *out);

        using Supported =
            loia::Variant<loia::Monostate, Accidental *, ChordRest *, Harmony *, Spanner *, StaffTypeChange *, Symbol *, Text *, Tuplet *>;

        template <typename T>
        static void check_supported_static(T item) {
            if constexpr (!loia::is_same_v<T, EngravingItem *>) {
                [[maybe_unused]] Supported check(item);
            }
        }

        template <typename T>
        void read_item(T item, XmlReader &xml) {
#ifndef NDEBUG
            check_supported_static(item);
#endif
            do_read_item(static_cast<EngravingItem *>(item), xml);
        }

    private:
        static bool read_score_tag(Score *score, XmlReader &xml, read::ReadContext &ctx);
        void do_read_item(EngravingItem *item, XmlReader &xml);

        int format_version_;
    };
    } // namespace rw

    struct MscLoader {
        MscLoader() = default;

        EngravingResult<void> load_mscx(MasterScore *score, loia::Span<const loia::u8> xml, rw::ReadInOutData *out);

        EngravingResult<void> load_mscz(MasterScore *score, MscReader &msc_reader, rw::ReadInOutData *out, bool ignore_version_error);

    private:
        friend struct MasterScore;
        EngravingResult<void> load(MasterScore *score, MscReader *reader, loia::Span<const loia::u8> xml, rw::ReadInOutData *out,
                                   bool ignore_version_error);
        EngravingResult<void> read_master_score(MasterScore *score, XmlReader &, bool ignore_version_error,
                                                rw::ReadInOutData *out = nullptr);
    };

    } // namespace engrave::score
} // extern "C++"
