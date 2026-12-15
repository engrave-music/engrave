export module engrave:error;

import :export_warning;
import :handle;
import :layout;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {

// Failures are returned as Result<T> (no C++ exceptions). Engine failures
// during an edit become EDIT_REJECTED and report whether source was partially
// written; internal writer/renderer/codec failures return ENGINE_FAILURE.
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

// Selector diagnostics that callers may present using their own ordinal conventions.
struct SelectorError {
    enum struct Kind { NOTE_RANGE, NOTE_REQUIRED, ELEMENT_RANGE };
    Kind kind;
    loia::i32 index = 0;
    loia::usize count = 0;
};

enum struct Reason : loia::u16 {
    NONE,
    INDEX_OUT_OF_RANGE,
    NOTE_SELECTOR_REQUIRED,
    PHRASE_SYNTAX,
    PHRASE_OVERLAP,
    MEASURE_REPEAT_UNWRITABLE,
    MARK_FIELD,
    MARK_TOKEN,
    REPEAT_BARLINE_VIA_MARK,
    PROPERTY_UNKNOWN,
    PROPERTY_NOT_ON_TYPE,
    PROPERTY_STRUCTURAL,
    PROPERTY_DERIVED,
    PROPERTY_ENCODED,
    VALUE_KIND,
    VALUE_TOKEN,
    VALUE_RANGE,
    TUPLET_BOUNDARY,
    UNREPRESENTABLE_TIME,
    STALE_SEGMENT,
    EXPORT_LOSSY_REFUSED,
    ASSET_UNKNOWN,
    ASSET_NO_DEFAULT,
    LOCK_CONFLICT
};

struct IndexRange {
    enum struct Kind : loia::u8 { MEASURE, STAFF, VOICE, NOTE, ELEMENT, PAGE };
    Kind kind;
    loia::i32 index;
    loia::usize count;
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
    loia::Optional<SelectorError> selector;
    Reason reason = Reason::NONE;
    loia::Optional<loia::String> field;
    loia::Optional<Position> at;
    loia::Optional<IndexRange> range;
    loia::Vec<LockConflict> lock_conflicts;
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
