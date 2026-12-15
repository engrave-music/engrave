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

export module engrave.score.dom:fwd;

import loia;
import engrave.base;
import engrave.score.types;
export import loia.new_ops;

export extern "C++" {

    namespace engrave::score {
    struct PaddingTables;
    struct MutationSession;
    struct ScoreAutomationController;
    struct XmlReader;
    struct XmlWriter;
    struct MscLoader;
    } // namespace engrave::score

    namespace engrave::score::rendering::score {
    struct ScoreRenderer;
    } // namespace engrave::score::rendering::score

    namespace engrave::score::rw {
    struct ReadInOutData;
    struct Reader;
    } // namespace engrave::score::rw

    namespace engrave::score::write {
    struct Writer;
    struct WriteContext;
    struct Write470Features;
    struct MeasureWrite;
    } // namespace engrave::score::write

    namespace engrave::score::compat {
    struct ReadChordListHook;
    } // namespace engrave::score::compat

} // extern "C++"

export namespace engrave::score {
// Map from origin track to shared track
using SharedTrackMap = loia::BTreeMap<track_idx_t, track_idx_t>;

struct RenderedStaveSharingState {
    SharedTrackMap shared_track_map;
    bool is_user_map_valid = false;
    bool capacity_exhausted = false;
    bool operator==(const RenderedStaveSharingState &) const noexcept = default;
};

using RenderedStaveSharingStates = loia::FlatMap<Fraction, RenderedStaveSharingState>;
} // namespace engrave::score

export namespace engrave::score {
struct Accidental;
struct AccidentalState;
struct Ambitus;
struct Annotation;
struct Arpeggio;
struct Articulation;
struct AuthoredChildKey;
struct AuthoredOverrideCarrier;
struct AuthoredOverrideEntry;
struct AuthoredOverrideTable;
struct AuthoredStaveSharingState;
struct BSymbol;
struct BagpipeEmbellishment;
struct BagpipeEmbellishmentInfo;
struct BagpipeNoteInfo;
struct BarLine;
struct Beam;
struct BeamBase;
struct BeamFragment;
struct BeamGroupStep;
struct BeamSegment;
struct BeamletRef;
struct Bend;
struct Box;
struct BracketItem;
struct Breath;
struct BreathType;
struct Capo;
struct ChannelActions;
struct ChannelListener;
struct CharFormat;
struct CheckpointAccess;
struct CheckpointCopyTag;
struct Chord;
struct ChordBracket;
struct ChordDescription;
struct ChordDescriptions;
struct ChordFont;
struct ChordHookData;
struct ChordLedgerLineData;
struct ChordLine;
struct ChordList;
struct ChordList470Validator;
struct ChordRest;
struct ChordStemData;
struct ChordStemSlashData;
struct ChordSymbol;
struct ChordSymbolParen;
struct ChordTextLineBase;
struct ChordToken;
struct Clef;
struct ClefInfo;
struct ClefList;
enum struct AccidentalType : unsigned char;
enum struct InstrumentNameType : char { LONG, SHORT };
enum struct InstrumentNameRole : char { STAFF, SHARED_STAFF, PART, GROUP };

struct ClefTypeList {
    ClefType concert_clef = ClefType::G;
    ClefType transposing_clef = ClefType::G;

    inline ClefTypeList() {}

    inline ClefTypeList(ClefType a, ClefType b) : concert_clef(a), transposing_clef(b) {}

    inline ClefTypeList(ClefType a) : concert_clef(a), transposing_clef(a) {}

