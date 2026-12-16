/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

module;
#include <loia/macros/assert.h>

export module engrave.score.dom:infra_pool;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;

export namespace engrave::score {

// The issuer belongs to the physical store, never to a restorable image. Pages
// survive removal of chunks, including a lane created and destroyed in one edit.
struct IssuanceFloors {
    static constexpr loia::u32 page_size = 256;
    using Page = loia::Array<loia::u32, page_size>;
    loia::Vec<loia::Box<Page>> pages;

    inline loia::u32 &lane(loia::u32 index) {
        while (pages.size() <= index / page_size) pages.push_back(loia::make_box<Page>(Page{}));
        return (*pages[index / page_size])[index % page_size];
    }

    inline loia::u32 issue(loia::u32 index, loia::u32 next_hint) {
        auto &floor = lane(index);
        if (floor >= DomId::max_generation) return 0;
        floor = loia::max(floor + 1u, next_hint);
        return floor;
    }
};

enum struct UndoBackend : loia::u8 { JOURNAL, CHECKPOINT };
enum struct TxTable : loia::u8 {
    POOL_HEADER,
    POOL_SLOT,
    SCORE_SLOT,
    SCORE_SLOTS_HEADER,
    EID_POOL,
    EID_SIDE,
    EID_REVERSE,
    EID_BY_OWNER,
    EID_HEADER,
    LINK_HEADER,
    LINK_GROUP,
    SPANNER_HEADER,
    OCCURRENCE,
    FORK,
    LEAF,
    RADIX_ROOT,
    HEADER,
    STYLE,
    SHELL,
    TIMELINE,
    AUTOMATION,
    MIDI,
    COUNT
};

// Owners are stationary stores or shells pinned until the end of reclamation.
// A vector element address is never an owner. Generation belongs in the image.
struct CellKey {
    TxTable table;
    const void *owner;
    loia::u32 kind = 0;
    loia::u64 hi = 0;
    loia::u64 lo = 0;
    bool operator==(const CellKey &) const = default;
};
} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::CellKey> {
    using is_avalanching = void;

    inline u64 operator()(const engrave::score::CellKey &key) const noexcept {
        const auto tag = (static_cast<u64>(key.table) << 32) | key.kind;
        return hash_combine(hash_combine(hash_u64(tag), hash_u64(reinterpret_cast<usize>(key.owner))),
                            hash_combine(hash_u64(key.hi), hash_u64(key.lo)));
    }
};
} // namespace loia

export namespace engrave::score {
struct TransactionJournal {
    enum struct Phase : loia::u8 { IDLE, RECORDING, PREPARING, ABORTING, PUBLISHING, RECLAIMING };

    struct Stats {
        loia::usize cells = 0, ranges = 0, visits = 0, bytes = 0;
    };

    // Edits are synchronous. The store still decides which document is recording.
    static inline thread_local constinit loia::usize active_count = 0;
    Phase phase = Phase::IDLE;
    loia::Vec<loia::Pair<Score *, DomId>> added_layout;
    Stats stats;
    void (*abort_probe)(bool) noexcept = nullptr;
    loia::HashSet<Score *> changed_output;
    // Shells created during recording have no entry state to restore.
    loia::HashSet<const void *> new_shells;
#ifndef NDEBUG
    struct WriteStamp {
        loia::usize writes = 0;
        bool late = false;
    };

    loia::HashMap<CellKey, WriteStamp> stamps;
    loia::Array<loia::usize, static_cast<loia::usize>(TxTable::COUNT)> writes_by_table{};
    loia::usize splice_writes = 0;

    inline bool covered() const noexcept {
        if (splice_writes != stats.ranges) return false;
        auto remaining = writes_by_table;
        for (const auto &[key, stamp] : stamps) {
            auto &count = remaining[static_cast<loia::usize>(key.table)];
            if (count < stamp.writes || stamp.late || !contains(key)) return false;
            count -= stamp.writes;
        }
        for (auto count : remaining)
            if (count) return false;
        return true;
    }
#else
    inline bool covered() const noexcept { return true; }
#endif
    inline void observe_write([[maybe_unused]] CellKey key) {
#ifndef NDEBUG
        ++writes_by_table[static_cast<loia::usize>(key.table)];
        auto &stamp = stamps[key];
        ++stamp.writes;
        if (!contains(key)) stamp.late = true;
#endif
    }

    TransactionJournal() noexcept = default;
    TransactionJournal(const TransactionJournal &) = delete;
    TransactionJournal &operator=(const TransactionJournal &) = delete;
    ~TransactionJournal() noexcept;
    void begin();
    void abort() noexcept;
    void publish() noexcept;

    inline bool contains(CellKey key) const noexcept { return first_.contains(key); }

    template <typename I, typename... Args>
    inline void save(CellKey key, Args &&...args) {
        if (!first_.insert(key).second) return;
        make<I>(images_, loia::forward<Args>(args)...);
        ++stats.cells;
    }

    template <typename T>
    inline void field(T &value, TxTable table = TxTable::HEADER) {
        struct Before {
            T &target;
            T old;

            void restore() noexcept { target = loia::move(old); }
        };

        const CellKey key{table, &value};
        save<Before>(key, value, value);
        observe_write(key);
    }

    template <typename T>
    inline void length(loia::Vec<T> &values, TxTable table) {
        struct Length {
            loia::Vec<T> &target;
            loia::usize size;

            void restore() noexcept {
                LOIA_DEBUG_ASSERT(target.size() >= size);
                while (target.size() > size) target.pop_back();
            }
        };

        const CellKey key{table, &values, 1};
        save<Length>(key, values, values.size());
        observe_write(key);
    }

    template <typename T>
    inline void entry(loia::Vec<T> &values, loia::usize index, TxTable table) {
        struct Before {
            loia::Vec<T> &target;
            loia::usize index;
            T old;

            void restore() noexcept { target[index] = loia::move(old); }
        };

        LOIA_DEBUG_ASSERT(index < values.size());
        const CellKey key{table, &values, 2, index};
        save<Before>(key, values, index, values[index]);
        observe_write(key);
    }

    // loia's dense maps retain both buckets and value storage on erase.
    // Remove all provisional keys during retire, before reinstating old entries,
    // so neither array can exceed its pre-transaction high water during restore.
    template <typename K, typename V>
    inline void mapping(loia::HashMap<K, V> &map, CellKey key, K index) {
        struct Before {
            loia::HashMap<K, V> &target;
            K index;
            loia::Optional<V> old;

            Before(loia::HashMap<K, V> &m, K k) : target(m), index(k) {
                if (auto it = m.find(k); it != m.end()) old.emplace(it->second);
            }

            void retire() noexcept { target.erase(index); }

            void restore() noexcept {
                if (!old) return;
                LOIA_DEBUG_ASSERT(target.size() < target.capacity() && target.size() < target.values().capacity());
                target.emplace(index, loia::move(*old));
            }
        };

        save<Before>(key, map, index);
        observe_write(key);
    }

