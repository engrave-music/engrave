// Engine state that must not leak between documents or exports in one process.
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.engraving.dom;
import engrave.test_core;

using namespace read_test;

namespace {

loia::String input_file(loia::StrView name) { return engrave::fs::join(engrave::test::source_root(), "tests/data/inputs", name); }

loia::Vec<int> chord_list_ids(engrave::Document &document) {
    loia::Vec<int> ids;
    for (const auto &entry : *static_cast<const engrave::score::Score &>(master_of(document)).chord_list()) ids.push_back(entry.first);
    return ids;
}

loia::Vec<loia::String> divisions_of(loia::Span<const loia::u8> bytes) {
    const loia::StrView text = as_text(bytes);
    constexpr loia::StrView open = "<divisions>";
    loia::Vec<loia::String> result;
    for (auto at = text.find(open); at; at = text.find(open, *at + 1)) {
        const loia::usize start = *at + open.size();
        const auto end = text.find('<', start);
        if (!end) break;
        result.push_back(loia::String(text.substr(start, *end - start)));
    }
    return result;
}

} // namespace

TEST("ProcessState/ChordListPrivateIdsDoNotDependOnEarlierDocuments") {
    // An unknown chord name makes the reader generate a description with a private id.
    loia::String text = read_text(input_file("harmony-display.mscx"));
    replace_first(text, "<name>dim</name>", "<name>dimadd#11omit5</name>");
    const auto open = [&] { return g_engine->open(as_bytes(text), {.format = engrave::Format::MSCX}); };

    loia::Vec<int> first_ids;
    {
        auto first = open();
        REQUIRE(first, "{}", first.error().message);
        first_ids = chord_list_ids(**first);
        CHECK(loia::any_of(first_ids.begin(), first_ids.end(), [](int id) { return id < 0; }));

        // Opening another document while the first is alive, and again after both
        // are gone, yields the same ids: the counter belongs to each ChordList.
        auto second = open();
        REQUIRE(second, "{}", second.error().message);
        CHECK(chord_list_ids(**second) == first_ids);
    }
    auto third = open();
    REQUIRE(third, "{}", third.error().message);
    CHECK(chord_list_ids(**third) == first_ids);
}

TEST("ProcessState/MusicXmlDivisionsDoNotLeakBetweenExports") {
    // Whole rests only need divisions 1; the tuplet score needs a larger value.
    auto simple = open_path(input_file("harmony-display.mscx"));
    REQUIRE(simple);
    auto tuplets = open_path(input_file("golden/layout_elements.mscx"));
    REQUIRE(tuplets);
    const auto export_divisions = [](engrave::Document &document) {
        auto bytes = document.export_score({.format = engrave::Format::MUSIC_XML});
        return bytes ? divisions_of(*bytes) : loia::Vec<loia::String>{};
    };

    const auto simple_alone = export_divisions(**simple);
    REQUIRE(!simple_alone.empty());
    const auto tuplets_first = export_divisions(**tuplets);
    REQUIRE(!tuplets_first.empty());
    CHECK(tuplets_first != simple_alone);
    CHECK(export_divisions(**simple) == simple_alone);
    CHECK(export_divisions(**tuplets) == tuplets_first);
}
