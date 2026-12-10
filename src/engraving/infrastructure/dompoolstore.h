/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/array.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/types.h>

#include "../dom/domid.h"
#include "poollookupview.h"
#include "rtti.h"

namespace mu::engraving {

struct BSymbol;
struct Box;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct MasterScore;
struct Score;
struct SlurTie;

template <typename T, ElementType Tag, loia::usize ChunkSize, bool IsLeaf>
struct DomPoolEntry {
    using Type = T;
    static constexpr bool is_pooled = true;
    static constexpr bool is_leaf = IsLeaf;
    static constexpr ElementType type = Tag;
    static constexpr loia::usize chunk_size = ChunkSize;
};

template <typename T>
struct DomPoolTypeTag {};

template <typename Entry>
struct DomPoolEntryKey {
    static Entry entry_for(DomPoolTypeTag<typename Entry::Type>) noexcept;
};

template <typename... Entries>
struct DomPoolRegistry : DomPoolEntryKey<Entries>... {
    using DomPoolEntryKey<Entries>::entry_for...;

    static constexpr loia::usize size = sizeof...(Entries);
};

// Authoritative table of all concrete non-Score EngravingObject subclasses, in pool construction order.
// Each elaborated `struct T` also declares T, so handles to any pooled type resolve in TUs that never
// include that type's header.
// clang-format off
using PooledDomTypes = DomPoolRegistry<
    DomPoolEntry<struct BracketItem, ElementType::BRACKET_ITEM, 16, true>,
    DomPoolEntry<struct Part, ElementType::PART, 16, false>,
    DomPoolEntry<struct SharedPart, ElementType::SHARED_PART, 8, true>,
    DomPoolEntry<struct Staff, ElementType::STAFF, 16, true>,
    DomPoolEntry<struct Text, ElementType::TEXT, 16, true>,
    DomPoolEntry<struct LayoutBreak, ElementType::LAYOUT_BREAK, 16, true>,
    DomPoolEntry<struct MeasureNumber, ElementType::MEASURE_NUMBER, 16, true>,
    DomPoolEntry<struct MMRestRange, ElementType::MMREST_RANGE, 16, true>,
    DomPoolEntry<struct InstrumentName, ElementType::INSTRUMENT_NAME, 16, true>,
    DomPoolEntry<struct BarLine, ElementType::BAR_LINE, 64, true>,
    DomPoolEntry<struct SystemDivider, ElementType::SYSTEM_DIVIDER, 16, true>,
    DomPoolEntry<struct Slur, ElementType::SLUR, 64, false>,
    DomPoolEntry<struct Tie, ElementType::TIE, 64, false>,
    DomPoolEntry<struct LaissezVib, ElementType::LAISSEZ_VIB, 8, true>,
    DomPoolEntry<struct PartialTie, ElementType::PARTIAL_TIE, 8, true>,
    DomPoolEntry<struct Arpeggio, ElementType::ARPEGGIO, 16, false>,
    DomPoolEntry<struct ChordBracket, ElementType::CHORD_BRACKET, 8, true>,
    DomPoolEntry<struct Accidental, ElementType::ACCIDENTAL, 64, true>,
    DomPoolEntry<struct Note, ElementType::NOTE, 64, true>,
    DomPoolEntry<struct Clef, ElementType::CLEF, 64, true>,
    DomPoolEntry<struct KeySig, ElementType::KEYSIG, 16, true>,
    DomPoolEntry<struct Ambitus, ElementType::AMBITUS, 8, true>,
    DomPoolEntry<struct TimeSig, ElementType::TIMESIG, 16, true>,
    DomPoolEntry<struct Rest, ElementType::REST, 64, false>,
    DomPoolEntry<struct MMRest, ElementType::MMREST, 16, true>,
    DomPoolEntry<struct DeadSlapped, ElementType::DEAD_SLAPPED, 8, true>,
    DomPoolEntry<struct Symbol, ElementType::SYMBOL, 8, false>,
    DomPoolEntry<struct Breath, ElementType::BREATH, 16, true>,
    DomPoolEntry<struct MeasureRepeat, ElementType::MEASURE_REPEAT, 16, true>,
    DomPoolEntry<struct Articulation, ElementType::ARTICULATION, 64, false>,
    DomPoolEntry<struct Ornament, ElementType::ORNAMENT, 16, true>,
    DomPoolEntry<struct Fermata, ElementType::FERMATA, 16, true>,
    DomPoolEntry<struct ChordLine, ElementType::CHORDLINE, 16, true>,
    DomPoolEntry<struct Dynamic, ElementType::DYNAMIC, 64, true>,
    DomPoolEntry<struct Expression, ElementType::EXPRESSION, 16, true>,
    DomPoolEntry<struct Beam, ElementType::BEAM, 16, true>,
    DomPoolEntry<struct Lyrics, ElementType::LYRICS, 64, true>,
    DomPoolEntry<struct FiguredBass, ElementType::FIGURED_BASS, 16, true>,
    DomPoolEntry<struct FiguredBassItem, ElementType::FIGURED_BASS_ITEM, 16, true>,
    DomPoolEntry<struct Marker, ElementType::MARKER, 8, true>,
    DomPoolEntry<struct Jump, ElementType::JUMP, 8, true>,
    DomPoolEntry<struct Fingering, ElementType::FINGERING, 64, true>,
    DomPoolEntry<struct Tuplet, ElementType::TUPLET, 16, true>,
    DomPoolEntry<struct TempoText, ElementType::TEMPO_TEXT, 16, true>,
    DomPoolEntry<struct StaffText, ElementType::STAFF_TEXT, 64, true>,
    DomPoolEntry<struct SystemText, ElementType::SYSTEM_TEXT, 16, false>,
    DomPoolEntry<struct StaveSharingLabel, ElementType::STAVE_SHARING_LABEL, 8, true>,
    DomPoolEntry<struct SoundFlag, ElementType::SOUND_FLAG, 8, true>,
    DomPoolEntry<struct PlayCountText, ElementType::PLAY_COUNT_TEXT, 8, true>,
    DomPoolEntry<struct PlayTechAnnotation, ElementType::PLAYTECH_ANNOTATION, 8, true>,
    DomPoolEntry<struct Capo, ElementType::CAPO, 8, true>,
    DomPoolEntry<struct StringTunings, ElementType::STRING_TUNINGS, 8, true>,
    DomPoolEntry<struct TripletFeel, ElementType::TRIPLET_FEEL, 8, true>,
    DomPoolEntry<struct RehearsalMark, ElementType::REHEARSAL_MARK, 16, true>,
    DomPoolEntry<struct InstrumentChange, ElementType::INSTRUMENT_CHANGE, 8, true>,
    DomPoolEntry<struct StaffTypeChange, ElementType::STAFFTYPE_CHANGE, 8, true>,
    DomPoolEntry<struct FretDiagram, ElementType::FRET_DIAGRAM, 16, true>,
    DomPoolEntry<struct Harmony, ElementType::HARMONY, 64, true>,
    DomPoolEntry<struct HarpPedalDiagram, ElementType::HARP_DIAGRAM, 8, true>,
    DomPoolEntry<struct Bend, ElementType::BEND, 8, true>,
    DomPoolEntry<struct TremoloBar, ElementType::TREMOLOBAR, 8, true>,
    DomPoolEntry<struct Volta, ElementType::VOLTA, 16, true>,
    DomPoolEntry<struct Hairpin, ElementType::HAIRPIN, 64, true>,
    DomPoolEntry<struct Ottava, ElementType::OTTAVA, 16, true>,
    DomPoolEntry<struct Trill, ElementType::TRILL, 16, true>,
    DomPoolEntry<struct LetRing, ElementType::LET_RING, 8, true>,
    DomPoolEntry<struct GradualTempoChange, ElementType::GRADUAL_TEMPO_CHANGE, 8, true>,
    DomPoolEntry<struct Vibrato, ElementType::VIBRATO, 8, true>,
    DomPoolEntry<struct PalmMute, ElementType::PALM_MUTE, 8, true>,
    DomPoolEntry<struct WhammyBar, ElementType::WHAMMY_BAR, 8, true>,
    DomPoolEntry<struct Rasgueado, ElementType::RASGUEADO, 8, true>,
    DomPoolEntry<struct HarmonicMark, ElementType::HARMONIC_MARK, 8, true>,
    DomPoolEntry<struct PickScrape, ElementType::PICK_SCRAPE, 8, true>,
    DomPoolEntry<struct TextLine, ElementType::TEXTLINE, 16, true>,
    DomPoolEntry<struct Pedal, ElementType::PEDAL, 16, true>,
    DomPoolEntry<struct LyricsLine, ElementType::LYRICSLINE, 8, false>,
    DomPoolEntry<struct PartialLyricsLine, ElementType::PARTIAL_LYRICSLINE, 8, true>,
    DomPoolEntry<struct Glissando, ElementType::GLISSANDO, 16, true>,
    DomPoolEntry<struct NoteLine, ElementType::NOTELINE, 8, true>,
    DomPoolEntry<struct Spacer, ElementType::SPACER, 16, true>,
    DomPoolEntry<struct StaffState, ElementType::STAFF_STATE, 8, true>,
    DomPoolEntry<struct NoteHead, ElementType::NOTEHEAD, 8, true>,
    DomPoolEntry<struct Image, ElementType::IMAGE, 8, true>,
    DomPoolEntry<struct Measure, ElementType::MEASURE, 64, true>,
    DomPoolEntry<struct FSymbol, ElementType::FSYMBOL, 8, true>,
    DomPoolEntry<struct Page, ElementType::PAGE, 16, true>,
    DomPoolEntry<struct Segment, ElementType::SEGMENT, 64, true>,
    DomPoolEntry<struct System, ElementType::SYSTEM, 16, true>,
    DomPoolEntry<struct Chord, ElementType::CHORD, 64, true>,
    DomPoolEntry<struct HBox, ElementType::HBOX, 8, true>,
    DomPoolEntry<struct VBox, ElementType::VBOX, 8, false>,
    DomPoolEntry<struct TBox, ElementType::TBOX, 8, true>,
    DomPoolEntry<struct FBox, ElementType::FBOX, 8, true>,
    DomPoolEntry<struct BagpipeEmbellishment, ElementType::BAGPIPE_EMBELLISHMENT, 8, true>,
    DomPoolEntry<struct Sticking, ElementType::STICKING, 16, true>,
    DomPoolEntry<struct GuitarBend, ElementType::GUITAR_BEND, 8, true>,
    DomPoolEntry<struct TremoloTwoChord, ElementType::TREMOLO_TWOCHORD, 16, true>,
    DomPoolEntry<struct TremoloSingleChord, ElementType::TREMOLO_SINGLECHORD, 16, true>,
    DomPoolEntry<struct TimeTickAnchor, ElementType::TIME_TICK_ANCHOR, 16, true>,
    DomPoolEntry<struct Parenthesis, ElementType::PARENTHESIS, 16, true>,
    DomPoolEntry<struct HammerOnPullOff, ElementType::HAMMER_ON_PULL_OFF, 8, true>,
    DomPoolEntry<struct Tapping, ElementType::TAPPING, 8, true>,
    DomPoolEntry<struct TappingText, ElementType::TAPPING_TEXT, 8, true>,
    DomPoolEntry<struct RootItem, ElementType::ROOT_ITEM, 8, true>,
    DomPoolEntry<struct DummyParent, ElementType::DUMMY, 8, true>
>;
// clang-format on

template <typename T>
struct DomPoolTypeTraits {
    static constexpr bool is_pooled = false;
    static constexpr bool is_leaf = false;
    static constexpr ElementType type = ElementType::INVALID;
    static constexpr loia::usize chunk_size = 0;
};

template <typename T>
    requires requires { PooledDomTypes::entry_for(DomPoolTypeTag<T>{}); }
struct DomPoolTypeTraits<T> : decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{})){};

