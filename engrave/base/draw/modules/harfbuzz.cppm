module;

#include <hb-ft.h>
#include <hb.h>

export module engrave.draw.harfbuzz;

export namespace engrave::base::draw {

using ::hb_buffer_add_utf32;
using ::hb_buffer_add_utf8;
using ::hb_buffer_create;
using ::hb_buffer_destroy;
using ::hb_buffer_get_glyph_infos;
using ::hb_buffer_get_glyph_positions;
using ::hb_buffer_get_length;
using ::hb_buffer_guess_segment_properties;
using ::hb_buffer_set_direction;
using ::hb_buffer_set_script;
using ::hb_buffer_set_segment_properties;
using ::hb_buffer_t;
using ::hb_face_destroy;
using ::hb_face_get_upem;
using ::hb_face_t;
using ::hb_feature_t;
using ::hb_font_create;
using ::hb_font_destroy;
using ::hb_font_get_glyph_h_advance;
using ::hb_font_set_scale;
using ::hb_font_t;
using ::hb_ft_face_create_referenced;
using ::hb_ft_font_create;
using ::hb_glyph_info_t;
using ::hb_glyph_position_t;
using ::hb_position_t;
using ::hb_segment_properties_t;
using ::hb_shape;

namespace hb {

constexpr hb_feature_t global_feature(char a, char b, char c, char d) noexcept {
    return {HB_TAG(a, b, c, d), 1, HB_FEATURE_GLOBAL_START, HB_FEATURE_GLOBAL_END};
}

inline constexpr hb_segment_properties_t default_segment_properties = HB_SEGMENT_PROPERTIES_DEFAULT;

} // namespace hb
} // namespace engrave::base::draw
