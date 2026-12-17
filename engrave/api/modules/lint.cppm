export module engrave:lint;

import :audio;
import :error;
import :handle;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {
enum struct LintRule : loia::u8 {
    VISIBLE_REST_IN_EMPTY_VOICE,
    CHORD_SYMBOL_UNPARSED,
    CHORD_SYMBOL_DUPLICATE,
    AUDIO_CLIPPING,
    ONE_BAR_SYSTEM,
    DYNAMIC_HAIRPIN_COLLISION,
    LYRIC_CROWDING
};

struct LintFinding {
    LintRule rule;
    Severity severity;
    Position at;
    loia::Optional<Position> end;
    loia::Vec<ElementId> elements;
    loia::String message;
};

struct LintOptions {
    bool geometry = false;
    loia::Optional<ScoreSel> score;
    loia::Optional<loia::i32> first_measure;
    loia::Optional<loia::i32> last_measure;
};

struct LintReport {
    loia::Vec<LintFinding> findings;
    loia::Vec<LintRule> skipped_rules;
};

loia::Optional<LintFinding> clipping_finding(const AudioRenderResult &audio);
} // namespace engrave
