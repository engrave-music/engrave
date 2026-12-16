// SPDX-License-Identifier: GPL-3.0-only
export module engrave.render:api;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

export extern "C++" {

    namespace engrave::score {

    template <typename T>
    struct PaddingVector : loia::Array<T, ::engrave::score::tot_element_types> {
        T &operator[](loia::usize i) { return loia::Array<T, ::engrave::score::tot_element_types>::operator[](i); }

        T &operator[](ElementType et) {
            return loia::Array<T, ::engrave::score::tot_element_types>::operator[](static_cast<loia::usize>(et));
        }

        const T &at(ElementType et) const {
            const auto idx = static_cast<loia::usize>(et);
            if (idx >= this->size()) {
                loia::panic("PaddingVector::at");
            }
            return loia::Array<T, ::engrave::score::tot_element_types>::operator[](idx);
        }
    };

    struct PaddingTable : public PaddingVector<PaddingVector<double>> {
    public:
        void update(const MStyle &style);

    private:
        void init(double min_pad_unit);
    };

    struct ParenPaddingTable {
    public:
        void populate_note(const MStyle &style);
        void populate_key_sig(const MStyle &style);
        void populate_time_sig(const MStyle &style);
        void populate_clef(const MStyle &style);
        double padding(ElementType type1, ElementType type2) const;

    private:
        void init(double min_pad_unit);
        PaddingVector<double> paren_before_;
        PaddingVector<double> paren_after_;
    };

    struct ParenPaddingTables {
        inline void update(const MStyle &style) {
            note_paren_padding_table.populate_note(style);
            key_sig_paren_padding_table.populate_key_sig(style);
            time_sig_paren_padding_table.populate_time_sig(style);
            clef_paren_padding_table.populate_clef(style);
        }

        const ParenPaddingTable &get_table_for(const EngravingItem *item) const;

    private:
        ParenPaddingTable note_paren_padding_table;
        ParenPaddingTable key_sig_paren_padding_table;
        ParenPaddingTable time_sig_paren_padding_table;
        ParenPaddingTable clef_paren_padding_table;
    };

    struct PaddingTables {
        inline const PaddingTable &horizontal_padding_table() const { return horizontal_padding_table_; }

        inline const ParenPaddingTable &parenthesis_padding_table_for(const EngravingItem *item) const {
            return paren_padding_tables_.get_table_for(item);
        }

        inline void update(const MStyle &style) {
            horizontal_padding_table_.update(style);
            paren_padding_tables_.update(style);
        }

    private:
        PaddingTable horizontal_padding_table_;
        ParenPaddingTables paren_padding_tables_;
    };
    } // namespace engrave::score
} // extern "C++"

export namespace engrave::score::rendering::score {
struct LayoutContext;

struct LayoutConfiguration {
    LayoutDataStore &mut_layout_data() const;

    template <typename T>
    inline typename T::LayoutData *mut_ldata(const T *item) const {
        return mut_layout_data().mut_data(*item);
    }

    LayoutConfiguration(LayoutContext *s);

    // Native files retain their view mode; engraving always uses page geometry.
    inline LayoutMode view_mode() const { return LayoutMode::PAGE; }

    inline bool is_mode(LayoutMode m) const { return m == LayoutMode::PAGE; }

    inline bool is_line_mode() const { return is_mode(LayoutMode::LINE); }

    inline bool is_linear_mode() const { return false; }

    inline bool is_float_mode() const { return is_mode(LayoutMode::FLOAT); }

    inline bool is_show_v_box() const { return options().is_show_v_box; }

    inline double note_head_width() const { return score()->note_head_width(); }

    int page_number_offset() const;
    bool is_vertical_spread_enabled() const;
    double max_system_distance() const;

    const EngravingFont *engraving_font() const;

    const MStyle &style() const;

    inline const PropertyValue &style_v(Sid idx) const { return style().style_v(idx); }

    inline Spatium style_s(Sid idx) const { return style().style_s(idx); }

    inline double style_absolute(Sid idx) const { return style().style_absolute(idx); }

    inline loia::String style_st(Sid idx) const { return style().style_st(idx); }

    inline bool style_b(Sid idx) const { return style().style_b(idx); }

    inline double style_d(Sid idx) const { return style().style_d(idx); }

    inline int style_i(Sid idx) const { return style().style_i(idx); }

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline double default_spatium() const { return style().default_spatium(); }

    inline double point(const Spatium sp) const { return sp.val() * spatium(); }

    inline double mag_s(double mag) const { return mag * (spatium() / default_spatium()); }

    inline double lo_width() const { return style_d(Sid::PAGE_WIDTH) * ::engrave::score::dpi; }

    inline double lo_height() const { return style_d(Sid::PAGE_HEIGHT) * ::engrave::score::dpi; }

    inline bool first_system_indent() const { return style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM); }

private:
    const Score *score() const;
    const LayoutOptions &options() const;

    LayoutContext *get_score_ = nullptr;
};

struct DomAccessor {

    DomAccessor(LayoutContext *s);

    // Const access
    DomHandleRange<const Part> parts() const;
    loia::usize visible_part_count() const;
    loia::Vec<const Part *> visible_parts() const;

    loia::usize npages() const;
    const loia::Vec<Page *> &pages() const;

    const loia::Vec<System *> &systems() const;

    loia::usize nstaves() const;
    loia::usize visible_staff_count() const;
    DomHandleRange<const Staff> staves() const;
    const Staff *staff(staff_idx_t idx) const;
    bool all_staves_invisible() const;

    loia::usize ntracks() const;

    loia::usize nmeasures() const;

    const Measure *tick2measure(const Fraction &tick) const;
    const Measure *tick2measure_mm(const Fraction &tick) const;
    const Measure *first_measure() const;
    const Measure *last_measure() const;
    const Measure *last_measure_mm() const;

    const SpannerMap &spanner_map() const;

    const Segment *last_segment() const;

    const ChordRest *find_cr(Fraction tick, track_idx_t track) const;

    const RangeLocks *system_locks() const;
    const RangeLocks *page_locks() const;

    const PaddingTable &padding_table() const;

    DomHandleRange<const BracketItem> brackets(staff_idx_t staff_idx) const;

    const MeasureBase *first() const;
    const Score *score() const;

private:
    LayoutContext *get_score_ = nullptr;
};

struct LayoutState {

