// SPDX-License-Identifier: GPL-3.0-only
export module engrave.test_score;

import loia;
import engrave;
import engrave.engraving.dom;
import engrave.test_json;

// Test-only score inspection, JSON metadata/position builders, semantic dump,
// and excerpt generation/listing helpers.
export namespace engrave::runtime {

struct ExcerptInfo {
    int id = 0;
    loia::String title;
    loia::Vec<loia::String> part_ids;
    loia::usize pages = 0;
};

// Adds one excerpt per visible part when the score has no excerpts yet.
// Returns true only when excerpts were added. Existing excerpts, including
// excerpts loaded from a file, are left untouched, so repeated calls are
// idempotent. Returns INVALID_ARGUMENT when score is null.
engrave::Result<bool> generate_score_excerpts(engrave::score::MasterScore *score);

// Lists excerpts in MasterScore::excerpts() order. "pages" is the excerpt
// score's current layout page count (0 when that score has no layout). This
// never generates excerpts. Returns INVALID_ARGUMENT when score is null.
engrave::Result<loia::Vec<ExcerptInfo>> list_score_excerpts(engrave::score::MasterScore *score);

// One audio/instrument track descriptor supplied by the caller. IDs must name
// an existing InstrumentTrackId in the score; this layer never derives names
// or resource metadata from the score's Parts.
struct MetadataTrack {
    loia::String part_id;
    loia::String instrument_id;
    loia::String type;
    loia::String name;
    loia::Optional<loia::String> sound_id;
    loia::Optional<loia::String> category;
    loia::Optional<loia::String> vendor;
};

// Audio stem descriptor and mix state for metadata track export.
// Fields match upstream TrackAudioOutputParams; volumeDb is the upstream
// volume_db_t value in decibels [-120..24].
struct ScoreMetadataTrack {
    loia::i64 track_id = 0;
    loia::String part_id;
    loia::String instrument_id;
    // Part name and instrument/track name; a chord-symbol pseudo track has
    // chord_symbols == true and its mixer title as name.
    loia::String part_name;
    loia::String name;
    bool chord_symbols = false;
    double volume_db = 0.0;
    double balance = 0.0;
    bool solo = false;
    bool muted = false;
    bool force_mute = false;
};

// Emits score metadata with "tracks" populated from the score's actual tracks
// (via score_audio_track_info) in deterministic score order. The base overload
// has no audiosettings.json context, so it reports neutral output values and
// marks chord-symbol pseudo tracks muted. Returns an empty object when score
// is null.
Json score_metadata(engrave::score::Score *score);

// Emits score metadata with "tracks" populated from explicit track descriptors and
// mix parameters. Returns an empty object when score is null.
Json score_metadata(engrave::score::Score *score, loia::Span<const ScoreMetadataTrack> tracks);

// Same JSON as score_metadata(score), with "tracks" built from the supplied
// descriptors. Every descriptor must reference an existing part in score and
// an instrument ID owned by that part; duplicate (part, instrument) pairs are
// rejected. Tracks are emitted sorted by numeric part ID and then instrument
// ID, using mu::engraving::InstrumentTrackId ordering.
//
// soundId and category are omitted when absent and also when they equal name,
// matching upstream. vendor is emitted only when supplied and type is not
// "fluid_soundfont"; the Fluid type omits it even if one was supplied, as
// upstream does. Values are copied from the descriptors, never synthesized.
//
// Returns INVALID_ARGUMENT for a malformed/unknown part ID, an unknown
// instrument ID, a duplicate pair, or non-empty tracks with a null score.
// Excerpts are handled as documented for the base overload.
engrave::Result<Json> score_metadata(engrave::score::Score *score, loia::Span<const MetadataTrack> tracks);

// Upstream webmscore titleFilenameSafe(), converted to UTF-8 loia::String:
//   title.replace(/[\s<>:{}"/\\|?*~.\0\cA-\cZ]+/g, '_')
// Runs of matching characters become one '_'. JS whitespace covers ASCII
// whitespace plus U+00A0, U+1680, U+2000..U+200A, U+2028, U+2029, U+202F,
// U+205F, U+3000 and U+FEFF. Matching is by Unicode code point, not UTF-8
// byte. Returns an empty string when score is null.
loia::String score_title_filename_safe(const engrave::score::Score *score);

// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// Layout coordinates use the upstream 1200-DPI units; event times are milliseconds.
// Requires a laid-out score and execution on its owner thread. IDs are local to this result.
engrave::Result<Json> score_positions(engrave::score::Score *score, bool segments);

// Format-independent semantic dump of a score (musical content).
// Walks the in-memory DOM, not a serialized file, so the dump stays comparable
// across MSCX format versions (4.70 inline spanners vs 5.00 SpannerMap). It
// records musical content only: no layout, positions, styles or EIDs. Staff
// and track numbers are zero-based and score-global. Elements flagged
// generated (layout-created header clefs, courtesy signatures) are skipped.
// Requires the owner thread; the score is not modified, except that
// repeatList() is rebuilt with repeats expanded.
Json semantic_dump(engrave::score::MasterScore *score);

} // namespace engrave::runtime