struct DomPoolStore;

struct DomPoolSnapshot {
    struct Data;

    DomPoolSnapshot() noexcept;
    explicit DomPoolSnapshot(loia::Box<Data> data) noexcept;
    DomPoolSnapshot(DomPoolSnapshot &&) noexcept;
    DomPoolSnapshot &operator=(DomPoolSnapshot &&) noexcept;
    ~DomPoolSnapshot() noexcept;

    DomPoolSnapshot(const DomPoolSnapshot &) = delete;
    DomPoolSnapshot &operator=(const DomPoolSnapshot &) = delete;

    inline explicit operator bool() const noexcept { return data_.has_value(); }

private:
    friend struct DomPoolStore;
    loia::Optional<loia::Box<Data>> data_;
};

struct DomPoolStore {
    struct Pools;

    explicit DomPoolStore(DomPoolKind kind = DomPoolKind::AuthoredPool);
    ~DomPoolStore() noexcept;
    DomPoolStore(const DomPoolStore &) = delete;
    DomPoolStore &operator=(const DomPoolStore &) = delete;

    inline DomPoolKind pool_kind() const noexcept { return pool_kind_; }

    inline bool is_layout_pool() const noexcept { return pool_kind_ == DomPoolKind::LayoutPool; }

    template <typename T, typename ConstructFn>
    T *alloc_with(ConstructFn &&construct_fn);

