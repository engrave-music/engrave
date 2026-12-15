// SPDX-License-Identifier: GPL-3.0-only
export module engrave.internal:handles;

import loia;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;

export namespace engrave {

// Element handles: what an id is worth, who gets one, and how a client finds the
// element it names. The public types are in <engrave/handle.h>; this is the
// library's own use of them (open, create, restore, commit, the edit batch).
//
// Two facts drive the design:
//   - an id is assigned by the writer, so only what the writer stores survives a
//     save, a reopen or a snapshot restore;
//   - the register lives on the master score, so it is the only place an id can be
//     looked up, and an entry that is not reachable from the document is stale.
// What an element's id is worth after the score is saved and reopened.
enum struct IdClass {
    PERSISTED, // written into the score and restored on open; the walk hands it out
    LAYOUT,    // created by layout; it has no id in the file and none is handed out
    ADDRESS,   // no id at all; reached through an Address
    SESSION,   // the file may carry an id, but layout or a read rebuilds the object,
               // so the walk never hands one out
};

IdClass id_class(const mu::engraving::EngravingObject &object);
// Whether the walk gives this object an id: a persisted type that the writer
// stores, and that layout does not rebuild.
bool takes_id(const mu::engraving::EngravingObject &object);

mu::engraving::EID to_engine(const ElementId &id);
ElementId from_engine(const mu::engraving::EID &id);

// Gives every live object an id where one is due and missing, and drops the id of every
// object that is no longer part of the document. It preserves the revision, so it
// runs after open, create, restore and commit alike.
void assign_missing_ids(mu::engraving::MasterScore &score);

// Where an element sits: the score it belongs to, its tick and its track. An
// operation that recreates an element leaves all three as they were, which is what
// separates a replacement from a removal.
using Placement = mu::engraving::IdPlacement;

struct LiveId {
    ElementId id;
    mu::engraving::EngravingObject *object = nullptr;
    Placement placement;
};

// The objects of the document that carry an id of their own, sorted by id.
loia::Vec<LiveId> live_ids(mu::engraving::MasterScore &score);
// Every object of the document, in one stable order: per score (master first, then
// the excerpts) the score, its parts, its staves, then the elements. Layout objects
// and segments are included; each object appears once.
loia::Vec<mu::engraving::EngravingObject *> document_objects(mu::engraving::MasterScore &score);

// The score a selection names: the master, or one of its excerpts. NotFound when no
// excerpt has the id, InvalidArgument when the id names something else.
Result<mu::engraving::Score *> select_score(mu::engraving::MasterScore &master, const ScoreSel &selection);
// The selection that names a score of the document: unset for the master, the score's
// id for an excerpt.
ScoreSel selection_of(const mu::engraving::Score &score);

// The ids an edit created, dropped, and dropped in place of a new one.
struct IdDiff {
    loia::Vec<ElementId> created;
    loia::Vec<ElementId> removed;  // gone, with nothing new where it was
    loia::Vec<ElementId> replaced; // gone, and a new id sits at the same place
};

IdDiff batch_id_diff(mu::engraving::MasterScore &score);
IdDiff diff_ids(loia::Span<const LiveId> before, loia::Span<const LiveId> after);

// The object an id or an address names, and whether it may be edited. Pages,
// systems and spanner segments may not: layout rebuilds them.
struct Resolved {
    mu::engraving::EngravingObject *object = nullptr;
    bool writable = true;
};

struct ResolvedSpannerSegment {
    mu::engraving::Spanner *spanner = nullptr;
    loia::u32 index = 0;
    mu::engraving::ElementType segment_type = mu::engraving::ElementType::INVALID;
};

// NotFound when no element has the id, StaleHandle when one has it but is no
// longer part of the document. A segment address resolves to the segment; staff
// and voice select the element inside it. ID lookup checks the document's handle
// table; it does not enumerate or repair source objects.
Result<Resolved> resolve(mu::engraving::MasterScore &score, const ElementId &id);
Result<Resolved> resolve(mu::engraving::MasterScore &score, const Address &address);
Result<ResolvedSpannerSegment> resolve_spanner_segment(mu::engraving::MasterScore &score, const SpannerSegmentAddress &address);

loia::Optional<mu::engraving::Fraction> to_reduced_engine_fraction(Fraction value);
Result<void> validate_segment_address(const SegmentAddress &address);
Result<mu::engraving::Measure *> segment_measure(mu::engraving::MasterScore &master, const SegmentAddress &address);
mu::engraving::Segment *find_segment(mu::engraving::Measure &measure, const SegmentAddress &address, bool *ambiguous = nullptr);
Error missing_segment(const SegmentAddress &address);

// Whether an object still hangs off one of the document's scores. Weaker than
// resolve(): an element on a hidden staff is in the score but outside the walk that
// assign_missing_ids uses. Detached objects stay alive until batch cleanup.
bool in_score(mu::engraving::MasterScore &score, const mu::engraving::EngravingObject *object);
// The id or the address that names this object, when it has one.
loia::Optional<Address> address_of(const mu::engraving::EngravingObject &object);
// The warnings the reader's id repairs deserve: a malformed id was ignored, or a
// duplicate was given a fresh one. Empty when the input had neither.
loia::Vec<Diagnostic> id_repairs(mu::engraving::MasterScore &score);

// The index of the excerpt the selection names, or -1 for the master score, as
// the audio driver names it. NotFound, StaleHandle and InvalidArgument as
// select_score reports them.
Result<int> excerpt_id_of(mu::engraving::MasterScore &master, const ScoreSel &selection);

} // namespace engrave
