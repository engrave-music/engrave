// SPDX-License-Identifier: GPL-3.0-only
module engrave.engraving.playback:metaparsers;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :renderer_api;

namespace engrave::score {

struct AnnotationsMetaParser : MetaParserBase<AnnotationsMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct ArpeggioMetaParser : MetaParserBase<ArpeggioMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct ChordLineMetaParser : MetaParserBase<ChordLineMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

    static engrave::base::mpe::ArticulationType chord_line_articulation_type(const ChordLineType chord_line_type);
};

struct GraceNotesMetaParser : MetaParserBase<GraceNotesMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct SpannersMetaParser : MetaParserBase<SpannersMetaParser> {
    static bool is_able_to_parse(const EngravingItem *spanner_item);

private:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &spanner_ctx, engrave::base::mpe::ArticulationMap &result);
};

struct SymbolsMetaParser : MetaParserBase<SymbolsMetaParser> {
    static engrave::base::mpe::ArticulationTypeSet symbol_to_articulations(SymId sym_id,
                                                                           OrnamentStyle ornament_style = OrnamentStyle::DEFAULT);

private:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct TremoloSingleMetaParser : MetaParserBase<TremoloSingleMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct TremoloTwoMetaParser : MetaParserBase<TremoloTwoMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

struct NoteArticulationsParser : MetaParserBase<NoteArticulationsParser> {
    static void build_note_articulation_map(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

    static void parse_playing_technique(const RenderingContext &ctx, const track_idx_t track_idx,
                                        engrave::base::mpe::ArticulationMap &result, bool sustain_allowed = true);
    static void parse_ghost_note(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_note_head(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_symbols(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_laissez_vibrer(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_spanners(const Note *note, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

private:
    static engrave::base::mpe::ArticulationType articulation_type_by_notehead_group(const NoteHeadGroup notehead_group);
    static void append_articulations(const engrave::base::mpe::ArticulationTypeSet &types, const RenderingContext &ctx,
                                     engrave::base::mpe::ArticulationMap &result);
};

} // namespace engrave::score
