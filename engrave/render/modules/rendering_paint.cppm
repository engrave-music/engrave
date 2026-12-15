// SPDX-License-Identifier: GPL-3.0-only
module engrave.engraving.rendering:paint;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import :api;

namespace mu::engraving::rendering::score {
struct TDraw {

    static void draw_item(const EngravingItem *item, muse::draw::Painter *painter); // factory
    static void draw_layout_artifact(ElementType kind, const EngravingItem *owner, loia::u32 sub_index, muse::draw::Painter *painter);

private:
    static void draw(const Accidental *item, muse::draw::Painter *painter);
    static void draw(const Ambitus *item, muse::draw::Painter *painter);
    static void draw(const Arpeggio *item, muse::draw::Painter *painter);
    static void draw(const ChordBracket *item, muse::draw::Painter *painter);
    static void draw(const Articulation *item, muse::draw::Painter *painter);

    static void draw(const BagpipeEmbellishment *item, muse::draw::Painter *painter);
    static void draw(const BarLine *item, muse::draw::Painter *painter);
    static void draw(const Beam *item, muse::draw::Painter *painter);
    static void draw(const Bend *item, muse::draw::Painter *painter);
    static void draw(const Breath *item, muse::draw::Painter *painter);

    static void draw(const ChordLine *item, muse::draw::Painter *painter);
    static void draw(const Clef *item, muse::draw::Painter *painter);
    static void draw(const Capo *item, muse::draw::Painter *painter);

    static void draw(const DeadSlapped *item, muse::draw::Painter *painter);
    static void draw(const Dynamic *item, muse::draw::Painter *painter);

    static void draw(const Expression *item, muse::draw::Painter *painter);

    static void draw(const Fermata *item, muse::draw::Painter *painter);
    static void draw(const FiguredBass *item, muse::draw::Painter *painter);
    static void draw(const FiguredBassItem *item, muse::draw::Painter *painter);
    static void draw(const Fingering *item, muse::draw::Painter *painter);
    static void draw(const FretDiagram *item, muse::draw::Painter *painter);

    static void draw(const HarpPedalDiagram *item, muse::draw::Painter *painter);
    static void draw(const Harmony *item, muse::draw::Painter *painter);

    static void draw(const Image *item, muse::draw::Painter *painter);
    static void draw(const InstrumentChange *item, muse::draw::Painter *painter);
    static void draw(const InstrumentName *item, muse::draw::Painter *painter);

    static void draw(const Jump *item, muse::draw::Painter *painter);

    static void draw(const KeySig *item, muse::draw::Painter *painter);

    static void draw(const Lyrics *item, muse::draw::Painter *painter);

    static void draw(const Marker *item, muse::draw::Painter *painter);
    static void draw(const MeasureNumber *item, muse::draw::Painter *painter);
    static void draw(const MeasureRepeat *item, muse::draw::Painter *painter);
    static void draw(const MMRest *item, muse::draw::Painter *painter);
    static void draw(const MMRestRange *item, muse::draw::Painter *painter);

    static void draw(const Note *item, muse::draw::Painter *painter);
    static void draw(const NoteHead *item, muse::draw::Painter *painter);

    static void draw(const Ornament *item, muse::draw::Painter *painter);

    static void draw(const Parenthesis *item, muse::draw::Painter *painter);
    static void draw(const PlayCountText *item, muse::draw::Painter *painter);
    static void draw(const PlayTechAnnotation *item, muse::draw::Painter *painter);

    static void draw(const RehearsalMark *item, muse::draw::Painter *painter);
    static void draw(const Rest *item, muse::draw::Painter *painter);

    static void draw(const StaffText *item, muse::draw::Painter *painter);
    static void draw(const StaveSharingLabel *item, muse::draw::Painter *painter);
    static void draw(const Sticking *item, muse::draw::Painter *painter);
    static void draw(const StringTunings *item, muse::draw::Painter *painter);
    static void draw(const Symbol *item, muse::draw::Painter *painter);
    static void draw(const FSymbol *item, muse::draw::Painter *painter);
    static void draw(const SystemDivider *item, muse::draw::Painter *painter);
    static void draw(const SystemText *item, muse::draw::Painter *painter);

    static void draw(const Tapping *item, muse::draw::Painter *painter);
    static void draw(const TempoText *item, muse::draw::Painter *painter);
    static void draw(const Text *item, muse::draw::Painter *painter);
    static void draw(const TimeSig *item, muse::draw::Painter *painter);
    static void draw(const TremoloSingleChord *item, muse::draw::Painter *painter);
    static void draw(const TremoloTwoChord *item, muse::draw::Painter *painter);
    static void draw(const TremoloBar *item, muse::draw::Painter *painter);
    static void draw(const TripletFeel *item, muse::draw::Painter *painter);
    static void draw(const Tuplet *item, muse::draw::Painter *painter);

    static void draw_text_base(const TextBase *item, muse::draw::Painter *painter);
    static void draw_value_text(const EngravingItem *ctx_owner, const ValueTextData &text, muse::draw::Painter *painter);
    static void draw(const TextBlock &text_block, const TextBase *item, muse::draw::Painter *painter);
    static void draw(const TextFragment &text_fragment, const TextBase *item, muse::draw::Painter *painter);
    static void draw_text_line_base_segment(const TextLineBase *tl, const TextLineBaseSegmentData &seg, muse::draw::Painter *painter);

    static void set_mask(const EngravingItem *item, muse::draw::Painter *painter);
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
    static void paint_score(muse::draw::Painter *painter, Score *score, const ScoreRenderer::ScorePaintOptions &opt);
    static void paint_items(muse::draw::Painter &painter, const loia::Vec<EngravingItem *> &items);
    static void paint_items(muse::draw::Painter &painter, loia::Vec<PaintSortEntry> &entries);
    static loia::Vec<PaintSortEntry> collect_paint_entries(Page *page, const RectF &rect);

    static SizeF page_size_inch(const Score *score);
};
} // namespace mu::engraving::rendering::score