    // Locate is a stable owner + index, so growing the outer vector is safe.
    template <typename Locate>
    inline void before_splice(Locate locate, loia::usize pos, loia::usize count, loia::usize inserted) {
        auto &v = locate();
        using T = loia::remove_reference_t<decltype(v[0])>;

        struct SpliceBefore {
            Locate locate;
            loia::usize pos, inserted;
            loia::Vec<T> removed;

            void restore() noexcept {
                auto &target = locate();
                LOIA_DEBUG_ASSERT(pos + inserted <= target.size());
                if (inserted) target.erase(target.begin() + pos, target.begin() + pos + inserted);
                if (!removed.empty()) {
                    const auto tail = target.size();
                    LOIA_DEBUG_ASSERT(target.capacity() >= tail + removed.size());
                    for (auto &item : removed) target.push_back(loia::move(item));
                    loia::rotate(target.begin() + pos, target.begin() + tail, target.end());
                }
            }
        };

        LOIA_DEBUG_ASSERT(pos <= v.size() && count <= v.size() - pos);
        loia::Vec<T> removed;
        removed.reserve(count);
        for (loia::usize i = 0; i < count; ++i) removed.push_back(v[pos + i]);
        v.reserve(v.size() - count + inserted);
        make<SpliceBefore>(ranges_, locate, pos, inserted, loia::move(removed));
        ++stats.ranges;
#ifndef NDEBUG
        ++splice_writes;
#endif
    }

private:
    struct Block {
        Block *older;
        loia::usize size, used, alignment;
    };

    struct UndoNode;

    struct UndoOps {
        void (*retire)(UndoNode &) noexcept;
        void (*restore)(UndoNode &) noexcept;
        void (*finish)(UndoNode &) noexcept;
        void (*dispose)(UndoNode &) noexcept;
    };

    struct UndoNode {
        UndoNode *older;
        const UndoOps *ops;
    };

    static_assert(sizeof(UndoNode) == 2 * sizeof(void *));

    template <typename I>
    struct Saved : UndoNode {
        I image;

        static inline constexpr UndoOps operations = [] {
            UndoOps ops{};
            if constexpr (requires(I &i) { i.retire(); })
                ops.retire = [](UndoNode &node) noexcept { static_cast<Saved &>(node).image.retire(); };
            ops.restore = [](UndoNode &node) noexcept { static_cast<Saved &>(node).image.restore(); };
            if constexpr (requires(I &i) { i.finish(); })
                ops.finish = [](UndoNode &node) noexcept { static_cast<Saved &>(node).image.finish(); };
            if constexpr (!__is_trivially_destructible(I))
                ops.dispose = [](UndoNode &node) noexcept { loia::destroy_at(static_cast<Saved *>(&node)); };
            return ops;
        }();

        template <typename... Args>
        explicit Saved(UndoNode *prev, Args &&...args) : UndoNode{prev, &operations}, image{loia::forward<Args>(args)...} {
            static_assert(noexcept(image.restore()) && __is_nothrow_destructible(I));
        }
    };

    template <typename I, typename... Args>
    inline void make(UndoNode *&head, Args &&...args) {
        using Node = Saved<I>;
        auto *storage = static_cast<Node *>(allocate(sizeof(Node), alignof(Node)));
        head = loia::construct_at(storage, head, loia::forward<Args>(args)...);
    }

    void *allocate(loia::usize bytes, loia::usize alignment);
    void reclaim(bool retain = true) noexcept;
    loia::HashSet<CellKey> first_;
    UndoNode *images_ = nullptr;
    UndoNode *ranges_ = nullptr;
    Block *blocks_ = nullptr;
};

// Compact 16-byte type-erased lookup descriptor into a TypedDomPool<T, ChunkSize>.
// Kept synchronized in DomPoolStore::views_[] so hot DOM handle resolution inlines
// without pulling in all 105 concrete DOM headers or doing indirect function calls.
struct alignas(16) PoolLookupView {
    const void *chunks = nullptr;       // Points to TypedDomPool::chunks_.data() (array of Chunk*)
    loia::u32 next_fresh = 0;           // Upper bound on allocated slot indices
    loia::u16 slot_stride = 0;          // sizeof(TypedDomPool::SlotStorage)
    loia::u8 storage_offset_qwords = 0; // offsetof(Chunk, storage) >> 3
    loia::u8 chunk_shift = 0;           // log2(ChunkSize) in [3..6]

    inline void *lookup_raw(DomId id) const noexcept {
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        const loia::u8 shift = chunk_shift;
        loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx >> shift) * sizeof(void *),
                       sizeof(chunk));
        const loia::u32 local = idx & ((loia::u32{1} << shift) - 1u);
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + static_cast<loia::usize>(local) * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) +
                                static_cast<loia::usize>(local) * static_cast<loia::usize>(slot_stride);
        return chunk + off;
    }

    template <loia::usize ChunkSize>
    void *lookup_raw_fixed(DomId id) const noexcept {
        static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                      "PoolLookupView ChunkSize must be a power of 2 in [8, 64]");
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        constexpr loia::usize mask = ChunkSize - 1u;
        loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx / ChunkSize) * sizeof(void *),
                       sizeof(chunk));
        const loia::usize local = idx & mask;
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + local * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) + local * static_cast<loia::usize>(slot_stride);
        return chunk + off;
    }
};

static_assert(sizeof(PoolLookupView) == 16 && alignof(PoolLookupView) == 16);

} // namespace engrave::score

export namespace engrave::score {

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
    TransactionJournal *recorder = nullptr;
#ifndef NDEBUG
    void inspect_slots(loia::Vec<loia::u64> &state) const;
#endif
    void before_write(DomId id) noexcept;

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

    // Test observer for unrelated owner discovery, distinct from ordered snapshot copies.
    loia::usize *live_scan_counter = nullptr;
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

} // namespace engrave::score

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ENGRAVE_DOM_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif

export namespace engrave::score {

template <typename T, typename Enable = void>
struct DomPoolSnapshotTraits {
    static T *copy_construct(void *mem, const T &src) { return loia::construct_at(reinterpret_cast<T *>(mem), src); }

    static void before_destroy(T &obj) noexcept {
        if constexpr (requires { obj.clear_dom_links_for_rollback(); }) {
            obj.clear_dom_links_for_rollback();
        }
    }
};

template <typename T>
struct TxTraits {
    struct Image {
        alignas(T) loia::u8 storage[sizeof(T)];

        explicit Image(const T &source) { DomPoolSnapshotTraits<T>::copy_construct(storage, source); }

        Image(const Image &) = delete;
        Image &operator=(const Image &) = delete;

        ~Image() noexcept { TxTraits::retire_inert(*get()); }

        inline T *get() noexcept { return __builtin_launder(reinterpret_cast<T *>(storage)); }
    };

    static inline Image capture(const T &source) { return Image(source); }

    static inline void retire_inert(T &object) noexcept {
        static_assert(__is_nothrow_destructible(T));
        DomPoolSnapshotTraits<T>::before_destroy(object);
        loia::destroy_at(&object);
    }

