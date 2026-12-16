module engrave.score.dom:impl_treedispatch;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :beam;
import :slurs;
import :lines;
import :notation;
import :text;
import :lyrics_harmony;
import :staff;
import :parts;
import :page_layout;
import :score;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {

struct TreeDispatch::Impl {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    struct Entry {
        void (*scan_elements)(const EngravingObject &, loia::FnRef<void(const EngravingItem *)>);
        void (*set_score)(EngravingObject &, Score *);
        void (*unlink_tracked)(EngravingObject &);
        void (*add)(EngravingItem &, EngravingItem *);
        void (*remove)(EngravingItem &, EngravingItem *);
        void (*set_track)(EngravingItem &, track_idx_t);
        void (*added)(EngravingItem &);
        void (*removed)(EngravingItem &);
    };

    template <typename T>
    static constexpr Entry make_object_entry() noexcept {
        static_assert(loia::is_base_of_v<EngravingObject, T>);
        static_assert(!loia::is_base_of_v<EngravingItem, T>);
        return {
            +[](const EngravingObject &o, loia::FnRef<void(const EngravingItem *)> func) {
                static_cast<const T &>(o).T::scan_elements_impl(func);
            },
            +[](EngravingObject &o, Score *s) { static_cast<T &>(o).T::set_score_impl(s); },
            +[](EngravingObject &o) { static_cast<T &>(o).T::unlink_tracked_impl(); },
            +[](EngravingItem &, EngravingItem *) {},
            +[](EngravingItem &, EngravingItem *) {},
            +[](EngravingItem &, track_idx_t) {},
            +[](EngravingItem &) {},
            +[](EngravingItem &) {},
        };
    }

    template <typename T>
    static constexpr Entry make_item_entry() noexcept {
        static_assert(loia::is_base_of_v<EngravingItem, T>);
        return {
            +[](const EngravingObject &o, loia::FnRef<void(const EngravingItem *)> func) {
                static_cast<const T &>(o).T::scan_elements_impl(func);
            },
            +[](EngravingObject &o, Score *s) { static_cast<T &>(o).T::set_score_impl(s); },
            +[](EngravingObject &o) { static_cast<T &>(o).T::unlink_tracked_impl(); },
            +[](EngravingItem &i, EngravingItem *e) { static_cast<T &>(i).T::add_impl(e); },
            +[](EngravingItem &i, EngravingItem *e) { static_cast<T &>(i).T::remove_impl(e); },
            +[](EngravingItem &i, track_idx_t val) { static_cast<T &>(i).T::set_track_impl(val); },
            +[](EngravingItem &i) { static_cast<T &>(i).T::added_impl(); },
            +[](EngravingItem &i) { static_cast<T &>(i).T::removed_impl(); },
        };
    }

    template <typename T>
    static constexpr void bind_object(loia::Array<Entry, 256> &table, loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) loia::consteval_fail("ElementType out of range in TreeDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in TreeDispatch");
        seen[idx] = true;
        table[idx] = make_object_entry<T>();
    }

    template <typename T>
    static constexpr void bind_item(loia::Array<Entry, 256> &table, loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) loia::consteval_fail("ElementType out of range in TreeDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in TreeDispatch");
        seen[idx] = true;
        table[idx] = make_item_entry<T>();
    }

    static constexpr void bind_sentinel(loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) loia::consteval_fail("sentinel ElementType out of range in TreeDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in TreeDispatch");
        seen[idx] = true;
    }

    static constexpr loia::Array<Entry, 256> make_table() {
        loia::Array<Entry, 256> result{};
        result.fill(make_object_entry<EngravingObject>());
        loia::Array<bool, 256> seen{};

        bind_sentinel(seen, ElementType::INVALID);
        bind_item<BracketItem>(result, seen, ElementType::BRACKET_ITEM);
        bind_object<Part>(result, seen, ElementType::PART);
        bind_object<SharedPart>(result, seen, ElementType::SHARED_PART);
        bind_item<Staff>(result, seen, ElementType::STAFF);
        bind_object<Score>(result, seen, ElementType::SCORE);
        bind_item<Text>(result, seen, ElementType::TEXT);
        bind_item<LayoutBreak>(result, seen, ElementType::LAYOUT_BREAK);
        bind_item<MeasureNumber>(result, seen, ElementType::MEASURE_NUMBER);
        bind_item<MMRestRange>(result, seen, ElementType::MMREST_RANGE);
        bind_item<InstrumentName>(result, seen, ElementType::INSTRUMENT_NAME);
        bind_item<BarLine>(result, seen, ElementType::BAR_LINE);
        bind_sentinel(seen, ElementType::STAFF_LINES);
        bind_item<SystemDivider>(result, seen, ElementType::SYSTEM_DIVIDER);
        bind_item<Slur>(result, seen, ElementType::SLUR);
        bind_sentinel(seen, ElementType::SLUR_SEGMENT);
        bind_item<Tie>(result, seen, ElementType::TIE);
        bind_sentinel(seen, ElementType::TIE_SEGMENT);
        bind_item<LaissezVib>(result, seen, ElementType::LAISSEZ_VIB);
        bind_sentinel(seen, ElementType::LAISSEZ_VIB_SEGMENT);
        bind_item<PartialTie>(result, seen, ElementType::PARTIAL_TIE);
        bind_sentinel(seen, ElementType::PARTIAL_TIE_SEGMENT);
        bind_sentinel(seen, ElementType::STEM_SLASH);
        bind_item<Arpeggio>(result, seen, ElementType::ARPEGGIO);
        bind_item<ChordBracket>(result, seen, ElementType::CHORD_BRACKET);
        bind_item<Accidental>(result, seen, ElementType::ACCIDENTAL);
        bind_sentinel(seen, ElementType::LEDGER_LINE);
        bind_sentinel(seen, ElementType::STEM);
        bind_sentinel(seen, ElementType::HOOK);
        bind_item<Note>(result, seen, ElementType::NOTE);
        bind_item<Clef>(result, seen, ElementType::CLEF);
        bind_item<KeySig>(result, seen, ElementType::KEYSIG);
        bind_item<Ambitus>(result, seen, ElementType::AMBITUS);
        bind_item<TimeSig>(result, seen, ElementType::TIMESIG);
        bind_item<Rest>(result, seen, ElementType::REST);
        bind_item<MMRest>(result, seen, ElementType::MMREST);
        bind_item<DeadSlapped>(result, seen, ElementType::DEAD_SLAPPED);
        bind_item<Symbol>(result, seen, ElementType::SYMBOL);
        bind_item<Breath>(result, seen, ElementType::BREATH);
        bind_item<MeasureRepeat>(result, seen, ElementType::MEASURE_REPEAT);
        bind_item<Articulation>(result, seen, ElementType::ARTICULATION);
        bind_item<Ornament>(result, seen, ElementType::ORNAMENT);
        bind_item<Fermata>(result, seen, ElementType::FERMATA);
        bind_item<ChordLine>(result, seen, ElementType::CHORDLINE);
        bind_item<Dynamic>(result, seen, ElementType::DYNAMIC);
        bind_item<Expression>(result, seen, ElementType::EXPRESSION);
        bind_item<Beam>(result, seen, ElementType::BEAM);
        bind_item<Lyrics>(result, seen, ElementType::LYRICS);
        bind_item<FiguredBass>(result, seen, ElementType::FIGURED_BASS);
        bind_item<FiguredBassItem>(result, seen, ElementType::FIGURED_BASS_ITEM);
        bind_item<Marker>(result, seen, ElementType::MARKER);
        bind_item<Jump>(result, seen, ElementType::JUMP);
        bind_item<Fingering>(result, seen, ElementType::FINGERING);
        bind_item<Tuplet>(result, seen, ElementType::TUPLET);
        bind_item<TempoText>(result, seen, ElementType::TEMPO_TEXT);
        bind_item<StaffText>(result, seen, ElementType::STAFF_TEXT);
        bind_item<SystemText>(result, seen, ElementType::SYSTEM_TEXT);
        bind_item<StaveSharingLabel>(result, seen, ElementType::STAVE_SHARING_LABEL);
        bind_item<SoundFlag>(result, seen, ElementType::SOUND_FLAG);
        bind_item<PlayCountText>(result, seen, ElementType::PLAY_COUNT_TEXT);
        bind_item<PlayTechAnnotation>(result, seen, ElementType::PLAYTECH_ANNOTATION);
        bind_item<Capo>(result, seen, ElementType::CAPO);
        bind_item<StringTunings>(result, seen, ElementType::STRING_TUNINGS);
        bind_item<TripletFeel>(result, seen, ElementType::TRIPLET_FEEL);
        bind_item<RehearsalMark>(result, seen, ElementType::REHEARSAL_MARK);
        bind_item<InstrumentChange>(result, seen, ElementType::INSTRUMENT_CHANGE);
        bind_item<StaffTypeChange>(result, seen, ElementType::STAFFTYPE_CHANGE);
        bind_item<FretDiagram>(result, seen, ElementType::FRET_DIAGRAM);
        bind_item<Harmony>(result, seen, ElementType::HARMONY);
        bind_item<HarpPedalDiagram>(result, seen, ElementType::HARP_DIAGRAM);
        bind_item<Bend>(result, seen, ElementType::BEND);
        bind_item<TremoloBar>(result, seen, ElementType::TREMOLOBAR);
        bind_item<Volta>(result, seen, ElementType::VOLTA);
        bind_sentinel(seen, ElementType::VOLTA_SEGMENT);
        bind_item<Hairpin>(result, seen, ElementType::HAIRPIN);
        bind_sentinel(seen, ElementType::HAIRPIN_SEGMENT);
        bind_item<Ottava>(result, seen, ElementType::OTTAVA);
        bind_sentinel(seen, ElementType::OTTAVA_SEGMENT);
        bind_item<Trill>(result, seen, ElementType::TRILL);
        bind_sentinel(seen, ElementType::TRILL_SEGMENT);
        bind_item<LetRing>(result, seen, ElementType::LET_RING);
        bind_sentinel(seen, ElementType::LET_RING_SEGMENT);
        bind_item<GradualTempoChange>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE);
        bind_sentinel(seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
        bind_item<Vibrato>(result, seen, ElementType::VIBRATO);
        bind_sentinel(seen, ElementType::VIBRATO_SEGMENT);
        bind_item<PalmMute>(result, seen, ElementType::PALM_MUTE);
        bind_sentinel(seen, ElementType::PALM_MUTE_SEGMENT);
        bind_item<WhammyBar>(result, seen, ElementType::WHAMMY_BAR);
        bind_sentinel(seen, ElementType::WHAMMY_BAR_SEGMENT);
        bind_item<Rasgueado>(result, seen, ElementType::RASGUEADO);
        bind_sentinel(seen, ElementType::RASGUEADO_SEGMENT);
        bind_item<HarmonicMark>(result, seen, ElementType::HARMONIC_MARK);
        bind_sentinel(seen, ElementType::HARMONIC_MARK_SEGMENT);
        bind_item<PickScrape>(result, seen, ElementType::PICK_SCRAPE);
        bind_sentinel(seen, ElementType::PICK_SCRAPE_SEGMENT);
        bind_item<TextLine>(result, seen, ElementType::TEXTLINE);
        bind_sentinel(seen, ElementType::TEXTLINE_SEGMENT);
        bind_item<Pedal>(result, seen, ElementType::PEDAL);
        bind_sentinel(seen, ElementType::PEDAL_SEGMENT);
        bind_item<LyricsLine>(result, seen, ElementType::LYRICSLINE);
        bind_sentinel(seen, ElementType::LYRICSLINE_SEGMENT);
        bind_item<PartialLyricsLine>(result, seen, ElementType::PARTIAL_LYRICSLINE);
        bind_sentinel(seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT);
        bind_item<Glissando>(result, seen, ElementType::GLISSANDO);
        bind_sentinel(seen, ElementType::GLISSANDO_SEGMENT);
        bind_item<NoteLine>(result, seen, ElementType::NOTELINE);
        bind_sentinel(seen, ElementType::NOTELINE_SEGMENT);
        bind_item<Spacer>(result, seen, ElementType::SPACER);
        bind_item<StaffState>(result, seen, ElementType::STAFF_STATE);
        bind_item<NoteHead>(result, seen, ElementType::NOTEHEAD);
        bind_sentinel(seen, ElementType::NOTEDOT);
        bind_item<Image>(result, seen, ElementType::IMAGE);
        bind_item<Measure>(result, seen, ElementType::MEASURE);
        bind_sentinel(seen, ElementType::TAB_DURATION_SYMBOL);
        bind_item<FSymbol>(result, seen, ElementType::FSYMBOL);
        bind_item<Page>(result, seen, ElementType::PAGE);
        bind_sentinel(seen, ElementType::TEXTLINE_BASE);
        bind_sentinel(seen, ElementType::BRACKET);
        bind_item<Segment>(result, seen, ElementType::SEGMENT);
        bind_item<System>(result, seen, ElementType::SYSTEM);
        bind_item<Chord>(result, seen, ElementType::CHORD);
        bind_item<HBox>(result, seen, ElementType::HBOX);
        bind_item<VBox>(result, seen, ElementType::VBOX);
        bind_item<TBox>(result, seen, ElementType::TBOX);
        bind_item<FBox>(result, seen, ElementType::FBOX);
        bind_item<BagpipeEmbellishment>(result, seen, ElementType::BAGPIPE_EMBELLISHMENT);
        bind_item<Sticking>(result, seen, ElementType::STICKING);
        bind_sentinel(seen, ElementType::GRACE_NOTES_GROUP);
        bind_item<GuitarBend>(result, seen, ElementType::GUITAR_BEND);
        bind_sentinel(seen, ElementType::GUITAR_BEND_SEGMENT);
        bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD);
        bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD_SEGMENT);
        bind_sentinel(seen, ElementType::GUITAR_BEND_TEXT);
        bind_item<TremoloTwoChord>(result, seen, ElementType::TREMOLO_TWOCHORD);
        bind_item<TremoloSingleChord>(result, seen, ElementType::TREMOLO_SINGLECHORD);
        bind_item<TimeTickAnchor>(result, seen, ElementType::TIME_TICK_ANCHOR);
        bind_item<Parenthesis>(result, seen, ElementType::PARENTHESIS);
        bind_item<HammerOnPullOff>(result, seen, ElementType::HAMMER_ON_PULL_OFF);
        bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
        bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_TEXT);
        bind_item<Tapping>(result, seen, ElementType::TAPPING);
        bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR);
        bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR_SEGMENT);
        bind_item<TappingText>(result, seen, ElementType::TAPPING_TEXT);
        bind_sentinel(seen, ElementType::JIANPU_OCTAVE_DOT);
        bind_sentinel(seen, ElementType::JIANPU_DURATION_LINE);
        bind_item<RootItem>(result, seen, ElementType::ROOT_ITEM);
        bind_object<DummyParent>(result, seen, ElementType::DUMMY);

        for (loia::usize i = 0; i < tot_element_types; ++i) {
            if (!seen[i]) loia::consteval_fail("missing ElementType in TreeDispatch");
        }
        return result;
    }

    static const loia::Array<Entry, 256> table;
};

