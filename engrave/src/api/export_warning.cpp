#include <engrave/export_warning.h>

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/utility.h>

#include <engrave/handle.h>

namespace engrave {
ExportWarning::ExportWarning(loia::String input_code, loia::String input_message, loia::Optional<ElementId> source)
    : code(loia::move(input_code)), message(loia::move(input_message)) {
    if (!source) return;
    loia::String kind = "score";
    if (code == export_warning_code::shared_part)
        kind = "shared_part";
    else if (code == export_warning_code::stave_sharing_label)
        kind = "stave_sharing_label";
    else if (code == export_warning_code::page_lock)
        kind = "page_lock";
    else if (code == export_warning_code::group_bracket)
        kind = "group_bracket";
    else if (code == export_warning_code::instrument_group_name)
        kind = "part";
    else if (code == export_warning_code::invalid_tie)
        kind = "tie";
    object = ExportWarningObject{loia::move(kind), to_string(*source)};
}
} // namespace engrave