    static inline void restore_at(void *mem, Image &&image) noexcept {
        static_assert(noexcept(::new (mem) T(loia::move(*image.get()))));
        ::new (mem) T(loia::move(*image.get()));
        if constexpr (requires { image.get()->release_moved_image(); }) image.get()->release_moved_image();
    }

    static inline void finish_local(T &obj) noexcept {
        if constexpr (requires { obj.rebind_after_restore(); }) obj.rebind_after_restore();
        if constexpr (requires { obj.rebind_jump_points_after_restore(); }) obj.rebind_jump_points_after_restore();
        if constexpr (requires { obj.rebind_realized_harmony_after_restore(); }) obj.rebind_realized_harmony_after_restore();
        if constexpr (requires { obj.rebind_store_item_after_restore(); }) obj.rebind_store_item_after_restore();
    }
};

template <typename T, loia::usize ChunkSize>
struct TypedDomPool {
    static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                  "TypedDomPool ChunkSize must be a power of 2 in [8, 64]");

    explicit TypedDomPool(ElementType type_tag = ElementType::INVALID, bool layout_pool = false) noexcept
        : type_tag_(type_tag), layout_pool_(layout_pool) {}

    TypedDomPool(const TypedDomPool &) = delete;
    TypedDomPool &operator=(const TypedDomPool &) = delete;

    ~TypedDomPool() noexcept {
        LOIA_DEBUG_ASSERT(live_count_ == 0 && in_flight_count_ == 0);
        if (lookup_view_) {
            lookup_view_->chunks = nullptr;
            lookup_view_->next_fresh = 0;
        }
        for (Chunk *chunk : chunks_) {
            LOIA_DEBUG_ASSERT((chunk->live_mask & ~chunk->destroying_mask) == 0);
            LOIA_DEBUG_ASSERT(chunk->live_mask == 0 && chunk->destroying_mask == 0);
            free_chunk(chunk);
        }
    }

    // Bind once at store construction. All concrete pools share one recorder.
    inline void bind_recorder(TransactionJournal **active) noexcept {
        active_ = active;
        record_ = [](TypedDomPool &pool, TransactionJournal &tx, loia::u32 index) noexcept { pool.before_slot(tx, index); };
    }

    void bind_lookup_view(PoolLookupView *view) noexcept {
        lookup_view_ = view;
        if (!lookup_view_) return;
        static_assert(__builtin_offsetof(Chunk, live_mask) == 0, "PoolLookupView assumes Chunk::live_mask at offset 0");
        static_assert(__builtin_offsetof(Chunk, gen) == 16, "PoolLookupView assumes Chunk::gen at offset 16");
        static_assert(__builtin_offsetof(Chunk, storage) % 8 == 0, "PoolLookupView assumes Chunk::storage is 8-byte aligned");
        static_assert((__builtin_offsetof(Chunk, storage) >> 3) <= 255, "Chunk::storage offset exceeds PoolLookupView range");
        static_assert(sizeof(SlotStorage) <= 65535, "SlotStorage size exceeds PoolLookupView slot_stride range");
        lookup_view_->slot_stride = static_cast<loia::u16>(sizeof(SlotStorage));
        lookup_view_->storage_offset_qwords = static_cast<loia::u8>(__builtin_offsetof(Chunk, storage) >> 3);
        lookup_view_->chunk_shift = static_cast<loia::u8>(ctz64(ChunkSize));
        sync_lookup_view();
    }

