export module engrave:export_warning;

import :handle;
import loia.core;
import loia.text;

export namespace engrave {
namespace export_warning_code {
inline constexpr char audio_clipping[] = "AUDIO_CLIPPING";
inline constexpr char audio_preset_substituted[] = "AUDIO_PRESET_SUBSTITUTED";
inline constexpr char audio_soundfont_fallback[] = "AUDIO_SOUNDFONT_FALLBACK";
inline constexpr char mask_style_dropped[] = "B470_MASK_STYLE_DROPPED";
inline constexpr char lyrics_stacking_style_dropped[] = "B470_LYRICS_STACKING_STYLE_DROPPED";
inline constexpr char shared_part[] = "B470_SHARED_PART_DROPPED";
inline constexpr char stave_sharing_label[] = "B470_STAVE_SHARING_LABEL_DROPPED";
inline constexpr char tempo_beat_unit[] = "B470_TEMPO_BEAT_UNIT_DROPPED";
inline constexpr char mmrest_decoration[] = "B470_MMREST_DECORATION_DROPPED";
inline constexpr char page_lock[] = "B470_PAGE_LOCK_DROPPED";
inline constexpr char group_bracket[] = "B470_GROUP_BRACKET_DROPPED";
inline constexpr char instrument_group_name[] = "B470_INSTRUMENT_GROUP_NAME_DROPPED";
inline constexpr char invalid_tie[] = "B470_INVALID_TIE";
inline constexpr char unsupported_construct[] = "B470_UNSUPPORTED_FEATURE";
inline constexpr char unsupported_target[] = "B470_UNSUPPORTED_TARGET";

} // namespace export_warning_code

struct ExportWarningObject {
    loia::String kind;
    // Source EID, documented composite key, or explicitly non-EID locator:...
    // (see docs/write470.md). B470 producers require both nonempty fields.
    loia::String id;
    bool operator==(const ExportWarningObject &) const = default;
};

// Retained as a convenience for callers displaying only the identifier.
// Protocol serializers must emit both object.kind and object.id.
inline const loia::String &to_string(const ExportWarningObject &object) { return object.id; }

struct ExportWarning {
    loia::String code;
    loia::String message;
    loia::Optional<ExportWarningObject> object;
    loia::Optional<double> peak_dbfs;
    loia::Optional<loia::u64> clipped_samples;

    ExportWarning() = default;

    ExportWarning(loia::String input_code, loia::String input_message, loia::Optional<ElementId> source);

    inline ExportWarning(loia::String input_code, loia::String input_message, ExportWarningObject source)
        : code(loia::move(input_code)), message(loia::move(input_message)), object(loia::move(source)) {}
};

} // namespace engrave
