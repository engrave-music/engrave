#include "engrave/src/score/score_positions.h"

#include <iostream>
#include <stdexcept>

#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/engravingproject.h"

namespace {
void expect(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

void check_on_page(const music::Json &data) {
    const auto &page_size = music::json_at(data, "pageSize");
    const double width = music::json_as<double>(music::json_at(page_size, "width"));
    const double height = music::json_as<double>(music::json_at(page_size, "height"));
    for (const auto &element : music::json_at(data, "elements").elements()) {
        const double x = music::json_as<double>(music::json_at(element, "x"));
        const double y = music::json_as<double>(music::json_at(element, "y"));
        expect(music::json_as<double>(music::json_at(element, "sx")) > 0 && music::json_as<double>(music::json_at(element, "sy")) > 0,
               "Position element has zero width or height");
        expect(x >= 0 && x < width && y >= 0 && y < height, "Position element lies outside the page");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 2) throw std::invalid_argument("Usage: score_positions_test ASSETS");
        music::EngineContext context(argv[1]);
        const auto project = music::load_native_score(context, R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)",
                                                      "musicxml")
                                 .value();
        auto *score = project->master_score();
        // Loading no longer lays out; positions are a geometry consumer.
        score->ensure_layout();
        for (bool expanded : {false, true}) {
            for (bool segments : {false, true}) {
                score->set_expand_repeats(expanded);
                const auto data = music::score_positions(score, segments);
                expect(score->expand_repeats() == expanded, "Position query changed repeat setting");
                expect(music::json_at(data, "elements").size() == 1 && music::json_at(data, "events").size() == 2,
                       "Position query failed to expand the repeat");
            }
        }
        // MusicXML multiple-rest turns on the multi-measure-rest style and sets
        // the break flags, matching upstream layout and PositionJsonWriter.
        const auto mmrest = music::load_native_score(context, R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1">
<measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
<measure-style><multiple-rest>4</multiple-rest></measure-style>
</attributes><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="2"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="3"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="4"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="5"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
</part></score-partwise>)",
                                                     "musicxml")
                                .value();
        auto *mm_score = mmrest->master_score();
        mm_score->ensure_layout(); // multi-measure rests are display topology built by layout
        auto *mm_first = mm_score->first_measure_mm();
        expect(mm_first && mm_first->is_mm_rest() && mm_first->mm_rest_count() == 4,
               "MusicXML multiple-rest was not imported as a multi-measure rest");
        auto *mm_next = mm_first->next_measure_mm();
        expect(mm_next && !mm_next->is_mm_rest() && !mm_next->next_measure_mm(),
               "Multi-measure rest did not cover the four underlying measures");
        // Upstream PositionJsonWriter iterates firstMeasureMM/nextMeasureMM, so a
        // four-measure rest contributes one element at its start, not four.
        const auto mm_measures = music::score_positions(mm_score, false);
        expect(music::json_at(mm_measures, "elements").size() == 2 && music::json_at(mm_measures, "events").size() == 2,
               "Measure positions did not follow upstream multi-measure rest iteration");
        expect(music::json_as<int>(music::json_at(music::json_at(mm_measures, "events")[0], "position")) == 0 &&
                   music::json_as<int>(music::json_at(music::json_at(mm_measures, "events")[1], "position")) == 8000,
               "Measure positions do not span the multi-measure rest in milliseconds");
        check_on_page(mm_measures);
        const auto mm_segments = music::score_positions(mm_score, true);
        expect(music::json_at(mm_segments, "elements").size() == 2 && music::json_at(mm_segments, "events").size() == 2,
               "Segment positions did not follow upstream multi-measure rest iteration");
        expect(music::json_as<int>(music::json_at(music::json_at(mm_segments, "events")[0], "position")) == 0 &&
                   music::json_as<int>(music::json_at(music::json_at(mm_segments, "events")[1], "position")) == 8000,
               "Segment positions do not span the multi-measure rest in milliseconds");
        check_on_page(mm_segments);
        bool rejected = false;
        try {
            music::score_positions(nullptr, false);
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        expect(rejected, "Null score was accepted");
        std::cout << "Position queries leave both initial repeat settings unchanged; multi-measure rests"
                     " follow upstream measure iteration and span their playback time\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