    template <typename ConstructFn>
    loia::Pair<DomId, T *> emplace_with(ConstructFn &&construct_fn) {
        const loia::u32 slot = acquire_slot();
        auto &chunk = *chunks_[slot / ChunkSize];
        const loia::usize local = slot % ChunkSize;
        auto &storage = chunk.storage[local];
        unpoison(&storage, sizeof(storage));
        const InFlightGuard in_flight{in_flight_count_};

        struct ConstructGuard {
            TypedDomPool &pool;
            Chunk &chunk;
            loia::usize local;
            loia::u32 slot;
            SlotStorage &storage;
            bool constructed = false;

            ~ConstructGuard() noexcept {
                if (!constructed) {
                    chunk.live_mask &= ~bit(local);
                    --pool.live_count_;
                    poison(&storage, sizeof(storage));
                    if (pool.bump_gen(chunk, local)) {
                        pool.free_slot(chunk, local, slot);
                    }
                }
            }
        } guard{*this, chunk, local, slot, storage};

        // Mark slot live before running T's constructor so children constructed inside
        // T's ctor/copy-ctor can resolve parent_ == T's DomHandle immediately.
        chunk.live_mask |= bit(local);
        ++live_count_;

        const DomId pre_id =
            type_tag_ != ElementType::INVALID ? DomId::make(slot + 1u, chunk.gen[local], type_tag_, layout_pool_) : DomId{};
        T *ptr = [&]() {
            if constexpr (requires { construct_fn(static_cast<void *>(storage.bytes), pre_id); }) {
                return construct_fn(static_cast<void *>(storage.bytes), pre_id);
            } else {
                return construct_fn(static_cast<void *>(storage.bytes));
            }
        }();
        LOIA_DEBUG_ASSERT(ptr == reinterpret_cast<T *>(storage.bytes));
        guard.constructed = true;

        ElementType tag = type_tag_;
        if constexpr (requires(const T &obj) { obj.type(); }) {
            if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                tag = ptr->type();
                LOIA_DEBUG_ASSERT(type_tag_ == ElementType::INVALID || tag == type_tag_);
            }
        }
        const DomId id = DomId::make(slot + 1u, chunk.gen[local], tag, layout_pool_);
        return {id, ptr};
    }

    template <typename... Args>
    loia::Pair<DomId, T *> emplace(Args &&...args) {
        return emplace_with([&](void *mem) { return loia::construct_at(reinterpret_cast<T *>(mem), loia::forward<Args>(args)...); });
    }

    T *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() != layout_pool_) return nullptr;
        if (type_tag_ != ElementType::INVALID && id.type() != type_tag_) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= next_fresh_) return nullptr;
        auto &chunk = *chunks_[idx / ChunkSize];
        const loia::usize local = idx % ChunkSize;
        if ((chunk.live_mask & bit(local)) == 0) return nullptr;
        if (chunk.gen[local] != id.generation()) return nullptr;
        return payload(chunk, local);
    }

    void destroy(T *ptr, loia::u32 slot_index) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        before_pool();
        record_slot(slot_index);
        auto &chunk = *chunks_[slot_index / ChunkSize];
        const loia::usize local = slot_index % ChunkSize;
        LOIA_DEBUG_ASSERT((chunk.live_mask & bit(local)) != 0);
        LOIA_DEBUG_ASSERT((chunk.destroying_mask & bit(local)) == 0);
        LOIA_DEBUG_ASSERT(ptr == payload(chunk, local));

        // Keep live_mask set while ~T() runs so children tearing down inside ~T()
        // still resolve parent() while the parent's base subobject is alive.
        chunk.destroying_mask |= bit(local);
        ++in_flight_count_;
        loia::destroy_at(ptr);
        LOIA_DEBUG_ASSERT(in_flight_count_ > 0);
        --in_flight_count_;
        chunk.destroying_mask &= ~bit(local);
        chunk.live_mask &= ~bit(local);
        --live_count_;
        poison(&chunk.storage[local], sizeof(SlotStorage));

        // Saturate at 24-bit max generation: once reached, never recycle this slot.
        // Publish to the free list only after ~T() returns (a dtor may re-enter this pool).
        if (bump_gen(chunk, local)) {
            free_slot(chunk, local, slot_index);
        }
    }

    // Callback may mutate payloads, not pool membership.
    template <typename Fn>
    void for_each_live(Fn &&fn) {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            auto &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    template <typename Fn>
    void for_each_live(Fn &&fn) const {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const auto &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                const T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    bool release_all_chunks() noexcept {
        if (!empty() || in_flight_count_ != 0 || (active_ && *active_)) return false;
        if (!chunks_.empty()) {
            for (Chunk *chunk : chunks_) {
                free_chunk(chunk);
            }
            chunks_.clear();
            next_fresh_ = 0;
            free_head_ = invalid_slot;
            min_gen_ = (max_gen_ < DomId::max_generation) ? (max_gen_ + 1u) : DomId::max_generation;
            max_gen_ = min_gen_;
            sync_lookup_view();
        }
        return true;
    }

    loia::u32 live_count() const noexcept { return live_count_; }

    bool empty() const noexcept { return live_count_ == 0; }

    loia::usize chunk_count() const noexcept { return chunks_.size(); }

    struct ChunkMeta {
        loia::u64 live_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
    };

    // Match ASan's 8-byte shadow granularity so adjacent slots poison independently.
    static constexpr loia::usize slot_align = alignof(T) > 8 ? alignof(T) : 8;
    static constexpr loia::usize slot_size = (sizeof(T) + 7u) & ~loia::usize{7u};

    struct alignas(slot_align) SlotCopy {
        loia::u32 slot_idx = 0;
        alignas(slot_align) loia::u8 storage[slot_size];
    };

    struct PoolSnapshot {
        PoolSnapshot() noexcept = default;
        PoolSnapshot(const PoolSnapshot &) = delete;
        PoolSnapshot &operator=(const PoolSnapshot &) = delete;

        PoolSnapshot(PoolSnapshot &&other) noexcept
            : chunks(loia::move(other.chunks)), entries(loia::exchange(other.entries, nullptr)),
              capacity(loia::exchange(other.capacity, 0)), constructed(loia::exchange(other.constructed, 0)),
              live_count(loia::exchange(other.live_count, 0)), next_fresh(loia::exchange(other.next_fresh, 0)),
              free_head(loia::exchange(other.free_head, invalid_slot)), min_gen(loia::exchange(other.min_gen, 1u)),
              max_gen(loia::exchange(other.max_gen, 1u)) {}

        PoolSnapshot &operator=(PoolSnapshot &&other) noexcept {
            if (this == &other) return *this;
            reset();
            chunks = loia::move(other.chunks);
            entries = loia::exchange(other.entries, nullptr);
            capacity = loia::exchange(other.capacity, 0);
            constructed = loia::exchange(other.constructed, 0);
            live_count = loia::exchange(other.live_count, 0);
            next_fresh = loia::exchange(other.next_fresh, 0);
            free_head = loia::exchange(other.free_head, invalid_slot);
            min_gen = loia::exchange(other.min_gen, 1u);
            max_gen = loia::exchange(other.max_gen, 1u);
            return *this;
        }

        ~PoolSnapshot() noexcept { reset(); }

        void reset() noexcept {
            if (entries) {
                for (loia::usize i = 0; i < constructed; ++i) {
                    T *ptr = entry_ptr(i);
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                }
                loia::free_bytes(entries, capacity * sizeof(SlotCopy), alignof(SlotCopy));
                entries = nullptr;
                capacity = 0;
                constructed = 0;
            }
            chunks.clear();
            live_count = 0;
            next_fresh = 0;
            free_head = invalid_slot;
            min_gen = 1u;
            max_gen = 1u;
        }

        T *entry_ptr(loia::usize i) noexcept { return __builtin_launder(reinterpret_cast<T *>(entries[i].storage)); }

        const T *entry_ptr(loia::usize i) const noexcept { return __builtin_launder(reinterpret_cast<const T *>(entries[i].storage)); }

        loia::Vec<ChunkMeta> chunks;
        SlotCopy *entries = nullptr;
        loia::usize capacity = 0;
        loia::usize constructed = 0;
        loia::u32 live_count = 0;
        loia::u32 next_fresh = 0;
        loia::u32 free_head = invalid_slot;
        loia::u32 min_gen = 1u;
        loia::u32 max_gen = 1u;
    };

    PoolSnapshot capture_snapshot() const {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);
        PoolSnapshot snap;
        snap.live_count = live_count_;
        snap.next_fresh = next_fresh_;
        snap.free_head = free_head_;
        snap.min_gen = min_gen_;
        snap.max_gen = max_gen_;

        snap.chunks.reserve(chunks_.size());
        for (const auto &chunk_box : chunks_) {
            const Chunk &chunk = *chunk_box;
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            ChunkMeta meta{};
            meta.live_mask = chunk.live_mask;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                meta.gen[i] = chunk.gen[i];
                meta.next_free[i] = chunk.next_free[i];
            }
            snap.chunks.push_back(meta);
        }

        if (live_count_ == 0) {
            return snap;
        }

        snap.entries = static_cast<SlotCopy *>(loia::alloc_bytes(live_count_ * sizeof(SlotCopy), alignof(SlotCopy)));
        if (!snap.entries) {
            loia::oom_abort();
        }
        snap.capacity = live_count_;

        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const Chunk &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                SlotCopy &dst = snap.entries[snap.constructed];
                dst.slot_idx = static_cast<loia::u32>(c * ChunkSize + local);
                DomPoolSnapshotTraits<T>::copy_construct(dst.storage, *payload(chunk, local));
                ++snap.constructed;
            }
        }
        LOIA_DEBUG_ASSERT(snap.constructed == live_count_);
        return snap;
    }

    void restore_snapshot(PoolSnapshot &&snap, bool defer_finalization = false) {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);

        // Advance the pool incarnation before any storage can be reused.
        if (max_gen_ < DomId::max_generation) ++max_gen_;
        min_gen_ = max_gen_;

        // Tear down any chunks added beyond the snapshot's chunk count.
        for (loia::usize c = snap.chunks.size(); c < chunks_.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                bump_gen(chunk, local);
            }
            LOIA_DEBUG_ASSERT(chunk.live_mask == 0);
        }
        while (chunks_.size() > snap.chunks.size()) {
            free_chunk(chunks_.back());
            chunks_.pop_back();
        }
        if (next_fresh_ > chunks_.size() * ChunkSize) {
            next_fresh_ = static_cast<loia::u32>(chunks_.size() * ChunkSize);
        }
        sync_lookup_view();
        if (max_gen_ > min_gen_) {
            min_gen_ = max_gen_;
        }
        const loia::u32 init_chunk_gen = (min_gen_ > snap.min_gen) ? min_gen_ : snap.min_gen;
        if (chunks_.size() < snap.chunks.size()) {
            chunks_.reserve(snap.chunks.size());
            sync_lookup_view();
            while (chunks_.size() < snap.chunks.size()) {
                chunks_.push_back(alloc_chunk(init_chunk_gen));
            }
            sync_lookup_view();
        }

        loia::usize snap_cursor = 0;
        for (loia::usize c = 0; c < snap.chunks.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            const ChunkMeta &meta = snap.chunks[c];
            const loia::u64 cur_mask = chunk.live_mask;
            const loia::u64 snap_mask = meta.live_mask;

            // Case B: live now, dead in snapshot.
            for (loia::u64 dead = cur_mask & ~snap_mask; dead != 0; dead &= dead - 1) {
                const loia::usize local = ctz64(dead);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                poison(&chunk.storage[local], sizeof(SlotStorage));
                bump_gen(chunk, local);
            }

            // Cases C (live -> live) and D (dead -> live). Case A (dead -> dead) remains poisoned.
            for (loia::u64 live = snap_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                LOIA_DEBUG_ASSERT(snap_cursor < snap.constructed);
                LOIA_DEBUG_ASSERT(snap.entries[snap_cursor].slot_idx == static_cast<loia::u32>(c * ChunkSize + local));
                if ((cur_mask & bit(local)) != 0) {
                    T *ptr = payload(chunk, local);
                    chunk.live_mask &= ~bit(local);
                    --live_count_;
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                } else {
                    unpoison(&chunk.storage[local], sizeof(SlotStorage));
                }

                struct RestoreSlotGuard {
                    SlotStorage &storage;
                    bool constructed = false;

                    ~RestoreSlotGuard() noexcept {
                        if (!constructed) {
                            poison(&storage, sizeof(SlotStorage));
                        }
                    }
                } slot_guard{chunk.storage[local]};

                DomPoolSnapshotTraits<T>::copy_construct(chunk.storage[local].bytes, *snap.entry_ptr(snap_cursor));
                slot_guard.constructed = true;
                chunk.live_mask |= bit(local);
                ++live_count_;
                ++snap_cursor;
            }

            LOIA_DEBUG_ASSERT(chunk.live_mask == snap_mask);
            chunk.destroying_mask = 0;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                if ((snap_mask & bit(i)) != 0) {
                    chunk.gen[i] = meta.gen[i];
                } else if (meta.gen[i] > chunk.gen[i]) {
                    chunk.gen[i] = meta.gen[i];
                }
                if (chunk.gen[i] > max_gen_) {
                    max_gen_ = chunk.gen[i];
                }
                chunk.next_free[i] = meta.next_free[i];
            }
        }
        LOIA_DEBUG_ASSERT(snap_cursor == snap.constructed);
        LOIA_DEBUG_ASSERT(live_count_ == snap.live_count);

        next_fresh_ = snap.next_fresh;
        free_head_ = snap.free_head;
        sync_lookup_view();
        if (snap.min_gen > min_gen_) {
            min_gen_ = snap.min_gen;
        }
        if (snap.max_gen > max_gen_) {
            max_gen_ = snap.max_gen;
        }
        if (min_gen_ > max_gen_) {
            max_gen_ = min_gen_;
        }

        if (!defer_finalization) finalize_snapshot(snap);
    }

    void finalize_snapshot(PoolSnapshot &snap) {
        // Visit only restored slots, after all owners have their final addresses.
        if constexpr (
            requires(T &v) { v.rebind_after_restore(); } || requires(T &v) { v.rebind_jump_points_after_restore(); } ||
            requires(T &v) { v.rebind_realized_harmony_after_restore(); } || requires(T &v) { v.rebind_store_item_after_restore(); }) {
            for (loia::usize i = 0; i < snap.constructed; ++i) {
                const auto idx = snap.entries[i].slot_idx;
                auto *obj = payload(*chunks_[idx / ChunkSize], idx % ChunkSize);
                if constexpr (requires { obj->rebind_after_restore(); }) obj->rebind_after_restore();
                if constexpr (requires { obj->rebind_jump_points_after_restore(); }) obj->rebind_jump_points_after_restore();
                if constexpr (requires { obj->rebind_realized_harmony_after_restore(); }) obj->rebind_realized_harmony_after_restore();
                if constexpr (requires { obj->rebind_store_item_after_restore(); }) obj->rebind_store_item_after_restore();
            }
        }
        snap.reset();
    }

    void set_generation_for_test(loia::u32 slot_index, loia::u32 gen) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        LOIA_DEBUG_ASSERT(gen >= 1u && gen <= DomId::max_generation);
        chunks_[slot_index / ChunkSize]->gen[slot_index % ChunkSize] = gen;
        floors_.lane(slot_index) = loia::max(floors_.lane(slot_index), gen);
        if (gen > max_gen_) {
            max_gen_ = gen;
        }
    }