    // Const
    inline bool first_system() const { return first_system_; }

    inline bool first_system_indent() const { return first_system_indent_; }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline const Fraction &tick() const { return tick_; }

    inline const Fraction &start_tick() const { return start_tick_; }

    inline const Fraction &end_tick() const { return end_tick_; }

    inline bool is_layout_all() const { return is_layout_all_; }

    inline const Page *page() const { return page_; }

    inline page_idx_t page_idx() const { return page_idx_; }

    inline const loia::Vec<System *> &system_list() const { return system_list_; }

    inline const System *prev_system() const { return prev_system_; }

    inline const System *cur_system() const { return cur_system_; }

    inline const MeasureBase *prev_measure() const { return prev_measure_; }

    inline const MeasureBase *cur_measure() const { return cur_measure_; }

    inline const MeasureBase *next_measure() const { return next_measure_; }

    inline const MeasureBase *system_old_measure() const { return system_old_measure_; }

    inline const MeasureBase *page_old_measure() const { return page_old_measure_; }

    inline bool range_done() const { return range_done_; }

    inline const loia::HashSet<System *> &systems_needing_centering() const { return systems_needing_centering_; }

    inline bool must_recompute_headers_footers() const { return must_recompute_headers_footers_; }

    inline double total_brackets_width() const { return total_brackets_width_; }

    // Mutable
    inline void set_first_system(bool val) { first_system_ = val; }

    inline void set_first_system_indent(bool val) { first_system_indent_ = val; }

    inline void set_start_with_long_names(bool val) { start_with_long_names_ = val; }

    inline void set_tick(const Fraction &t) { tick_ = t; }

    inline void set_start_tick(const Fraction &t) { start_tick_ = t; }

    inline void set_end_tick(const Fraction &t) { end_tick_ = t; }

    inline void set_is_layout_all(bool v) { is_layout_all_ = v; }

    inline Page *page() { return page_; }

    inline void set_page(Page *p) { page_ = p; }

    inline void set_page_idx(page_idx_t idx) { page_idx_ = idx; }

    inline loia::Vec<System *> &system_list() { return system_list_; }

    inline void set_system_list(const loia::Vec<System *> &l) { system_list_ = l; }

    inline System *prev_system() { return prev_system_; }

    inline void set_prev_system(System *s) { prev_system_ = s; }

    inline System *cur_system() { return cur_system_; }

    inline void set_cur_system(System *s) { cur_system_ = s; }

    inline void set_prev_measure(const MeasureBase *m) { prev_measure_ = m; }

    inline void set_cur_measure(const MeasureBase *m) { cur_measure_ = m; }

    inline void set_next_measure(const MeasureBase *m) { next_measure_ = m; }

    inline void set_system_old_measure(const MeasureBase *m) { system_old_measure_ = m; }

    inline void set_page_old_measure(const MeasureBase *m) { page_old_measure_ = m; }

    inline void set_range_done(bool val) { range_done_ = val; }

    inline void add_system_needing_centering(System *s) { systems_needing_centering_.insert(s); }

    inline void remove_system_needing_centering(System *s) { systems_needing_centering_.erase(s); }

    inline void clear_systems_needing_centering() { systems_needing_centering_.clear(); }

    inline void set_must_recompute_headers_footers(bool val) { must_recompute_headers_footers_ = val; }

    inline void set_total_brackets_width(double val) { total_brackets_width_ = val; }

private:

    bool first_system_ = true;
    bool first_system_indent_ = true;
    bool start_with_long_names_ = true;

    Fraction tick_{0, 1};
    Fraction start_tick_;
    Fraction end_tick_;
    bool is_layout_all_ = false;

    Page *page_ = nullptr;
    page_idx_t page_idx_ = 0; // index in Score->page()s

    loia::Vec<System *> system_list_; // reusable systems
    System *prev_system_ = nullptr;   // used during page layout
    System *cur_system_ = nullptr;

    const MeasureBase *prev_measure_ = nullptr;
    const MeasureBase *cur_measure_ = nullptr;
    const MeasureBase *next_measure_ = nullptr;
    const MeasureBase *system_old_measure_ = nullptr;
    const MeasureBase *page_old_measure_ = nullptr;

    bool range_done_ = false;

    loia::HashSet<System *>
        systems_needing_centering_; // systems which have been laid out and still need SystemLayout::centerElementsBetweenStaves

    bool must_recompute_headers_footers_ =
        false; // we may need to re-compute headers/footers after laying out all pages if they contained a page count

    // cache
    double total_brackets_width_ = -1.0;
};

struct LayoutContext {
    LayoutContext(const Score &score, LayoutDataStore &store);
    ~LayoutContext();

    LayoutContext(const LayoutContext &) = delete;
    LayoutContext &operator=(const LayoutContext &) = delete;

    bool is_valid() const;

    inline LayoutDataStore &mut_layout_data() const { return store_; }

    template <typename T>
    inline typename T::LayoutData *mut_ldata(const T *item) const {
        return store_.mut_data(*item);
    }

    // Conf
    EngravingFontPtr engraving_font() const;

    inline const LayoutConfiguration &conf() const { return configuration_; }

    // Dom access
    const DomAccessor &dom() const;

    // State
    const LayoutState &state() const;
    LayoutState &mut_state();

    // Groups and segment borrows exist only for this layout run.
    GraceNotesGroup &update_grace_group(Chord *chord, bool after);
    const GraceNotesGroup *grace_group(const Chord *chord, bool after) const;

private:

    friend struct LayoutConfiguration;
    friend struct DomAccessor;

    inline const Score *score() const { return &score_; }

    const Score &score_;
    LayoutDataStore &store_;

    LayoutConfiguration configuration_;
    DomAccessor dom_;
    LayoutState state_;
    // Keep SIMD implementation headers from changing global math overloads in layout clients.
    struct GraceGroups;
    loia::Optional<loia::Box<GraceGroups>> grace_groups_;
    void clear_grace_attachments(const EngravingObject *object) const;
};

template <typename Item, loia::usize ChunkSize, ElementType... Types>
struct LayoutDataBinding {
    using Data = typename Item::LayoutData;
    static_assert(!__is_polymorphic(Data));
    static constexpr loia::usize chunk_size = ChunkSize;