    template <typename T, typename... Args>
    T *alloc(Args &&...args);

    template <typename T>
    void destroy(T *ptr, loia::u32 slot_index) noexcept;

    template <typename T>
    T *get(DomHandle<T> h) const noexcept {
        if (h.is_null() || h.id.is_layout_pool() != is_layout_pool()) [[unlikely]]
            return nullptr;
        return get_unchecked(h);
    }

    // Caller must guarantee !h.is_null() && h.id.is_layout_pool() == is_layout_pool().
    template <typename T>
    T *get_unchecked(DomHandle<T> h) const noexcept;

    EngravingObject *get_object(DomId id) const noexcept;
    EngravingObject *get_object_unchecked(DomId id) const noexcept;
    loia::u64 total_live() const noexcept;
    void release_all_empty_chunks() noexcept;

    DomPoolSnapshot capture_snapshot() const;
    void restore_snapshot(DomPoolSnapshot &&snap);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn) const;

    // Needs T complete; resolve_dom_handle() covers handles to leaf types whose header is not included.
    template <typename T>
    T *get_concrete(DomId id) const noexcept {
        using Traits = DomPoolTypeTraits<T>;
        static_assert(Traits::is_pooled, "Type is not registered in DomPoolStore");
        if (id.is_null() || id.is_layout_pool() != is_layout_pool() || id.type() != Traits::type) [[unlikely]] {
            return nullptr;
        }
        void *raw = views_[static_cast<unsigned char>(Traits::type)].template lookup_raw_fixed<Traits::chunk_size>(id);
        return raw ? __builtin_launder(reinterpret_cast<T *>(raw)) : nullptr;
    }

    template <typename T>
    const PoolLookupView &view_for() const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return views_[static_cast<unsigned char>(DomPoolTypeTraits<T>::type)];
    }

    inline const PoolLookupView *views() const noexcept { return views_.data(); }

