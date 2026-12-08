#pragma once

#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include <engrave/export_warning.h>

namespace engrave {

// Failures the immediate caller can act on are returned as Result<T>. Engine
// exceptions during an edit become EditRejected and report whether source was
// partially written; allocation, callbacks and output failures can throw.
// Calls on an Engine or Document from another thread abort.
enum struct ErrorCode {
    INVALID_ARGUMENT,   // an option the caller passed is invalid
    INVALID_INPUT,      // the score data is malformed or the importer rejected it
    UNSUPPORTED_FORMAT, // the data matches no format the engine reads
    NOT_FOUND,          // a file, template or element does not exist
    STALE_HANDLE,       // the element an id or address names is no longer part of the score
    RESOURCE_LIMIT,     // an input, capture, or output exceeds a size limit
    UNSUPPORTED,        // a valid request the engine does not implement
    IO,                 // a file I/O operation failed
    REVISION_CONFLICT,  // an edit expected another revision of the document
    EDIT_REJECTED,      // the engine refused an operation
    POISONED,           // restore_checkpoint or reopen before editing or saving
    CANCELLED,          // the caller interrupted an in-progress capture
    ENGINE_FAILURE,     // an internal engine or codec failure
};

loia::StrView to_string(ErrorCode code) noexcept;

// Lets a caller report an invalid measure, staff or voice index in its own numbering.
struct PositionError {
    enum struct Kind { MEASURE, STAFF, VOICE };
    Kind kind = Kind::MEASURE;
    loia::String field; // the request field, e.g. "measure", "at" or "end"
    loia::i32 index = 0;
    loia::usize count = 0; // number of available measures, staves or voices
};

struct Error {
    ErrorCode code = ErrorCode::INVALID_ARGUMENT;
    loia::String message;
    loia::Optional<loia::usize> op_index; // the failing operation of an edit batch
    loia::Optional<PositionError> position;
    // Present when an export is refused to prevent unreported loss.
    loia::Vec<ExportWarning> export_warnings;
    bool poisoned = false;
    // Operations completed before an edit failed; op_index may have partially written.
    loia::Vec<loia::usize> applied_ops;
};

template <typename T>
using Result = loia::Expected<T, Error>;

enum struct Severity {
    INFO,
    WARNING,
};

// A problem that did not stop the call, e.g. a score that failed the engine's
// sanity check on load.
struct Diagnostic {
    Severity severity = Severity::INFO;
    loia::String message;
};

} // namespace engrave