    template <typename Action>
    static constexpr void bind(auto &table, loia::Array<bool, 256> &seen) {
        const auto invoke = +[](Action &action) -> decltype(auto) { return action.template operator()<Data>(); };
        if constexpr (sizeof...(Types) == 0) {
            table.fill(invoke);
        } else {
            (([&] {
                 const auto idx = static_cast<unsigned char>(Types);
                 if (seen[idx]) loia::consteval_fail("duplicate ElementType in LayoutDataDispatch");
                 seen[idx] = true;
                 table[idx] = invoke;
             }()),
             ...);
        }
    }
};

template <typename... Bindings>
struct LayoutDataDispatch {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    template <typename Action>
    static decltype(auto) dispatch(ElementType type, Action action) {
        using Result = decltype(action.template operator()<EngravingItem::LayoutData>());
        static constexpr auto table = [] {
            loia::Array<Result (*)(Action &), 256> result{};
            loia::Array<bool, 256> seen{};
            (Bindings::template bind<Action>(result, seen), ...);
            return result;
        }();
        return table[static_cast<unsigned char>(type)](action);
    }
};

// The unqualified binding supplies the default before the explicit entries override it.
using LayoutDataTypes = LayoutDataDispatch<
    LayoutDataBinding<EngravingItem, 64>, LayoutDataBinding<Accidental, 64, ElementType::ACCIDENTAL>,
    LayoutDataBinding<Ambitus, 16, ElementType::AMBITUS>,
    LayoutDataBinding<Arpeggio, 16, ElementType::ARPEGGIO, ElementType::CHORD_BRACKET>,
    LayoutDataBinding<Articulation, 16, ElementType::ARTICULATION, ElementType::ORNAMENT>,
    LayoutDataBinding<BagpipeEmbellishment, 16, ElementType::BAGPIPE_EMBELLISHMENT>, LayoutDataBinding<BarLine, 16, ElementType::BAR_LINE>,
    LayoutDataBinding<Beam, 64, ElementType::BEAM>, LayoutDataBinding<TremoloTwoChord, 16, ElementType::TREMOLO_TWOCHORD>,
    LayoutDataBinding<Bend, 16, ElementType::BEND>, LayoutDataBinding<Dynamic, 16, ElementType::DYNAMIC>,
    LayoutDataBinding<Expression, 16, ElementType::EXPRESSION>,
    LayoutDataBinding<TextBase, 64, ElementType::CAPO, ElementType::HARP_DIAGRAM, ElementType::INSTRUMENT_CHANGE, ElementType::JUMP,
                      ElementType::MARKER, ElementType::MEASURE_NUMBER, ElementType::MMREST_RANGE, ElementType::PLAY_COUNT_TEXT,
                      ElementType::PLAYTECH_ANNOTATION, ElementType::REHEARSAL_MARK, ElementType::STAFF_TEXT,
                      ElementType::STAVE_SHARING_LABEL, ElementType::STICKING, ElementType::STRING_TUNINGS, ElementType::SYSTEM_TEXT,
                      ElementType::TAPPING_TEXT, ElementType::TEMPO_TEXT, ElementType::TEXT, ElementType::TRIPLET_FEEL>,
    LayoutDataBinding<Chord, 64, ElementType::CHORD>, LayoutDataBinding<ChordLine, 16, ElementType::CHORDLINE>,
    LayoutDataBinding<Clef, 16, ElementType::CLEF>, LayoutDataBinding<DeadSlapped, 16, ElementType::DEAD_SLAPPED>,
    LayoutDataBinding<FiguredBassItem, 16, ElementType::FIGURED_BASS_ITEM>, LayoutDataBinding<FiguredBass, 16, ElementType::FIGURED_BASS>,
    LayoutDataBinding<Fingering, 16, ElementType::FINGERING>,
    LayoutDataBinding<SlurTie, 16, ElementType::SLUR, ElementType::TIE, ElementType::PARTIAL_TIE, ElementType::LAISSEZ_VIB,
                      ElementType::HAMMER_ON_PULL_OFF>,
    LayoutDataBinding<Fermata, 16, ElementType::FERMATA>,
    LayoutDataBinding<TextLineBase, 16, ElementType::VOLTA, ElementType::OTTAVA, ElementType::LET_RING, ElementType::GRADUAL_TEMPO_CHANGE,
                      ElementType::PALM_MUTE, ElementType::WHAMMY_BAR, ElementType::RASGUEADO, ElementType::HARMONIC_MARK,
                      ElementType::PICK_SCRAPE, ElementType::TEXTLINE, ElementType::PEDAL, ElementType::NOTELINE,
                      ElementType::TEXTLINE_BASE>,
    LayoutDataBinding<Glissando, 16, ElementType::GLISSANDO>, LayoutDataBinding<Trill, 16, ElementType::TRILL>,
    LayoutDataBinding<Vibrato, 16, ElementType::VIBRATO>, LayoutDataBinding<Lyrics, 64, ElementType::LYRICS>,
    LayoutDataBinding<LyricsLine, 16, ElementType::LYRICSLINE, ElementType::PARTIAL_LYRICSLINE>,
    LayoutDataBinding<Hairpin, 16, ElementType::HAIRPIN>, LayoutDataBinding<FretDiagram, 16, ElementType::FRET_DIAGRAM>,
    LayoutDataBinding<GuitarBend, 16, ElementType::GUITAR_BEND>, LayoutDataBinding<Harmony, 16, ElementType::HARMONY>,
    LayoutDataBinding<InstrumentName, 16, ElementType::INSTRUMENT_NAME>, LayoutDataBinding<KeySig, 16, ElementType::KEYSIG>,
    LayoutDataBinding<MeasureBase, 16, ElementType::HBOX, ElementType::VBOX, ElementType::TBOX, ElementType::FBOX>,
    LayoutDataBinding<Segment, 64, ElementType::SEGMENT>, LayoutDataBinding<Measure, 64, ElementType::MEASURE>,
    LayoutDataBinding<MeasureRepeat, 16, ElementType::MEASURE_REPEAT>, LayoutDataBinding<MMRest, 16, ElementType::MMREST>,
    LayoutDataBinding<Note, 64, ElementType::NOTE>, LayoutDataBinding<Rest, 64, ElementType::REST>,
    LayoutDataBinding<Tuplet, 16, ElementType::TUPLET>, LayoutDataBinding<Spacer, 16, ElementType::SPACER>,
    LayoutDataBinding<StaffState, 16, ElementType::STAFF_STATE>, LayoutDataBinding<System, 16, ElementType::SYSTEM>,
    LayoutDataBinding<Tapping, 16, ElementType::TAPPING>, LayoutDataBinding<TimeSig, 16, ElementType::TIMESIG>,
    LayoutDataBinding<TremoloBar, 16, ElementType::TREMOLOBAR>, LayoutDataBinding<TimeTickAnchor, 16, ElementType::TIME_TICK_ANCHOR>,
    LayoutDataBinding<Parenthesis, 16, ElementType::PARENTHESIS>