private:
    inline Pools &pools() noexcept { return *pools_; }

    inline const Pools &pools() const noexcept { return *pools_; }

    // 256-entry direct table eliminates bounds checks on the 8-bit DomId::type() tag;
    // unbound/sentinel slots stay zero-initialized (next_fresh == 0 -> nullptr).
    loia::Array<PoolLookupView, 256> views_{};
    loia::Box<Pools> pools_;
    DomPoolKind pool_kind_;
};

// Obj stays a template parameter so EngravingObject only has to be complete where this is instantiated.
template <typename T, typename Obj>
T *narrow_dom_object(Obj *obj) noexcept {
    if (!obj) return nullptr;
    if constexpr (loia::is_same_v<T, EngravingObject>) {
        return obj;
    } else if constexpr (loia::is_same_v<T, EngravingItem>) {
        return obj->is_engraving_item() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, DurationElement>) {
        return obj->is_duration_element() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, Box>) {
        return obj->is_box() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, BSymbol>) {
        return obj->is_b_symbol() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, SlurTie>) {
        return obj->is_slur_tie() ? static_cast<T *>(obj) : nullptr;
    } else {
        return item_cast<T *>(obj, CastMode::MAYBE_BAD);
    }
}

template <typename T>
T *DomPoolStore::get_unchecked(DomHandle<T> h) const noexcept {
    if constexpr (DomPoolTypeTraits<T>::is_leaf) {
        return get_concrete<T>(h.id);
    } else {
        return narrow_dom_object<T>(get_object_unchecked(h.id));
    }
}

// Defined in dompoolstore.cpp so that handle resolution needs neither Score nor a leaf type to be complete.
EngravingObject *resolve_dom_object(const Score *score, DomId id) noexcept;
Score *resolve_dom_score(const Score *score, DomId id) noexcept;
MasterScore *resolve_dom_master_score(const Score *score, DomId id) noexcept;

// Explicitly instantiated in dompoolstore.cpp for every leaf entry of PooledDomTypes.
template <typename T>
T *resolve_dom_leaf(const Score *score, DomId id) noexcept;

template <typename T>
T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept {
    if (!score || h.is_null()) [[unlikely]] {
        return nullptr;
    }
    if constexpr (loia::is_same_v<T, Score>) {
        return resolve_dom_score(score, h.id);
    } else if constexpr (loia::is_same_v<T, MasterScore>) {
        return resolve_dom_master_score(score, h.id);
    } else if constexpr (DomPoolTypeTraits<T>::is_leaf) {
        return resolve_dom_leaf<T>(score, h.id);
    } else {
        return narrow_dom_object<T>(resolve_dom_object(score, h.id));
    }
}

} // namespace mu::engraving
