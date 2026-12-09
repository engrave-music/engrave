#pragma once

#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include <engrave/engrave.h>

namespace mu::engraving {
struct EngravingObject;
struct MasterScore;
struct Measure;
struct Score;
struct Segment;
} // namespace mu::engraving

namespace engrave::harness {

template <typename... Ops>
Batch make_batch(Ops &&...ops) {
    return Batch{loia::Vec<Op>::of(Op{loia::forward<Ops>(ops)}...)};
}

// Native interop observations around a committed edit.
struct Fingerprint {
    loia::String semantic;       // semantic dump (no layout, no ids)
    loia::Vec<loia::String> ids; // "<id> <type> <score>/<tick>/<track>", sorted
    loia::u64 revision = 0;
};

Fingerprint fingerprint(Document &document);

struct OpCase {
    loia::String name;    // unique across all groups
    loia::String fixture; // a corpus file name
    loia::UniqueFn<Batch(Document &) const> make;
    loia::UniqueFn<loia::String(Document &after, const Fingerprint &before, const Fingerprint &committed) const> expect;
};

bool register_cases(loia::Span<OpCase> cases);

template <loia::usize N>
bool register_cases(OpCase (&&cases)[N]) {
    return register_cases(loia::Span<OpCase>(cases, N));
}

const loia::Vec<OpCase> &registered_cases();

loia::String run_case(Engine &engine, const OpCase &op_case, loia::StrView fixture);

// --- helpers for cases and harness tests ------------------------------------

mu::engraving::MasterScore &master_of(Document &document);
loia::Vec<mu::engraving::Score *> scores_of(Document &document);
loia::Vec<mu::engraving::Measure *> measures_of(mu::engraving::Score *score);
mu::engraving::Measure *measure_at(mu::engraving::Score *score, int index);
mu::engraving::Measure &measure_of(mu::engraving::Score &score, loia::usize index);
ElementId id_of(const mu::engraving::EngravingObject &object);
ElementId find_id(Document &document, loia::StrView type,
                  loia::Optional<loia::FnRef<bool(const mu::engraving::EngravingObject &)>> match = loia::nullopt);
ElementId nth_id(Document &document, loia::StrView type, loia::usize index);
mu::engraving::EngravingObject &element(Document &document, const ElementId &id);
Value property(Document &document, const ElementId &id, loia::StrView name);
ScoreSel excerpt(Document &document, loia::usize index);
SegmentAddress address_in(mu::engraving::Score &score, loia::usize index, loia::i32 staff, loia::i32 voice, Fraction offset);
mu::engraving::Segment &segment_of(Document &document, const SegmentAddress &address);

loia::Optional<loia::Box<Document>> open_golden(loia::StrView name);
loia::Optional<loia::Box<Document>> reopen_doc(Document &document, Format format, ScoreSel score = {}, CaptureOptions capture = {});

} // namespace engrave::harness