>;

const ItemLayoutData &empty_layout_data(ElementType type);
} // namespace engrave::score::rendering::score

export extern "C++" {

    namespace engrave::score::rendering::score {

    struct ScoreRenderer {
        ScoreRenderer();
        ~ScoreRenderer();

        // Import/standalone scratch is transferred to Document's runtime owner.
        LayoutDataStore &layout_data_store(Score &score);
        LayoutDataStore &create_layout_data_store(Score &score);
        loia::Optional<loia::Box<LayoutDataStore>> take_layout_data_store(Score &score);
        void release_layout_data_store(Score &score);
        // Test-only observation of item-level rendering entry points.
        static inline void (*layout_hook)(const EngravingItem *) = nullptr;

        struct ScorePaintOptions {
            bool print_page_background = true;
            int from_page = -1; // 0 is first
            int to_page = -1;
            int device_dpi = -1;

            loia::UniqueFn<bool() const> on_new_page;
        };

        template <typename T>
        void layout_item(T item) {
            static_assert(is_supported_v<T>, "unsupported ScoreRenderer::layout_item target");
            do_layout_item(static_cast<EngravingItem *>(item));
        }

        // Main interface
        void layout_score(const Score &source, LayoutDataStore &store, const Fraction &st, const Fraction &et) const;
        void layout_headers_footers(const Score &source, LayoutDataStore &store) const;

        SizeF page_size_inch(const Score *score) const;
        void paint_score(engrave::base::draw::Painter *painter, const Score *score, const ScorePaintOptions &opt) const;

        //! TODO Investigation is required, probably these functions or their calls should not be.
        // Other
        void layout_beam1(Beam *item);
        void layout_beam1(const Beam *item, LayoutDataStore &store);
        void layout_stem(Chord *item);
        void layout_stem(const Chord *item, LayoutDataStore &store);

        // Layout Text 1
        void layout_text1(const TextBase *item, LayoutDataStore &store, bool base = false);

        bool score_has_timestamp_headers_footers(const Score *score) const;

    private:
        template <typename T, typename... Ts>
        static constexpr bool is_supported_ptr_v = loia::is_pointer_v<T> && (loia::is_convertible_v<T, Ts *> || ...);

        template <typename T>
        static constexpr bool is_supported_v =
            loia::is_same_v<T, EngravingItem *> ||
            is_supported_ptr_v<T, Accidental, Arpeggio, BarLine, Box, Clef, Dynamic, FiguredBassItem, FretDiagram, Harmony, Image, KeySig,
                               SLine, Lyrics, Parenthesis, Rest, Spanner, Slur, SlurTie, Spacer, StaffText, TextBase, Text, TimeSig>;

        struct ScratchLayouts;
        loia::Optional<loia::Box<ScratchLayouts>> scratch_layouts_;
        // Layout Single Item
        void do_layout_item(EngravingItem *item);
    };
    } // namespace engrave::score::rendering::score
} // extern "C++"

namespace engrave::score::rendering::score {
enum struct SlopeConstraint : char {
    NO_CONSTRAINT,
    FLAT,
    SMALL_SLOPE,
};
} // namespace engrave::score::rendering::score

export namespace engrave::score::rendering::score {
struct BeamTremoloLayout {

    static void setup_l_data(const BeamBase *item, BeamBase::LayoutData *ldata, const LayoutContext &ctx);

    static bool calculate_anchors(const BeamBase *item, BeamBase::LayoutData *ldata, const LayoutContext &ctx,
                                  const loia::Vec<const ChordRest *> &chord_rests, const loia::Vec<BeamBase::NotePosition> &note_positions);