    bool operator==(const ClefTypeList &t) const noexcept;
};
struct CloneDispatch;
struct CmdState;
struct ConnectorInfo;
struct CubicBezier;
struct CustDef;
struct DeadSlapped;
struct DefaultStyle;
struct DestroyDispatch;
struct DiagramInfo;
struct DomId;
struct DomPoolSnapshot;
struct DomPoolStore;
struct DrumInstrument;
struct DrumInstrumentVariant;
struct Drumset;
struct DummyParent;
struct DurationElement;
struct Dyn;
struct Dynamic;
struct EIDRegister;
struct EIDRepairCount;
struct EditTimeTickAnchors;
struct ElementList;
struct ElementMap;
struct ElementTypeTraits;
struct EngravingConfiguration;
struct EngravingFont;
struct EngravingFontsProvider;
struct EngravingItem;
struct EngravingObject;
struct EngravingServices;
struct Excerpt;
struct Expression;
struct FBox;
struct FSymbol;
struct Factory;
struct Fermata;
struct FiguredBass;
struct FiguredBassFont;
struct FiguredBassItem;
struct Fingering;
struct FretDiagram;
struct FretItem;
struct GeometryDispatch;
struct Glissando;
struct GraceNotesGroup;
struct GraceNotesView;
struct GradualTempoChange;
struct Groups;
struct GuitarBend;
struct GuitarBendHoldSegmentData;
struct GuitarBendSegmentData;
struct HBox;
struct HChord;
struct HDegree;
struct Hairpin;
struct HammerOnPullOff;
struct HarmonicMark;
struct Harmony;
struct HarmonyInfo;
struct HarmonyRenderItem;
struct HarmonyRenderItemCommon;
struct HarmonyRenderItems;
struct HarpPedalDiagram;
struct HopoTextData;
struct IdPlacement;
struct IdValue;
struct Image;
struct ImageStore;
struct ImageStoreItem;
struct InstrChannel;
struct InstrString;
struct Instrument;
struct InstrumentCatalog;
struct InstrumentChange;
struct InstrumentFamily;
struct InstrumentGenre;
struct InstrumentGroup;
struct InstrumentIndex;
struct InstrumentLabel;
struct InstrumentList;
struct InstrumentName;
struct InstrumentOverwrite;
struct InstrumentTemplate;
struct Interval;
struct ItemLayoutData;
struct JianpuKeyMapping;
struct JianpuSpelling;
struct Jump;
struct JumpTypeTableItem;
struct KeyList;
struct KeySig;
struct KeySigEvent;
struct KeySym;
struct LaissezVib;
struct LayoutBoundaries;
struct LayoutBreak;
struct LetRing;
struct LineAttachPoint;
struct LineSegmentDataBase;
struct LinkGroup;
struct LinkGroupPool;
struct Location;
struct Lyrics;
struct LyricsLine;
struct LyricsLineSegmentData;
struct MMRest;
struct MMRestRange;
struct MScore;
struct MStaff;
struct MStyle;
struct Marker;
struct MarkerTypeTableItem;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct MeasureBaseList;
struct MeasureNumber;
struct MeasureNumberBase;
struct MeasureRepeat;
struct MidiArticulation;
struct MidiMapping;
struct MoveElementAnchors;
struct MscReader;
struct MscWriter;
struct MutationDispatch;
struct NamedEventList;
struct NormalizeOptions;
struct NormalizeState;
struct Note;
struct NoteDotData;
struct NoteEvent;
struct NoteEventList;
struct NoteHead;
struct NoteLine;
struct NoteParenthesisInfo;
struct NoteVal;
struct OffsetSids;
struct Ornament;
struct Ottava;
struct OttavaDefault;
struct OttavaE;
struct Page;
struct PageSizeGetAccessor;
struct PageSizeSetAccessor;
struct PalmMute;
struct Parenthesis;
struct ParenthesisData;
struct ParsedChord;
struct Part;
struct PartChannelSettingsLink;
struct PartialLyricsLine;
struct PartialTie;
struct Pedal;
struct PickScrape;
struct PlayCountText;
struct PlayTechAnnotation;
struct PropertyDispatch;
struct PropertyFlagsStorage;
struct RangeLock;
struct RangeLocks;
struct Rasgueado;
struct RealizedHarmony;
struct RehearsalMark;
struct RenderAction;
struct RenderActionAccidental;
struct RenderActionMove;
struct RenderActionMoveXHeight;
struct RenderActionNote;
struct RenderActionParen;
struct RenderActionPop;
struct RenderActionPush;
struct RenderActionScale;
struct RenderActionSet;
struct RenderActionStopHAlign;
struct RenderedStaveSharingState;
struct RepeatList;
struct RepeatSegment;
struct RepeatSegmentInfo;
struct Rest;
struct RestVerticalClearance;
struct RootItem;
struct RuntimeTempoState;
struct SLine;
struct ScopedCheckpointCopy;
struct ScopedLayoutAllocation;
struct ScopedLayoutParentObserver;
struct Score;
struct ScoreChanges;
struct ScoreCheckpoint;
struct ScoreGroup;
struct ScoreOrder;
struct ScoreRange;
struct ScoreSlotTable;
struct Segment;
struct SegmentKey;
struct SegmentList;
struct Shape;
struct ShapeElement;
struct SharedPart;
struct SigEvent;
struct Skyline;
struct SkylineLine;
struct Slur;
struct SlurOffsets;
struct SlurTie;
struct SlurTiePos;
struct SlurTieSegmentData;
template <typename Object>
struct BasicLinkList;
using SmallLinkList = BasicLinkList<EngravingObject>;
using ConstLinkList = BasicLinkList<const EngravingObject>;
struct Smufl;
struct SnapNode;
struct SoundFlag;
struct SourceHandle;
struct Spacer;
struct Spanner;
struct SpannerMap;
struct Staff;
struct StaffLabel;
struct StaffLinesData;
struct StaffState;
struct StaffText;
struct StaffTextBase;
struct StaffType;
struct StaffTypeChange;
struct StaffTypeList;
struct StaveSharingLabel;
struct Sticking;
struct StringData;
struct StringTunings;
struct Swing;
struct Symbol;
struct SymbolLineSegmentData;
struct SynthesizerGroup;
struct SynthesizerState;
struct SysStaff;
struct System;
struct SystemDivider;
struct SystemText;
struct TBox;
struct TConv;
struct TDuration;
struct TablatureDurationFont;
struct TablatureFretFont;
struct Tapping;
struct TappingHalfSlurData;
struct TappingText;
struct TempoText;
struct TempoTimePoint;
struct TempoTimeline;
struct Text;
struct TextBase;
struct TextBlock;
struct TextFragment;
struct TextLine;
struct TextLineBase;
struct TextLineBaseSegmentData;
struct TextSegment;
struct TextStyle;
struct TextStyleProperty;
struct Tie;
struct TieJumpPoint;
struct TieJumpPointList;
struct TieMap;
struct TimeSig;
struct TimeSigFrac;
struct TimeSigMap;
struct TimeTickAnchor;
struct TouchedSlot;
struct TrackList;
struct TrackRange;
struct Trait;
struct TreeDispatch;
struct TremAnchor;
struct TremoloBar;
struct TremoloSingleChord;
struct TremoloTwoChord;
struct Trill;
struct TripletFeel;
struct Tuplet;
struct Tuplet2;
struct TupletMap;
struct UP;
struct VBox;
struct ValueTextData;
struct ValueTextFontParams;
struct Vibrato;
struct Volta;
struct WhammyBar;
} // namespace engrave::score

export namespace engrave::score {
enum struct ArticulationsUpdateMode : unsigned char { INSERT, REMOVE };
} // namespace engrave::score