private:
    friend struct DomPoolStore;
    TransactionJournal **active_ = nullptr;
    void (*record_)(TypedDomPool &, TransactionJournal &, loia::u32) noexcept = nullptr;

    inline void record_slot(loia::u32 index) noexcept {
        if (active_ && *active_) [[unlikely]] {
            record_(*this, **active_, index);
#ifndef NDEBUG
            const auto kind = static_cast<loia::u32>(type_tag_);
            (*active_)->observe_write({TxTable::POOL_SLOT, this, kind, index});
#endif
        }
    }

    struct PoolBefore {
        TypedDomPool &pool;
        loia::u32 free_head, next_fresh, live_count;
        loia::usize chunks;

        void restore() noexcept {
            LOIA_DEBUG_ASSERT(!pool.in_flight_count_);
            while (pool.chunks_.size() > chunks) {
                free_chunk(pool.chunks_.back());
                pool.chunks_.pop_back();
            }
            pool.free_head_ = free_head;
            pool.next_fresh_ = next_fresh;
            pool.live_count_ = live_count;
            pool.sync_lookup_view();
        }
    };

    struct SlotBefore {
        TypedDomPool &pool;
        loia::u32 index, generation = 0, next_free = invalid_slot;
        bool present = false;
        using Traits = TxTraits<T>;
        loia::Optional<typename Traits::Image> image;

        SlotBefore(TypedDomPool &p, loia::u32 i) : pool(p), index(i) {
            if (i / ChunkSize >= pool.chunks_.size()) return;
            auto &chunk = *pool.chunks_[i / ChunkSize];
            const auto local = i % ChunkSize;
            present = true;
            generation = chunk.gen[local];
            next_free = chunk.next_free[local];
            if (chunk.live_mask & bit(local)) image.emplace(*payload(chunk, local));
        }

        void retire() noexcept {
            LOIA_DEBUG_ASSERT(!pool.in_flight_count_);
            auto &chunk = *pool.chunks_[index / ChunkSize];
            const auto local = index % ChunkSize;
            if (chunk.live_mask & bit(local)) {
                Traits::retire_inert(*payload(chunk, local));
                chunk.live_mask &= ~bit(local);
                poison(&chunk.storage[local], sizeof(SlotStorage));
            }
        }

        void restore() noexcept {
            if (!present) return;
            auto &chunk = *pool.chunks_[index / ChunkSize];
            const auto local = index % ChunkSize;
            chunk.gen[local] = generation;
            chunk.next_free[local] = next_free;
            if (image) {
                unpoison(&chunk.storage[local], sizeof(SlotStorage));
                Traits::restore_at(chunk.storage[local].bytes, loia::move(*image));
                chunk.live_mask |= bit(local);
            }
        }

        void finish() noexcept {
            if (image) Traits::finish_local(*payload(*pool.chunks_[index / ChunkSize], index % ChunkSize));
        }
    };

    inline void before_pool() {
        if (active_ && *active_) [[unlikely]] {
            const CellKey key{TxTable::POOL_HEADER, this, static_cast<loia::u32>(type_tag_)};
            (*active_)->save<PoolBefore>(key, *this, free_head_, next_fresh_, live_count_, chunks_.size());
            (*active_)->observe_write(key);
        }
    }

    void before_slot(TransactionJournal &tx, loia::u32 index) {
        const auto kind = static_cast<loia::u32>(type_tag_);
        tx.save<SlotBefore>({TxTable::POOL_SLOT, this, kind, index}, *this, index);
    }

    struct InFlightGuard {
        loia::u32 &count;

        explicit InFlightGuard(loia::u32 &c) noexcept : count(c) { ++count; }

        ~InFlightGuard() noexcept { --count; }
    };

    struct alignas(slot_align) SlotStorage {
        loia::u8 bytes[slot_size];
    };

    struct Chunk {
        explicit Chunk(loia::u32 initial_gen) noexcept {
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                gen[i] = initial_gen;
                next_free[i] = invalid_slot;
            }
        }

        loia::u64 live_mask = 0;
        loia::u64 destroying_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
        SlotStorage storage[ChunkSize];
    };

    static constexpr loia::u32 invalid_slot = ~loia::u32{0};

    static constexpr loia::usize ctz64(loia::u64 mask) noexcept {
        return static_cast<loia::usize>(__builtin_ctzll(static_cast<unsigned long long>(mask)));
    }

    static constexpr loia::u64 bit(loia::usize local) noexcept { return loia::u64{1} << local; }

    static T *payload(Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(reinterpret_cast<T *>(chunk.storage[local].bytes));
    }

    static const T *payload(const Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(reinterpret_cast<const T *>(chunk.storage[local].bytes));
    }

    static void poison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_poison_memory_region(address, size);
