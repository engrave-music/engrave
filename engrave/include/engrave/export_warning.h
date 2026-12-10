#pragma once

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/utility.h>

#include <engrave/handle.h>

namespace engrave {
namespace export_warning_code {
inline constexpr char shared_part[] = "B470_SHARED_PART_DROPPED";
inline constexpr char stave_sharing_label[] = "B470_STAVE_SHARING_LABEL_DROPPED";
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

    ExportWarning() = default;

    ExportWarning(loia::String input_code, loia::String input_message, loia::Optional<ElementId> source);

    inline ExportWarning(loia::String input_code, loia::String input_message, ExportWarningObject source)
        : code(loia::move(input_code)), message(loia::move(input_message)), object(loia::move(source)) {}
};

} // namespace engrave