constinit const loia::Array<TreeDispatch::Impl::Entry, 256> TreeDispatch::Impl::table = TreeDispatch::Impl::make_table();

void TreeDispatch::scan_elements(const EngravingObject &obj, loia::FnRef<void(const EngravingItem *)> func) {
    Impl::table[static_cast<unsigned char>(obj.type())].scan_elements(obj, func);
}

void TreeDispatch::set_score(EngravingObject &obj, Score *s) { Impl::table[static_cast<unsigned char>(obj.type())].set_score(obj, s); }

void TreeDispatch::unlink_tracked(EngravingObject &obj) { Impl::table[static_cast<unsigned char>(obj.type())].unlink_tracked(obj); }

void TreeDispatch::add(EngravingItem &item, EngravingItem *e) { Impl::table[static_cast<unsigned char>(item.type())].add(item, e); }

void TreeDispatch::remove(EngravingItem &item, EngravingItem *e) { Impl::table[static_cast<unsigned char>(item.type())].remove(item, e); }

void TreeDispatch::set_track(EngravingItem &item, track_idx_t val) {
    Impl::table[static_cast<unsigned char>(item.type())].set_track(item, val);
}

void TreeDispatch::added(EngravingItem &item) { Impl::table[static_cast<unsigned char>(item.type())].added(item); }

void TreeDispatch::removed(EngravingItem &item) { Impl::table[static_cast<unsigned char>(item.type())].removed(item); }

} // namespace engrave::score