#endif
    }

    static void unpoison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_unpoison_memory_region(address, size);
#endif
    }

    // The issuance floor survives rollback. A restored live item keeps its original
    // handle, but a subsequent reuse must skip every provisional generation.
    loia::u32 acquire_slot() {
        for (;;) {
            const auto slot = take_slot();
            auto &gen = chunks_[slot / ChunkSize]->gen[slot % ChunkSize];
            const auto issued = floors_.issue(slot, loia::max(gen, min_gen_));
            if (!issued) continue;
            gen = issued;
            max_gen_ = loia::max(max_gen_, gen);
            return slot;
        }
    }

    loia::u32 take_slot() {
        before_pool();
        record_slot(free_head_ == invalid_slot ? next_fresh_ : free_head_);
        if (free_head_ != invalid_slot) {
            const loia::u32 slot = free_head_;
            free_head_ = chunks_[slot / ChunkSize]->next_free[slot % ChunkSize];
            return slot;
        }
        if (next_fresh_ >= DomId::slot_mask) {
            loia::panic("typed dom pool slot limit");
        }
        if (next_fresh_ / ChunkSize == chunks_.size()) {
            Chunk *raw_chunk = alloc_chunk(min_gen_);
            if (!chunks_.try_reserve(chunks_.size() + 1u)) {
                free_chunk(raw_chunk);
                loia::oom_abort();
            }
            chunks_.push_back(raw_chunk);
        }
        const loia::u32 slot = next_fresh_++;
        sync_lookup_view();
        return slot;
    }

    bool bump_gen(Chunk &chunk, loia::usize local) noexcept {
        if (chunk.gen[local] >= DomId::max_generation) {
            return false;
        }
        ++chunk.gen[local];
        if (chunk.gen[local] > max_gen_) {
            max_gen_ = chunk.gen[local];
        }
        return true;
    }

    void free_slot(Chunk &chunk, loia::usize local, loia::u32 slot) noexcept {
        chunk.next_free[local] = free_head_;
        free_head_ = slot;
    }

    static Chunk *alloc_chunk(loia::u32 initial_gen) {
        auto *mem = static_cast<Chunk *>(loia::alloc_bytes(sizeof(Chunk), alignof(Chunk)));
        if (!mem) {
            loia::oom_abort();
        }
        Chunk *chunk = loia::construct_at(mem, initial_gen);
        poison(chunk->storage, sizeof(chunk->storage));
        return chunk;
    }

    static void free_chunk(Chunk *chunk) noexcept {
        unpoison(chunk->storage, sizeof(chunk->storage));
        loia::destroy_at(chunk);
        loia::free_bytes(chunk, sizeof(Chunk), alignof(Chunk));
    }

    void sync_lookup_view() noexcept {
        if (lookup_view_) {
            lookup_view_->chunks = chunks_.data();
            lookup_view_->next_fresh = next_fresh_;
        }
    }

    loia::Vec<Chunk *> chunks_;
    PoolLookupView *lookup_view_ = nullptr;
    loia::u32 live_count_ = 0;
    loia::u32 in_flight_count_ = 0;
    loia::u32 next_fresh_ = 0;
    loia::u32 free_head_ = invalid_slot;
    loia::u32 min_gen_ = 1u;
    loia::u32 max_gen_ = 1u;
    // Never included in a snapshot or a transaction.
    IssuanceFloors floors_;
    ElementType type_tag_ = ElementType::INVALID;
    bool layout_pool_ = false;
};

} // namespace engrave::score

#undef ENGRAVE_DOM_POOL_ASAN

export namespace engrave::score {

// EIDs in the input that could not be used as they were: the text was not a valid
// id, or another element already had it. The reader repairs both, so these count
// load-time repairs, not a live inconsistency.
struct EIDRepairCount {
    loia::usize malformed = 0;
    loia::usize duplicate = 0;

    inline bool any() const { return malformed > 0 || duplicate > 0; }
};

struct IdPlacement {
    int score = -1;
    int tick = -1;
    int track = -1;

    friend constexpr auto operator<=>(const IdPlacement &, const IdPlacement &) noexcept = default;
};

struct TouchedSlot {
    DomId id;
    EID eid;
    IdPlacement placement;
    bool published;
};

struct EIDRegister {
    explicit EIDRegister(const DomPoolStore *dom_pool = nullptr);

    inline loia::u64 document_id() const noexcept { return document_; }

    inline loia::u64 max_sequential_val() const noexcept { return max_sequential_val_; }

