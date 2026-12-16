// SPDX-License-Identifier: GPL-3.0-only
module engrave.render:paint;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :api;

namespace engrave::score::rendering::score {
struct TDraw {

    static void draw_item(const EngravingItem *item, engrave::base::draw::Painter *painter); // factory
    static void draw_layout_artifact(ElementType kind, const EngravingItem *owner, loia::u32 sub_index,
                                     engrave::base::draw::Painter *painter);

private:
    static void draw(const Accidental *item, engrave::base::draw::Painter *painter);
    static void draw(const Ambitus *item, engrave::base::draw::Painter *painter);
    static void draw(const Arpeggio *item, engrave::base::draw::Painter *painter);
    static void draw(const ChordBracket *item, engrave::base::draw::Painter *painter);
    static void draw(const Articulation *item, engrave::base::draw::Painter *painter);

    static void draw(const BagpipeEmbellishment *item, engrave::base::draw::Painter *painter);
    static void draw(const BarLine *item, engrave::base::draw::Painter *painter);
    static void draw(const Beam *item, engrave::base::draw::Painter *painter);
    static void draw(const Bend *item, engrave::base::draw::Painter *painter);
    static void draw(const Breath *item, engrave::base::draw::Painter *painter);

    static void draw(const ChordLine *item, engrave::base::draw::Painter *painter);
    static void draw(const Clef *item, engrave::base::draw::Painter *painter);
    static void draw(const Capo *item, engrave::base::draw::Painter *painter);

    static void draw(const DeadSlapped *item, engrave::base::draw::Painter *painter);
    static void draw(const Dynamic *item, engrave::base::draw::Painter *painter);

    static void draw(const Expression *item, engrave::base::draw::Painter *painter);

    static void draw(const Fermata *item, engrave::base::draw::Painter *painter);
    static void draw(const FiguredBass *item, engrave::base::draw::Painter *painter);
    static void draw(const FiguredBassItem *item, engrave::base::draw::Painter *painter);
    static void draw(const Fingering *item, engrave::base::draw::Painter *painter);
    static void draw(const FretDiagram *item, engrave::base::draw::Painter *painter);

    static void draw(const HarpPedalDiagram *item, engrave::base::draw::Painter *painter);
    static void draw(const Harmony *item, engrave::base::draw::Painter *painter);

    static void draw(const Image *item, engrave::base::draw::Painter *painter);
    static void draw(const InstrumentChange *item, engrave::base::draw::Painter *painter);
    static void draw(const InstrumentName *item, engrave::base::draw::Painter *painter);

    static void draw(const Jump *item, engrave::base::draw::Painter *painter);

    static void draw(const KeySig *item, engrave::base::draw::Painter *painter);

    static void draw(const Lyrics *item, engrave::base::draw::Painter *painter);

    static void draw(const Marker *item, engrave::base::draw::Painter *painter);
    static void draw(const MeasureNumber *item, engrave::base::draw::Painter *painter);
    static void draw(const MeasureRepeat *item, engrave::base::draw::Painter *painter);
    static void draw(const MMRest *item, engrave::base::draw::Painter *painter);
    static void draw(const MMRestRange *item, engrave::base::draw::Painter *painter);

    static void draw(const Note *item, engrave::base::draw::Painter *painter);
    static void draw(const NoteHead *item, engrave::base::draw::Painter *painter);

    static void draw(const Ornament *item, engrave::base::draw::Painter *painter);

    static void draw(const Parenthesis *item, engrave::base::draw::Painter *painter);
    static void draw(const PlayCountText *item, engrave::base::draw::Painter *painter);
    static void draw(const PlayTechAnnotation *item, engrave::base::draw::Painter *painter);

    static void draw(const RehearsalMark *item, engrave::base::draw::Painter *painter);
    static void draw(const Rest *item, engrave::base::draw::Painter *painter);

    static void draw(const StaffText *item, engrave::base::draw::Painter *painter);
    static void draw(const StaveSharingLabel *item, engrave::base::draw::Painter *painter);
    static void draw(const Sticking *item, engrave::base::draw::Painter *painter);
    static void draw(const StringTunings *item, engrave::base::draw::Painter *painter);
    static void draw(const Symbol *item, engrave::base::draw::Painter *painter);
    static void draw(const FSymbol *item, engrave::base::draw::Painter *painter);
    static void draw(const SystemDivider *item, engrave::base::draw::Painter *painter);
    static void draw(const SystemText *item, engrave::base::draw::Painter *painter);

    static void draw(const Tapping *item, engrave::base::draw::Painter *painter);
    static void draw(const TempoText *item, engrave::base::draw::Painter *painter);
    static void draw(const Text *item, engrave::base::draw::Painter *painter);
    static void draw(const TimeSig *item, engrave::base::draw::Painter *painter);
    static void draw(const TremoloSingleChord *item, engrave::base::draw::Painter *painter);
    static void draw(const TremoloTwoChord *item, engrave::base::draw::Painter *painter);
    static void draw(const TremoloBar *item, engrave::base::draw::Painter *painter);
    static void draw(const TripletFeel *item, engrave::base::draw::Painter *painter);
    static void draw(const Tuplet *item, engrave::base::draw::Painter *painter);

    static void draw_text_base(const TextBase *item, engrave::base::draw::Painter *painter);
    static void draw_value_text(const EngravingItem *ctx_owner, const ValueTextData &text, engrave::base::draw::Painter *painter);
    static void draw(const TextBlock &text_block, const TextBase *item, engrave::base::draw::Painter *painter);
    static void draw(const TextFragment &text_fragment, const TextBase *item, engrave::base::draw::Painter *painter);
    static void draw_text_line_base_segment(const TextLineBase *tl, const TextLineBaseSegmentData &seg,
                                            engrave::base::draw::Painter *painter);

    static void set_mask(const EngravingItem *item, engrave::base::draw::Painter *painter);
};

struct PaintSortEntry {
    const EngravingItem *item = nullptr;     // authored owner (or self)
    ElementType kind = ElementType::INVALID; // item->type() for normal DOM items, or artifact ElementType
    loia::u32 sub_index = 0;                 // index inside owner's LayoutData vector
    int z = 0;
    track_idx_t track = 0;
    PointF page_pos;
};

struct Paint {
    static void paint_score(engrave::base::draw::Painter *painter, const Score *score, const ScoreRenderer::ScorePaintOptions &opt);
    static void paint_items(engrave::base::draw::Painter &painter, const loia::Vec<const EngravingItem *> &items);
    static void paint_items(engrave::base::draw::Painter &painter, loia::Vec<PaintSortEntry> &entries);
    static loia::Vec<PaintSortEntry> collect_paint_entries(const Page *page, const RectF &rect);

    static SizeF page_size_inch(const Score *score);
};
} // namespace engrave::score::rendering::score
