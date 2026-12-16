// SPDX-License-Identifier: GPL-3.0-only
module engrave.render:text;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :api;

namespace engrave::score::rendering::score {
struct DynamicsLayout {
    static void layout_dynamic(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);

private:
    static void do_layout_dynamic(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);
    static double compute_custom_text_offset(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_dynamic_to_end_of_previous(const Dynamic *item, TextBase::LayoutData *ldata);
    static void manage_barline_collisions(const Dynamic *item, TextBase::LayoutData *ldata);
};

struct HarmonyLayout {
    static void layout_harmony(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

private:

    struct HarmonyRenderCtx {
        PointF pos = PointF(0.0, 0.0);
        HarmonyRenderItems render_item_list;

        // Reset every single chord
        bool h_align = true;

        // Reset every render() call
        loia::Vec<PointF> stack;
        double scale = 1.0;

        inline double x() const { return pos.x(); }

        inline double y() const { return pos.y(); }

        inline void setx(double v) { pos.set_x(v); }

        inline void movex(double v) { pos.set_x(pos.x() + v); }

        inline void sety(double v) { pos.set_y(v); }

        inline void movey(double v) { pos.set_y(pos.y() + v); }
    };

    static PointF calculate_bounding_rect(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_modifier_parentheses(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

    static void render(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void render_display_action(const Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                      HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_set(const Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                  HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_move(const Harmony *item, const RenderActionMove &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_move_x_height(const Harmony *item, const RenderActionMoveXHeight &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_push(HarmonyRenderCtx &harmony_ctx);
    static void render_action_pop(const RenderActionPop &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_paren(const Harmony *item, const RenderActionParen &a, HarmonyRenderCtx &harmony_ctx);

    static void kern_characters(const Harmony *item, const loia::String &text, HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
};

struct LyricsLayout {
private:
    struct LyricsLineRef {
        const LyricsLine *line = nullptr;
        loia::u32 seg_idx = 0;
    };

    struct LyricsVerse {
    private:
        loia::Vec<const Lyrics *> lyrics_;
        loia::Vec<LyricsLineRef> lines_;
    public:
        inline void add_lyrics(const Lyrics *l) { lyrics_.push_back(l); }

        inline void add_line(const LyricsLine *line, loia::u32 seg_idx) { lines_.push_back({line, seg_idx}); }

        inline const loia::Vec<const Lyrics *> &lyrics() const { return lyrics_; }

        inline const loia::Vec<LyricsLineRef> &lines() const { return lines_; }
    };

    using LyricsVersesMap = loia::BTreeMap<int, LyricsVerse>;

public:
    LyricsLayout() = default;

    static void layout(const Lyrics *item, LayoutContext &ctx);
    static void layout(LyricsLine *item);
    static void layout(const LyricsLine *line, LyricsLineSegmentData &seg, LayoutContext &ctx);

    static void compute_vertical_positions(System *system, LayoutContext &ctx);

private:
    static void create_or_remove_lyrics_line(const Lyrics *item, LayoutContext &ctx);

    static void layout_melisma_line(const LyricsLine *line, LyricsLineSegmentData &seg);
    static void layout_dashes(const LyricsLine *line, LyricsLineSegmentData &seg);

    static const Lyrics *find_next_lyrics(const ChordRest *end_chord_rest, int verse_number,
                                          loia::Optional<PlacementV> placement = loia::nullopt);

    static void compute_vertical_positions(staff_idx_t staff_idx, System *system, LayoutContext &ctx);
    static void collect_lyrics_verses(staff_idx_t staff_idx, const System *system, LyricsVersesMap &lyrics_verses_above,
                                      LyricsVersesMap &lyrics_verses_below);

    static void set_default_positions(staff_idx_t staff_idx, const LyricsVersesMap &lyrics_verses_above,
                                      const LyricsVersesMap &lyrics_verses_below, LayoutContext &ctx);

    static void check_collisions_with_staff_elements(System *system, staff_idx_t staff_idx, LayoutContext &ctx,
                                                     const LyricsVersesMap &lyrics_verses_above,
                                                     const LyricsVersesMap &lyrics_verses_below);
    static SkylineLine create_skyline_for_verse(int verse, bool north, const LyricsVersesMap &lyrics_verses, const System *system);
    static void move_this_verse_and_outer_ones(int verse, bool above, double diff, const LyricsVersesMap &lyrics_verses,
                                               LayoutContext &ctx);

    static void add_to_skyline(System *system, staff_idx_t staff_idx, LayoutContext &ctx, const LyricsVersesMap &lyrics_verses_above,
                               const LyricsVersesMap &lyrics_verses_below);

    static double lyrics_line_start_x(const LyricsLine *line, const LyricsLineSegmentData &seg);
    static double lyrics_line_end_x(const LyricsLine *line, const LyricsLineSegmentData &seg, const Lyrics *end_lyrics = nullptr);
    static void adjust_lyrics_line_y_offset(const LyricsLine *line, LyricsLineSegmentData &seg, const Lyrics *end_lyrics = nullptr);
};

struct MarkerLayout {
    static void layout_marker(const Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);

private:
    static void do_layout_marker(const Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
    static double compute_custom_text_offset(const Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
};

struct MaskLayout {
    static void compute_masks(LayoutContext &ctx, const Page *page);

private:
    struct SystemTextMaskSource {
        const TextBase *dom_text = nullptr;
        const TextLineBase *line_owner = nullptr;
        const ValueTextData *value_text = nullptr;
        PointF value_page_pos;
    };

    static void compute_barline_masks(const Segment *barline_sement, const System *system,
                                      const loia::Vec<SystemTextMaskSource> &all_system_text, LayoutContext &ctx);
    static void mask_barline_for_text(LayoutDataStore &store, const BarLine *barline,
                                      const loia::Vec<SystemTextMaskSource> &all_system_text);
    static loia::Vec<SystemTextMaskSource> collect_all_system_text(const System *system);

    static void compute_slur_tie_masks(const SlurTie *slur_tie, SlurTieSegmentData &seg);

    static Shape create_filtered_item_shape(const Shape &overlying_item_shape, const Shape &masked_item_shape,
                                            const double collision_padding);
    static Shape create_filtered_item_shape(const Shape &overlying_item_shape, const Shape &masked_item_shape,
                                            const double horizontal_collision_padding, const double vertical_collision_padding);

    static void cleanup_mask(const Shape &item_shape, loia::Vec<RectF> &mask, double min_fragment_length);

    static void mask_tab_string_lines_for_frets(const Measure *measure, staff_idx_t staff_idx, const LayoutContext &ctx);
};

struct MeasureNumberLayout {
    static PlacementV effective_placement(const MeasureNumber *item, const LayoutContext &ctx);
    static void layout_measure_number(const MeasureNumber *item, MeasureNumber::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest_range(const MMRestRange *item, MMRestRange::LayoutData *ldata, const LayoutContext &ctx);

private:
    static void layout_measure_number_base(const MeasureNumberBase *item, MeasureNumberBase::LayoutData *ldata, PlacementV placement);

    static const Segment *ref_barline_segment(const MeasureNumber *item, bool align_to_barline, AlignH h_placement);
    static void check_barline_collisions(const MeasureNumber *item, const Segment *barline_seg, AlignH h_placement, PlacementV placement,
                                         MeasureNumber::LayoutData *ldata);
};

struct TextLayout {
    static void layout_base_text_base(const TextBase *item, TextBase::LayoutData *data);
    static void layout_base_text_base(const TextBase *item, LayoutContext &ctx);
    static void layout_base_text_base1(const TextBase *item, TextBase::LayoutData *data);
    static void layout_base_text_base1(const TextBase *item, const LayoutContext &ctx);
    static void layout_value_text(const EngravingItem *ctx_owner, ValueTextData &text, bool apply_default_pos = true);

    static void compute_text_high_res_shape(const TextBase *item, TextBase::LayoutData *ldata);
    static Shape compute_value_text_high_res_shape(const EngravingItem *ctx_owner, const ValueTextData &text);
    static void layout_text_block(TextBlock *item, const TextBase *t);

    static void substitute_music_font(engrave::base::draw::Font &font, double size);

private:
    static void text_horizontal_layout(const TextBase *item, Shape &shape, double max_block_width, TextBase::LayoutData *ldata);
    static void justify_line(const ValueTextFontParams &params, TextBlock *text_block, double max_block_width);
    static double music_symbol_base_line_adjust(const TextBlock *block, const TextBase *t, const TextFragment &f, loia::usize idx);
};
} // namespace engrave::score::rendering::score