    // The differential tests replay the same stream for legacy carrier IDs.
    static inline thread_local loia::Xoshiro256 *test_id_stream = nullptr;
    EID new_eid(bool sequential = true);
    EID new_eid_for_item(EngravingObject *item);
    // False, and neither identity touched, when the EID already belongs to another
    // element; the caller gives the element a fresh EID instead.
    bool register_item_eid(const EID &eid, EngravingObject *item);
    // Validate and resolve an authored child carrier EID without enrolling a DOM object.
    EID resolve_carrier_eid(const EID &eid);
    void remove_item(const EngravingObject *item);
    void on_item_destroyed(const EngravingObject *item);
    void reset_slot(DomId id);

    inline void note_malformed_eid() {
        before_header();
        ++repairs_.malformed;
        bump_revision();
    }

    EIDRepairCount repairs() const;

    EngravingObject *item_from_eid(const EID &eid) const;
    SourceHandle handle_from_eid(const EID &eid) const;
    EID eid_from_item(const EngravingObject *item) const;
    SourceHandle handle_of(const EngravingObject *item) const;
    EngravingObject *item_from_handle(SourceHandle handle) const;
    EngravingObject *live_item(SourceHandle handle) const;
    bool published(SourceHandle handle) const;

    SourceHandle enroll(EngravingObject &item);
    void set_live(EngravingObject &item, bool live);
    void publish(EngravingObject &item, bool published = true);
    void touch(const EngravingObject &item);
    void touch_destroying(const EngravingItem &item);

    inline bool tracking_ids() const { return tracking_; }

    inline void begin_id_diff() {
        touched_.clear();
        touched_ids_.clear();
        tracking_ = true;
    }

    inline void end_id_diff() {
        tracking_ = false;
        touched_.clear();
        touched_ids_.clear();
    }

    inline loia::Span<const TouchedSlot> touched_slots() const { return touched_; }

    TouchedSlot id_state(DomId id, bool destroying = false) const;

    inline bool membership_ready() const { return membership_ready_; }

    inline void begin_membership() {
        before_header();
        membership_ready_ = true;
        bump_revision();
    }

    // Changes whenever checkpointed state changes; id-diff tracking is not part of it.
    inline loia::u64 revision() const noexcept { return revision_; }

    // Every pair in the register, for the id bijection checks of the tests.
    loia::Vec<loia::Pair<EID, const EngravingObject *>> entries() const;
    loia::usize size() const;

private:
    friend struct CheckpointAccess;
    EIDRegister(const EIDRegister &) = delete;
    EIDRegister &operator=(const EIDRegister &) = delete;

    static constexpr loia::u8 flag_live = 1u << 0;
    static constexpr loia::u8 flag_published = 1u << 1;

    struct PoolSlotMeta {
        EID eid = EID::invalid();
        loia::u32 generation = 0; // 0 = unenrolled; matches DomId::generation() when enrolled
        loia::u8 flags = 0;
    };

    struct SideSlot {
        EngravingObject *item = nullptr;
        EID eid = EID::invalid();
        loia::u32 generation = 1;
        loia::u32 next_free = 0;
        loia::u8 flags = 0;
    };

    static constexpr bool is_side_id(DomId id) noexcept {
        const ElementType t = id.type();
        return t == ElementType::SCORE || t == ElementType::INVALID;
    }

    inline TransactionJournal *recorder() const noexcept { return dom_pool_ ? dom_pool_->recorder : nullptr; }

    void before_header();
    void before_slot(DomId id);
    void before_reverse(EID eid);
    void before_owner(const EngravingObject *owner);
    bool uses_dom_pool(const EngravingObject *item) const noexcept;
    const PoolSlotMeta *find_pool_meta(DomId id) const noexcept;
    PoolSlotMeta *find_pool_meta_mut(DomId id) noexcept;
    const SideSlot *find_side_slot(DomId id) const noexcept;
    SideSlot *find_side_slot_mut(DomId id) noexcept;
    DomId allocate_side_slot(EngravingObject *item);
    void retire_side_slot(DomId id) noexcept;
    EngravingObject *item_from_id(DomId id) const noexcept;
    TouchedSlot id_state_with_object(DomId id, const EngravingObject *obj_override, bool destroying) const;
    void touch(DomId id, const EngravingObject *obj_override = nullptr, bool destroying = false);

    inline void bump_revision() noexcept { revision_ = next_content_revision(); }

    // Checkpointed state, shared by consecutive checkpoints while revision_ holds.
    struct Image {
        loia::Array<loia::Vec<PoolSlotMeta>, tot_element_types> pool_slots;
        loia::Vec<SideSlot> side_slots;
        loia::u32 free_side_slot = 0;
        loia::HashMap<const EngravingObject *, DomId> side_by_ptr;
        loia::u32 non_score_side_count = 0;
        loia::HashMap<EID, DomId> eid_to_id;
        bool membership_ready = false;
        EIDRepairCount repairs;
        loia::u64 revision = 0;
    };

    loia::u64 document_ = 0;
    const DomPoolStore *dom_pool_ = nullptr;
    loia::Array<loia::Vec<PoolSlotMeta>, tot_element_types> pool_slots_;
    loia::Vec<SideSlot> side_slots_;
    loia::u32 free_side_slot_ = 0;
    IssuanceFloors side_floors_;
    loia::HashMap<const EngravingObject *, DomId> side_by_ptr_;
    loia::u32 non_score_side_count_ = 0;
    loia::HashMap<EID, DomId> eid_to_id_;
    bool membership_ready_ = false;
    bool tracking_ = false;
    loia::Vec<TouchedSlot> touched_;
    loia::HashSet<DomId> touched_ids_;

    EIDRepairCount repairs_;

    // History belongs to the document incarnation and outlives either undo backend.
    loia::HashSet<EID> random_history_;
    loia::u64 max_sequential_val_ = 0;
    loia::u64 revision_ = next_content_revision();
    loia::Optional<loia::Arc<const Image>> checkpoint_image_;
};
} // namespace engrave::score

export namespace engrave::score::rendering::score {
// The owning store supplies a separate address space even while its score is rebound.
struct LayoutDirectory {
    struct Entry {
        ItemLayoutData *data = nullptr;
        loia::u32 slot = 0;
        loia::u32 generation = 0;
    };

    LayoutDirectory();
    ~LayoutDirectory();
    LayoutDirectory(const LayoutDirectory &) = delete;
    LayoutDirectory &operator=(const LayoutDirectory &) = delete;
    const Entry *find(DomId id, const EngravingItem &item) const noexcept;
    bool publish(DomId id, const EngravingItem &item, ItemLayoutData &data, loia::u32 slot);
    bool retire(DomId id, const EngravingItem &item) noexcept;
    loia::usize page_count() const noexcept;
private:
    struct Directory;
    loia::Optional<loia::Box<Directory>> directory_;
};

struct LayoutDataStore {
    explicit LayoutDataStore(Score &score);
    ~LayoutDataStore();
    LayoutDataStore(const LayoutDataStore &) = delete;
    LayoutDataStore &operator=(const LayoutDataStore &) = delete;

