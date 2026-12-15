export module engrave:describe;

import :value;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {

// How a property may be mutated through the public API.
enum struct MutationClass : loia::u8 {
    INDEPENDENT,
    STYLE_OVERRIDE,
    STRUCTURAL,
    DERIVED,
    ENCODED,
};

// One property an element type handles.
struct PropInfo {
    // The name an edit or a read uses: the property's MSCX name, or its engine name
    // when that is empty or shared with another property (all names are unique).
    loia::String name;
    ValueKind kind = ValueKind::OPAQUE;
    Unit unit = Unit::NONE;
    // The accepted MSCX tokens of an Enum kind, in TConv order.  Empty for the
    // kinds that are not enum and for the enum types whose token set is open
    // (SYMID) or composite (Align, OrnamentInterval).
    loia::Vec<loia::String> enum_tokens;
    // Declarative mutation classification; settable == (INDEPENDENT || STYLE_OVERRIDE).
    MutationClass mutation = MutationClass::DERIVED;
    // The engine's setProperty takes it, and it is not a structural property
    // (track, tick, generated, pitch, tpc) that only structural operations may change.
    bool settable = false;
    // The value propagates to the linked parts of the element.
    bool link = false;
    // "position", "text", "appearance" or "none": how the property propagates
    // between a score and its parts.
    loia::String group;
};

// One element type of the engine, named by its MSCX type name.
struct TypeInfo {
    loia::String type;         // e.g. "Note"
    loia::Vec<PropInfo> props; // sorted by name; empty for a type whose getProperty answers nothing
};

// One score style.
struct StyleInfo {
    loia::String name; // the Sid name, e.g. "pageWidth"
    ValueKind kind = ValueKind::OPAQUE;
    Unit unit = Unit::NONE;
    loia::Vec<loia::String> enum_tokens;
    Value default_value;
};

} // namespace engrave