    static double chord_beam_anchor_x(const BeamBase::LayoutData *ldata, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static double chord_beam_anchor_y(const BeamBase::LayoutData *ldata, const ChordRest *chord);
    static PointF chord_beam_anchor(const BeamBase::LayoutData *ldata, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static int get_max_slope(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests);
    static void extend_stem(const BeamBase::LayoutData *ldata, const Chord *chord, double addition, const LayoutContext &ctx);
    static void extend_stem(const BeamBase::LayoutData *ldata, Chord *chord, double addition);
    static int min_stem_length(const ChordRest *cr, const BeamBase::LayoutData *ldata);
    static int stroke_count(const BeamBase::LayoutData *ldata, const ChordRest *cr);
    static bool no_slope(const Beam *beam);

private:

    static int get_target_staff_line(const BeamBase::LayoutData *ldata, const LayoutContext &ctx, const ChordRest *start_chord,
                                     const ChordRest *end_chord, const int staff_lines, const staff_idx_t beam_staff_idx,
                                     const staff_idx_t actual_beam_staff_idx);
    static int compute_desired_slant(const BeamBase *item, const BeamBase::LayoutData *ldata,
                                     const loia::Vec<const ChordRest *> &chord_rests, const BeamBase::NotePosition &start_pos,
                                     const BeamBase::NotePosition &end_pos, const loia::Vec<const Chord *> &closest_chords_to_beam,
                                     int target_line, int dictator, int pointer);
    static SlopeConstraint get_slope_constraint(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests,
                                                const BeamBase::NotePosition &start_pos, const BeamBase::NotePosition &end_pos);
    static void offset_beam_with_anchor_shortening(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests,
                                                   int &dictator, int &pointer, int staff_lines, bool is_start_dictator,
                                                   int stem_length_dictator, const int target_line);
    static bool is_valid_beam_position(const bool is_up, int y_pos, bool is_start, bool is_ascending, bool is_flat, int staff_lines,
                                       bool is_outer);
    static bool is_beam_inside_staff(int y_pos, int staff_lines, bool allow_floater);
    static void set_small_inner_beam_pos(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests, int &dictator,
                                         int &pointer, const int staff_lines, const bool is_flat, const bool is_small,
                                         const LayoutContext &ctx);
    static int get_outer_beam_pos_offset(const BeamBase::LayoutData *ldata, int inner_beam, int beam_count, int staff_lines);
    static void offset_beam_to_remove_collisions(const BeamBase *item, const BeamBase::LayoutData *ldata,
                                                 const loia::Vec<const ChordRest *> &chord_rests, int &dictator, int &pointer,
                                                 const double start_x, const double end_x, bool is_flat, bool is_start_dictator);
    static int get_beam_count(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests);
    static bool is64th_beam_position_exception(const int beam_spacing, int &y_pos, int staff_lines);
    static int find_valid_beam_offset(const BeamBase::LayoutData *ldata, int outer, int beam_count, int staff_lines, bool is_start,
                                      bool is_ascending, bool is_flat);
    static void set_valid_beam_positions(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests, int &dictator,
                                         int &pointer, int beam_count_d, int beam_count_p, int staff_lines, bool is_start_dictator,
                                         bool is_flat, bool is_ascending);
    static void add_middle_line_slant(const BeamBase::LayoutData *ldata, int &dictator, int &pointer, int beam_count, int target_line,
                                      int interval, int desired_slant);
    static void add8th_space_slant(BeamBase::LayoutData *ldata, PointF &dictator_anchor, int dictator, int pointer, int beam_count,
                                   int interval, int target_line, bool flat);
    static bool calculate_anchors_cross(const BeamBase *item, BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests,
                                        const LayoutConfiguration &conf);
    static bool compute_tremolo_up(const BeamBase::LayoutData *ldata);
};

struct ChordPosInfo {
    loia::Vec<const Chord *> chords;
    loia::Vec<const Note *> up_stem_notes;
    loia::Vec<const Note *> down_stem_notes;
    int up_voices = 0;
    int down_voices = 0;
    double max_up_width = 0.0;
    double max_down_width = 0.0;
    double max_up_mag = 0.0;
    double max_down_mag = 0.0;

    // dots and hooks can affect layout of notes as well as vice versa
    int up_dots = 0;
    int down_dots = 0;
    bool up_hooks = false;
    bool down_hooks = false;

    // also check for grace notes
    bool up_grace = false;
    bool down_grace = false;
};

struct OffsetInfo {
    double up_offset = 0.0;            // offset to apply to upstem chords
    double down_offset = 0.0;          // offset to apply to downstem chords
    double dot_adjust = 0.0;           // additional chord offset to account for dots
    double dot_adjust_threshold = 0.0; // if it exceeds this amount

    // centering adjustments for whole note, breve, and small chords
    double center_up = 0.0;          // offset to apply in order to center upstem chords
    double oversize_up = 0.0;        // adjustment to oversized upstem chord needed if laid out to the right
    double center_down = 0.0;        // offset to apply in order to center downstem chords
    double center_adjust_up = 0.0;   // adjustment to upstem chord needed after centering donwstem chord
    double center_adjust_down = 0.0; // adjustment to downstem chord needed after centering upstem chord

    loia::BTreeSet<track_idx_t> tracks_to_adjust;
};

struct ChordLayout {

    static void layout(const Chord *item, LayoutContext &ctx);
    static void layout_note_lines(LayoutDataStore &store, const Chord *chord);

    static void layout_spanners(const Chord *item, LayoutContext &ctx);

    static void layout_articulations(const Chord *item, LayoutContext &ctx);
    static void layout_articulations2(const Chord *item, LayoutContext &ctx, bool layout_on_cross_beam_side = false);
    static void layout_articulations3(const Chord *item, const Slur *s, LayoutContext &ctx);

    static void layout_stem(const Chord *item, const LayoutContext &ctx);
    static void refresh_shape(LayoutDataStore &store, const Chord *item);

    static void compute_up(const Chord *item, ChordRest::LayoutData *ldata, const LayoutContext &ctx);
    static void compute_up(const ChordRest *item, const LayoutContext &ctx);
    static int compute_auto_stem_direction(const loia::Vec<int> &note_distances);
    static bool is_chord_pos_below_beam(const Chord *item, const Beam *beam);
    static bool is_chord_pos_below_trem(const Chord *item, const TremoloTwoChord *trem);

    static void layout_chords1(LayoutContext &ctx, const Segment *segment, staff_idx_t staff_idx);
    static double layout_chords2(loia::Vec<const Note *> &notes, bool up, LayoutContext &ctx);
    static void layout_chords3(const loia::Vec<const Chord *> &, const loia::Vec<const Note *> &, const Staff *, LayoutContext &ctx);
    static void layout_ledger_lines(const loia::Vec<const Chord *> &chords, LayoutContext &ctx);
    static void get_note_list_for_dots(const Chord *c, loia::Vec<const Note *> &, loia::Vec<const Note *> &, loia::Vec<int> &);
    static void reposition_grace_notes_after(const Segment *segment, loia::usize tracks, LayoutContext &ctx);
    static void append_grace_notes(Chord *chord, LayoutContext &ctx);
    static Segment *grace_notes_after_segment(const Chord *chord);
    static void clear_line_attach_points(const Measure *measure, LayoutDataStore &store);
    static void update_line_attach_points(const Chord *chord, bool is_first_in_measure, LayoutContext &ctx);

    static void layout_chord_base_fingering(const Chord *chord, System *system, LayoutContext &ctx);

    static void layout_jianpu_duration_lines(const Chord *item, LayoutContext &ctx);
    static void layout_jianpu_octave_dots(const Chord *item, LayoutContext &ctx);
    // The chords of relaid measures were laid out afresh, off their bands, while the system's
    // slur segments for them still sit where the bands last put them; those segments move
    // only as far as the bands do.
    static void layout_voice_offsets(System *system, staff_idx_t staff_idx, LayoutContext &ctx,
                                     loia::Span<const MeasureBase *const> relaid = {});

    static void check_start_end_slurs(const Chord *chord, LayoutContext &ctx);

    static void fill_shape(const ChordRest *item, ChordRest::LayoutData *ldata, const LayoutConfiguration &conf);
    static void fill_shape(const Chord *item, ChordRest::LayoutData *ldata);
    static void fill_shape(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutConfiguration &conf);

    static void add_line_attach_points(const Spanner *spanner, LayoutDataStore &store);

    static bool chord_has_dots_all_invisible(const Chord *chord);

    static double center_x(const Chord *chord);

private:
    friend struct RestLayout;

    static void layout_pitched(const Chord *item, LayoutContext &ctx);
    static void layout_tablature(const Chord *item, LayoutContext &ctx);

    static void layout_lv_articulation(const Chord *item, LayoutContext &ctx);

    static void layout_note2(const Note *note, LayoutContext &ctx);

    static void create_paren_groups(LayoutDataStore &store, const Chord *chord);

    static void place_dots(const loia::Vec<const Chord *> &chords, const loia::Vec<const Note *> &notes, LayoutContext &ctx);

    static void set_dot_relative_line(const Note *note, int dot_move, LayoutContext &ctx);
    static void set_dot_x(LayoutDataStore &store, const loia::Vec<const Chord *> &chords,
                          const loia::Array<double, 3 * ::engrave::score::voices> &dot_pos, const Staff *staff, const double up_dot_pos_x,
                          const double down_dot_pos_x);

    static void skip_accidentals(LayoutDataStore &store, const Segment *segment, track_idx_t start_track, track_idx_t end_track);

    static Shape chord_rest_shape(const ChordRest *item);

    static bool leave_space_for_tie(const Articulation *item);

    static bool compute_up_beam_case(const Chord *item, const Beam *beam);
    static bool compute_up_tremolo_case(const Chord *item, const TremoloTwoChord *tremolo, const LayoutContext &ctx);

    static void update_ledger_lines(const Chord *item, LayoutContext &ctx);

    static ChordPosInfo calculate_chord_pos_info(const Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track,
                                                 track_idx_t part_end_track, LayoutContext &ctx);
    static void calculate_max_note_widths(ChordPosInfo &pos_info, const Fraction &tick, const Staff *staff, LayoutContext &ctx);
    static OffsetInfo centre_chords(const Segment *segment, ChordPosInfo &pos_info, staff_idx_t staff_idx, const Fraction &tick,
                                    LayoutContext &ctx);
    static void calculate_chord_offsets(const Segment *segment, staff_idx_t staff_idx, const Fraction &tick, OffsetInfo &offset_info,
                                        ChordPosInfo &pos_info, LayoutContext &ctx);
    static void apply_chord_offsets(const Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track, track_idx_t part_end_track,
                                    OffsetInfo &offset_info, const ChordPosInfo &pos_info, LayoutContext &ctx);
};

struct MeasureLayout {
    struct MeasureStartEndPos {
        inline MeasureStartEndPos(double x1, double x2) : x1(x1), x2(x2) {}

        double x1;
        double x2;
    };

    MeasureLayout() = default;

    static void layout2(const Measure *item, LayoutContext &ctx);

    static void get_next_measure(LayoutContext &ctx);
    static void layout_measure(const MeasureBase *current_mb, LayoutContext &ctx);

    static void compute_pre_spacing_items(const Measure *m, LayoutContext &ctx);

    static void layout_staff_lines(const Measure *m, LayoutContext &ctx);
    static void layout_play_count_text(const Measure *m, LayoutContext &ctx);
    static void layout_measure_number(const Measure *m, LayoutContext &ctx);
    static void layout_measure_elements(const Measure *m, LayoutContext &ctx);

    static void create_end_bar_lines(const Measure *m, bool is_last_measure_in_system, LayoutContext &ctx);
    static const Segment *add_header_clef(const Measure *m, bool is_first_clef, const Staff *staff, LayoutContext &ctx);
    static const Segment *add_header_key_sig(const Measure *m, bool is_first_keysig, const Staff *staff, LayoutContext &ctx);
    static void add_system_header(const Measure *m, bool is_first_system, LayoutContext &ctx);
    static void remove_system_header(const Measure *m, LayoutDataStore &store);
    static void remove_system_header(const Measure *m, LayoutContext &ctx);
    static void remove_system_header(Measure *m);
    static void add_system_trailer(const Measure *m, const Measure *nm, LayoutContext &ctx);
    static void remove_system_trailer(const Measure *m, LayoutContext &ctx);

    static void set_repeat_courtesies_and_parens(const Measure *m, LayoutContext &ctx);

    static void update_grace_notes(const Measure *measure, LayoutContext &ctx);

    static void create_system_begin_bar_line(const Measure *m, LayoutContext &ctx);

    static void stretch_measure_in_practice_mode(const Measure *m, double target_width, LayoutContext &ctx);

    static void layout_time_tick_anchors(const Measure *m, LayoutContext &ctx);

    static MeasureStartEndPos get_measure_start_end_pos(const Measure *measure, const Segment *first_cr_seg, const staff_idx_t staff_idx,
                                                        const bool needs_header_exception, const bool modern_mm_rest,
                                                        const LayoutContext &ctx);

    static void update_key_signatures(const Measure *measure, LayoutContext &ctx);


private:
    static void bar_lines_set_span(const Segment *seg, LayoutContext &ctx);

    static void layout_partial_width(const Measure *m, staff_idx_t staff_idx, StaffLinesData &data, LayoutContext &ctx, double w,
                                     double w_partial, bool align_left);

    static void move_to_next_measure(LayoutContext &ctx);

    static void set_clef_seg_visibility(const Measure *m, bool is_last_measure_in_system, LayoutContext &ctx);

    static void set_courtesy_time_sig(const Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                      const SegmentType seg_type, LayoutContext &ctx);
    static void set_courtesy_key_sig(const Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                     const SegmentType seg_type, LayoutContext &ctx);
    static void set_courtesy_clef(const Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                  const SegmentType seg_type, LayoutContext &ctx);

    static void remove_repeat_courtesy_parentheses_measure(const Measure *m, const bool continuation, LayoutContext &ctx);
    static void remove_repeat_courtesy_parenthesis(const EngravingItem *item, LayoutContext &ctx,
                                                   const DirectionH direction = DirectionH::AUTO);
    static void add_repeat_courtesy_parentheses(const Measure *m, const bool continuation, LayoutContext &ctx);
    static void add_repeat_courtesies(const Measure *m, LayoutContext &ctx);
    static void remove_repeat_courtesies(LayoutDataStore &store, const Measure *m);
    static void add_repeat_continuation_courtesies(const Measure *m, LayoutContext &ctx);
    static void remove_repeat_continuation_courtesies(LayoutDataStore &store, const Measure *m);
};

struct TLayout {

    static void layout_item(const EngravingItem *item, LayoutContext &ctx); // factory (pure-const authored items)
    static void layout_item(EngravingItem *item, LayoutContext &ctx);       // factory (mixed / layout-owned items)
    static void complete_item_shape(const EngravingItem &item, EngravingItem::LayoutData &data, const LayoutConfiguration &conf);

    static void layout_accidental(const Accidental *item, Accidental::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_ambitus(const Ambitus *item, Ambitus::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_arpeggio(const Arpeggio *item, Arpeggio::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_chord_bracket(const ChordBracket *item, ChordBracket::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_articulation(const Articulation *item, Articulation::LayoutData *ldata, LayoutDataStore &store);
    static void fill_articulation_shape(const Articulation *item, Articulation::LayoutData *ldata);

    static void layout_bar_line(const BarLine *item, BarLine::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_bar_line2(const BarLine *item, LayoutContext &ctx);
    static void layout_beam(const Beam *item, const LayoutContext &ctx);
    static void layout_beam1(const Beam *item, LayoutContext &ctx);
    static void layout_bend(const Bend *item, Bend::LayoutData *ldata);

    static void layout_h_box(const HBox *item, HBox::LayoutData *ldata, LayoutContext &ctx);
    static void layout_v_box(const VBox *item, VBox::LayoutData *ldata, LayoutContext &ctx);
    static void layout_f_box(const FBox *item, FBox::LayoutData *ldata, LayoutContext &ctx);
    static void layout_t_box(const TBox *item, TBox::LayoutData *ldata, LayoutContext &ctx);

    static void layout_bracket(System *system, System::BracketData &b, const LayoutConfiguration &conf);
    static void layout_bracket(System *system, const Score *score, System::BracketData &b, const LayoutConfiguration &conf);
    static void layout_breath(const Breath *item, Breath::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_chord(const Chord *item, LayoutContext &ctx);
    static void layout_chord_line(const ChordLine *item, ChordLine::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_clef(const Clef *item, Clef::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_capo(const Capo *item, Capo::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_dead_slapped(const DeadSlapped *item, DeadSlapped::LayoutData *ldata);
    static void layout_dynamic(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_expression(const Expression *item, Expression::LayoutData *ldata);

    static void layout_fermata(const Fermata *item, Fermata::LayoutData *ldata);
    static void layout_figured_bass(const FiguredBass *item, FiguredBass::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_fingering(const Fingering *item, Fingering::LayoutData *ldata);
    static void layout_fret_diagram(const FretDiagram *item, FretDiagram::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_glissando(Glissando *item, LayoutContext &ctx);
    static void layout_glissando_segment(const Glissando *gliss, LineSegmentDataBase &seg);
    static void layout_grace_notes_group(GraceNotesGroup *item, LayoutContext &ctx);
    static void layout_grace_notes_group2(GraceNotesGroup *item);
    static void layout_gradual_tempo_change_segment(const GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg,
                                                    LayoutContext &ctx);
    static void layout_gradual_tempo_change(GradualTempoChange *item, LayoutContext &ctx);
    static void layout_guitar_bend(GuitarBend *item, LayoutContext &ctx, System *system = nullptr);
    static void layout_guitar_bend_segment(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void fill_guitar_bend_segment_shape(const GuitarBend *bend, GuitarBendSegmentData &seg);

    static void layout_hairpin_segment(const Hairpin *hp, loia::u32 seg_idx, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_hairpin(Hairpin *item, LayoutContext &ctx);
    static void layout_hammer_on_pull_off(const HammerOnPullOff *item, LayoutContext &ctx);
    static void layout_hammer_on_pull_off_segment(const HammerOnPullOff *hopo, SlurTieSegmentData &seg, LayoutContext &ctx);
    static void layout_harp_pedal_diagram(const HarpPedalDiagram *item, HarpPedalDiagram::LayoutData *ldata);
    static void layout_harmonic_mark_segment(const HarmonicMark *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_harmony(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_hook(const Chord *chord, Chord::HookData &hook);

    static void layout_image(const Image *item, Image::LayoutData *ldata);
    static void layout_instrument_change(const InstrumentChange *item, InstrumentChange::LayoutData *ldata);
    static void layout_instrument_name(const InstrumentName *item, InstrumentName::LayoutData *ldata);

    static void layout_jianpu_duration_line(const ChordRest *cr, ChordRest::JianpuDurationLineData &line, const LayoutContext &ctx);
    static void layout_jianpu_octave_dot(const Note *note, Note::JianpuOctaveDotData &dot, const LayoutContext &ctx);
    static void layout_jump(const Jump *item, Jump::LayoutData *ldata);

    static void layout_key_sig(const KeySig *item, KeySig::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_laissez_vib(const LaissezVib *item);
    static void layout_ledger_line(const Chord *chord, Chord::LedgerLineData &ll, const LayoutContext &ctx);
    static void layout_let_ring(LetRing *item, LayoutContext &ctx);
    static void layout_let_ring_segment(const LetRing *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_value_line_segment(const SLine *line, loia::u32 seg_idx, LineSegmentDataBase &seg, LayoutContext &ctx);
    static void layout_lyrics(Lyrics *item, LayoutContext &ctx);
    static void layout_lyrics_line(LyricsLine *item);
    static void layout_lyrics_line_segment(const LyricsLine *line, LyricsLineSegmentData &seg, LayoutContext &ctx);

    static void layout_marker(const Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
    static void layout_measure_base(const MeasureBase *item, LayoutContext &ctx);                                      // factory
    static void layout_base_measure_base(const MeasureBase *item, MeasureBase::LayoutData *ldata, LayoutContext &ctx); // base class
    static void layout_measure_number(const MeasureNumber *item, MeasureNumber::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_measure_repeat(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_measure_repeat_extender(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest(const MMRest *item, MMRest::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest_range(const MMRestRange *item, MMRestRange::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_note(const Note *item, Note::LayoutData *ldata);
    static KeySigEvent jianpu_key_sig_event(const Note &note);
    static void fill_note_shape(const Note *item, Note::LayoutData *ldata);
    static void layout_note_anchored_value_line(SLine *item, LayoutContext &ctx);
    static void layout_note_line(NoteLine *item, LayoutContext &ctx);
    static void layout_note_line_segment(const NoteLine *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_ornament(const Ornament *item, Ornament::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_ornament_cue_note(const Ornament *item, LayoutContext &ctx);

    static void layout_ottava(Ottava *item, LayoutContext &ctx);
    static void layout_ottava_segment(const Ottava *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_palm_mute(PalmMute *item, LayoutContext &ctx);
    static void layout_palm_mute_segment(const PalmMute *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_parenthesis(const Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_pedal(Pedal *item, LayoutContext &ctx);
    static void layout_pedal_segment(const Pedal *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_pick_scrape_segment(const PickScrape *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_play_count_text(const PlayCountText *item, PlayCountText::LayoutData *ldata);
    static void layout_play_tech_annotation(const PlayTechAnnotation *item, PlayTechAnnotation::LayoutData *ldata);

    static void layout_rasgueado_segment(const Rasgueado *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_rehearsal_mark(const RehearsalMark *item, RehearsalMark::LayoutData *ldata);
    static void layout_rest(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_value_line(SLine *item, LayoutContext &ctx);
    static void layout_slur(const Slur *item, LayoutContext &ctx);
    static void layout_spacer(const Spacer *item, LayoutContext &ctx);
    static void layout_spanner(Spanner *item, LayoutContext &ctx);
    static void layout_staff_lines(const Measure *m, staff_idx_t staff_idx, StaffLinesData &data, LayoutContext &ctx);
    static void layout_for_width(const Measure *m, staff_idx_t staff_idx, StaffLinesData &data, double w, LayoutContext &ctx);
    static void layout_staff_state(const StaffState *item, StaffState::LayoutData *ldata);
    static void layout_staff_text(const StaffText *item, StaffText::LayoutData *ldata);
    static void layout_stave_sharing_label(const StaveSharingLabel *item, StaveSharingLabel::LayoutData *ldata);
    static void layout_staff_type_change(const StaffTypeChange *item, StaffTypeChange::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_stem(const Chord *chord, Chord::StemData &stem, const LayoutConfiguration &conf);
    static void layout_stem_slash(const Chord *chord, Chord::StemSlashData &slash, const LayoutConfiguration &conf);
    static void layout_sticking(const Sticking *item, Sticking::LayoutData *ldata);
    static void layout_string_tunings(const StringTunings *item, LayoutContext &ctx);

    static void layout_symbol(const Symbol *item, Symbol::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_f_symbol(const FSymbol *item, FSymbol::LayoutData *ldata);

    static void layout_system_divider(const SystemDivider *item, SystemDivider::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_system_text(const SystemText *item, SystemText::LayoutData *ldata);

    static void layout_tab_duration_symbol(const ChordRest *cr, ChordRest::TabDurationData &td);
    static void layout_tab_duration_symbol2(const Chord *chord, ChordRest::TabDurationData &td);
    static void layout_tapping(const Tapping *item, Tapping::LayoutData *ldata, LayoutContext &ctx);
    static void layout_tempo_text(const TempoText *item, TempoText::LayoutData *ldata);

    static void layout_text(const Text *item, Text::LayoutData *ldata);

    static void layout_text_line(TextLine *item, LayoutContext &ctx);
    static void layout_text_line_segment(const TextLine *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_text_line_base(TextLineBase *item, LayoutContext &ctx);
    static void layout_text_line_base_segment(const TextLineBase *tl, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static Shape recalculate_text_line_base_segment_shape(const TextLineBase *tl, const TextLineBaseSegmentData &seg);

    static void layout_tie(const Tie *item, LayoutContext &ctx);
    static void layout_time_sig(const TimeSig *item, TimeSig::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_time_tick_anchor(const TimeTickAnchor *item, LayoutContext &);
    static void layout_tremolo_single(const TremoloSingleChord *item, LayoutContext &ctx);
    static void layout_tremolo_two(const TremoloTwoChord *item, LayoutContext &ctx);
    static void layout_tremolo_bar(const TremoloBar *item, TremoloBar::LayoutData *ldata);
    static void layout_trill(Trill *item, LayoutContext &ctx);
    static void layout_trill_segment(const Trill *trill, SymbolLineSegmentData &seg, LayoutContext &ctx);
    static void fill_trill_segment_shape(const Trill *trill, SymbolLineSegmentData &seg, const LayoutConfiguration &conf);
    static void layout_triplet_feel(const TripletFeel *item, TripletFeel::LayoutData *ldata);
    static void layout_tuplet(const Tuplet *item, LayoutContext &ctx);
    static void fill_tuplet_shape(const Tuplet *item, Tuplet::LayoutData *ldata);

    static void layout_vibrato(Vibrato *item, LayoutContext &ctx);
    static void layout_vibrato_segment(const Vibrato *vibrato, SymbolLineSegmentData &seg, LayoutContext &ctx);
    static void layout_volta(Volta *item, LayoutContext &ctx);
    static void layout_volta_segment(const Volta *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_whammy_bar_segment(const WhammyBar *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void update_barline_shape(const BarLine *item, BarLine::LayoutData *ldata, const LayoutContext &ctx);

    // layoutSystem;
    static loia::u32 layout_system_lyrics_line(LyricsLine *line, System *system, LayoutContext &ctx);
    static loia::u32 layout_system_value_s_line(SLine *line, System *system, LayoutContext &ctx);

private:

    friend struct SlurTieLayout;
    friend struct PageLayout;

    static void layout_figured_bass_item(const FiguredBassItem *item, FiguredBassItem::LayoutData *ldata, const LayoutContext &ctx);

    static double volta_mid_end_segment_start_x(const Volta *volta, System *system, LayoutContext &ctx);

    static void manage_hairpin_snapping(const Hairpin *hp, loia::u32 seg_idx, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void check_rehearsal_mark_vs_big_time_sig(const RehearsalMark *item, RehearsalMark::LayoutData *ldata);

    static void manage_tempo_change_snapping(const GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg,
                                             LayoutContext &ctx);
    static void do_layout_gradual_tempo_change_segment(const GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg,
                                                       LayoutContext &ctx);

    static void align_tab_grace_notes_to_main_stave(GraceNotesGroup *grace_notes, const Staff *notation_staff, LayoutContext &ctx);

    static void layout_group_bracket(System *system, System::BracketData &b, const LayoutConfiguration &conf);
};
} // namespace engrave::score::rendering::score