    // Persistent geometry state: CmdState is reset after each mutation session.
    struct LayoutState {
        EngravingFont *font = nullptr;
        double note_head_width = 0.0;
        bool dirty = true;
        Fraction start{0, 1};
        Fraction end{-1, 1};
        loia::u64 whole_count = 0;
        loia::u64 range_count = 0;
        loia::u64 font_generation = 0;
        loia::u64 revision = 0;
        Fraction last_start{0, 1};
        Fraction last_end{-1, 1};
    };

    LayoutState layout_state;

    inline bool is_layout_locked() const noexcept { return layout_in_progress_; }

    struct LayoutPass {
        explicit LayoutPass(LayoutDataStore &store);
        ~LayoutPass();
        LayoutPass(const LayoutPass &) = delete;
        LayoutPass &operator=(const LayoutPass &) = delete;
    private:
        LayoutDataStore &store_;
        LayoutDataStore *previous_;
    };

    Text *create_header_text(TextStyleType type);
    Page *create_page();
    System *create_system();
    Measure *create_mm_rest();
    LyricsLine *copy_lyrics_line(const LyricsLine &source);

    struct ScoreOutput {
        // LayoutState temporarily borrows a raw tail during range reuse.
        loia::Vec<Beam *> beams;
        loia::Vec<Page *> pages;
        loia::Vec<System *> systems;
        // Indexed in creation order for system layout. Each Lyrics payload
        // retires its line when the syllable or its layout data goes away.
        loia::Vec<LyricsLine *> lyrics_lines;
        loia::Vec<Spanner *> shared_spanners;
        loia::Vec<const Spanner *> suppressed_shared_spanners;
        loia::Vec<Tuplet *> shared_tuplets;
        loia::FlatMap<const SharedPart *, RenderedStaveSharingStates> stave_sharing_states;
        loia::Vec<const SharedPart *> suspended_shared_parts;
        // Track count measure output segments were last reconciled against
        // (they outlive this output); any other count reconciles every measure.
        loia::usize reconciled_ntracks = loia::max_value<loia::usize>();
        // Composite shapes the last pass rebuilt, out of all it published (diagnostics).
        loia::usize completed_composites = 0;
        loia::usize published_composites = 0;
    };

    inline const Score *score() const { return score_; }

    inline DomPoolStore &dom_pool() noexcept { return *layout_dom_pool_; }

    inline const DomPoolStore &dom_pool() const noexcept { return *layout_dom_pool_; }

    inline const ScoreOutput &score_output() const { return output_; }

    inline ScoreOutput &score_output() { return output_; }

    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    EngravingItem *layout_copy(const EngravingItem &source);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);
    void retire_layout_copy(const EngravingItem &item);
    void discard_score_output();
    void retire_shared_auxiliary_output();
    void reconcile_output_segments(bool scan_all);
    loia::Vec<Spanner *> rendered_spanners(int first_tick, int last_tick) const;

    // Targets must stay alive and stationary until flush_before_destroy returns.
    // Destroy them within the batch scope. Only generation-checked IDs survive
    // the sweep, so recursive teardown cannot skip a newly reused address.
    struct RetirementBatch {
        inline explicit RetirementBatch(LayoutDataStore &store) : store_(store) {}

        RetirementBatch(const RetirementBatch &) = delete;
        RetirementBatch &operator=(const RetirementBatch &) = delete;
        ~RetirementBatch();

        void add_live(const Spanner &spanner);
        void add_live(const Measure &measure);
        void flush_before_destroy();
    private:
        friend struct LayoutDataStore;
        LayoutDataStore &store_;
        RetirementBatch *previous_ = nullptr;
        loia::HashSet<DomId> completed_;
        loia::HashSet<const Spanner *> spanners_;
        loia::HashSet<const Measure *> measures_;
    };

    void retire_measure_borrowers(const Measure &measure);
    void retire_lyrics_line(LyricsLine *&line);
    void retire_spanner_refs(const Spanner &spanner);
    Beam *create_beam();
    void retire_beam_borrowers(const BeamBase &beam);
    void retire_destroyed_item(const EngravingItem &item);
    void note_shape_written() noexcept;
    void prune_spanner_segments();

    loia::usize size() const;

    inline loia::usize page_count() const noexcept { return directory_.page_count(); }

    const ItemLayoutData *find(const EngravingItem &item) const;
    ItemLayoutData *mut_data(const EngravingItem &item);

    template <typename T>
    inline const typename T::LayoutData *find(const T &item) const {
        return static_cast<const typename T::LayoutData *>(find(static_cast<const EngravingItem &>(item)));
    }

    template <typename T>
    inline typename T::LayoutData *mut_data(const T &item) {
        return static_cast<typename T::LayoutData *>(mut_data(static_cast<const EngravingItem &>(item)));
    }

    void erase(const EngravingItem &item);
    void discard_provisional(DomId id);
    // Invalidate geometry before retiring payloads and their generated children.
    // Call only after active layout borrowers have unwound.
    void clear();
    void detach_score();
    // Explicit producer pass. The callback may mutate payloads, not membership.
    void for_each_output(loia::FnRef<void(const EngravingItem &, ItemLayoutData &)> complete);

private:
    void drain_records();
    bool has_borrower_containers() const;

    RetirementBatch *retiring_ = nullptr;
    bool already_retired(DomId id) const noexcept;
    LayoutDirectory directory_;
    loia::HashMap<const EngravingItem *, LayoutDirectory::Entry> unpooled_;
    const LayoutDirectory::Entry *lookup(const EngravingItem &item) const noexcept;
    bool layout_in_progress_ = false;
    enum struct Sweep { BORROWERS, AUXILIARY, PAYLOAD };
    void sweep_borrowers(const loia::HashSet<const Spanner *> &spanners, loia::HashSet<const Measure *> &measures, Sweep mode);
    void erase_payload(const EngravingItem &item, bool spanner_retired);
    friend struct ::engrave::score::EngravingItem;
    void retire_all_shape_borrowers();

    struct Records;
    // Declared first so layout_dom_pool_ outlives output_ and records_.
    loia::Box<DomPoolStore> layout_dom_pool_;
    loia::Box<Records> records_;
    loia::usize total_size_ = 0;
    Score *score_;
    ScoreOutput output_;
    loia::HashMap<const EngravingItem *, EngravingItem *> layout_copies_;
    loia::HashMap<const EngravingItem *, loia::Vec<const EngravingItem *>> layout_copy_sources_;
    loia::HashSet<const Measure *> retired_measures_;
    bool clearing_ = false;
    bool all_shapes_cleared_ = false;
};
} // namespace engrave::score::rendering::score

export namespace engrave::score {
struct LayoutBoundaries {
    loia::UniqueFn<void(const EditImpact &) const> committed;
    loia::UniqueFn<void(const Score &, rendering::score::LayoutDataStore &) const> layout;
    loia::UniqueFn<rendering::score::LayoutDataStore &(Score &)> store;
};
} // namespace engrave::score
