#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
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

inline std::string to_std(loia::StrView text) { return std::string(text.data(), text.size()); }

inline std::string to_std(const loia::String &text) { return std::string(text.data(), text.size()); }

template <typename... Ops>
Batch make_batch(Ops &&...ops) {
    return Batch{loia::Vec<Op>::of(Op{loia::forward<Ops>(ops)}...)};
}

// Native interop observations around a committed edit.
struct Fingerprint {
    std::string semantic;         // semantic dump (no layout, no ids)
    std::vector<std::string> ids; // "<id> <type> <score>/<tick>/<track>", sorted
    std::uint64_t revision = 0;
};

Fingerprint fingerprint(Document &document);

struct OpCase {
    std::string name;    // unique across all groups
    std::string fixture; // a corpus file name
    loia::UniqueFn<Batch(Document &) const> make;
    loia::UniqueFn<std::string(Document &after, const Fingerprint &before, const Fingerprint &committed) const> expect;
};

bool register_cases(loia::Span<OpCase> cases);

template <size_t N>
bool register_cases(OpCase (&&cases)[N]) {
    return register_cases(loia::Span<OpCase>(cases, N));
}

const std::vector<OpCase> &registered_cases();

std::string run_case(Engine &engine, const OpCase &op_case, loia::StrView fixture);

// --- helpers for cases and harness tests ------------------------------------

mu::engraving::MasterScore &master_of(Document &document);
std::vector<mu::engraving::Score *> scores_of(Document &document);
std::vector<mu::engraving::Measure *> measures_of(mu::engraving::Score *score);
mu::engraving::Measure *measure_at(mu::engraving::Score *score, int index);
mu::engraving::Measure &measure_of(mu::engraving::Score &score, std::size_t index);
ElementId id_of(const mu::engraving::EngravingObject &object);
ElementId find_id(Document &document, std::string_view type,
                  loia::Optional<loia::FnRef<bool(const mu::engraving::EngravingObject &)>> match = loia::nullopt);
ElementId nth_id(Document &document, std::string_view type, std::size_t index);
mu::engraving::EngravingObject &element(Document &document, const ElementId &id);
Value property(Document &document, const ElementId &id, std::string_view name);
ScoreSel excerpt(Document &document, std::size_t index);
SegmentAddress address_in(mu::engraving::Score &score, std::size_t index, std::int32_t staff, std::int32_t voice, Fraction offset);
mu::engraving::Segment &segment_of(Document &document, const SegmentAddress &address);

loia::Optional<loia::Box<Document>> open_golden(std::string_view name);
loia::Optional<loia::Box<Document>> reopen_doc(Document &document, Format format, ScoreSel score = {}, CaptureOptions capture = {});

} // namespace engrave::harness
