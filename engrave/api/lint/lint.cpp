module engrave;

import loia;
import engrave.score.dom;
import engrave.api.internal;

namespace engrave {
static Result<LintReport> lint_score(DocumentRead document, const LintOptions &options) {
    Result<const engrave::score::Score *> selected = nullptr;
    int first = 0;
    int last = -1;
    LintReport report;
    {
        engrave::score::LayoutReadBarrier barrier;
        selected = select_score(document.master, options.score.value_or(ScoreSel{}));
        if (!selected) return loia::Unexpected(selected.error());
        const auto count = static_cast<int>((*selected)->nmeasures());
        first = options.first_measure.value_or(0);
        last = options.last_measure.value_or(count - 1);
        if ((count || options.first_measure || options.last_measure) && (first < 0 || first >= count || last < first || last >= count)) {
            const bool bad_first = first < 0 || first >= count;
            return loia::Unexpected(
                Error{.code = ErrorCode::INVALID_ARGUMENT,
                      .message = "the measure range is outside the score",
                      .reason = Reason::INDEX_OUT_OF_RANGE,
                      .field = loia::String(bad_first ? "first_measure" : "last_measure"),
                      .range = IndexRange{IndexRange::Kind::MEASURE, bad_first ? first : last, static_cast<loia::usize>(count)}});
        }
        report.findings = api::source_findings(**selected, first, last);
    }
    if (options.geometry) {
        if (auto laid_out = document.ensure_layout(**selected); !laid_out) return loia::Unexpected(laid_out.error());
        auto geom = api::geometry_findings(**selected, first, last);
        report.findings.append_range(geom.as_span());
    } else {
        // Geometry checks are deferred. Clipping needs a completed audio render.
        report.skipped_rules =
            loia::Vec<LintRule>::of(LintRule::ONE_BAR_SYSTEM, LintRule::DYNAMIC_HAIRPIN_COLLISION, LintRule::LYRIC_CROWDING,
                                    LintRule::LYRIC_HYPHEN_BARLINE_COLLISION, LintRule::TUPLET_ARTICULATION_COLLISION,
                                    LintRule::INTER_SYSTEM_PROXIMITY, LintRule::AUDIO_CLIPPING);
    }
    return report;
}

Result<LintReport> Document::lint(const LintOptions &options) const { return lint_score(DocumentRead{DocAccess::impl(*this)}, options); }

Result<LintReport> Document::lint(const LintOptions &options) { return lint_score(DocumentRead{DocAccess::impl(*this)}, options); }

loia::Optional<ExportWarning> AudioRenderResult::clipping_warning() const {
    if (!clipped_samples) return loia::nullopt;
    ExportWarning warning;
    warning.code = export_warning_code::audio_clipping;
    warning.clipped_samples = clipped_samples;
    if (nonfinite_samples || !loia::is_finite(peak_sample) || peak_sample <= 0.f) {
        warning.message =
            loia::format("Post-master audio contains {} clipped or invalid samples, including {} non-finite samples. Check the mix.",
                         clipped_samples, nonfinite_samples);
    } else {
        const double peak = 20.0 * loia::log10(static_cast<double>(peak_sample));
        warning.peak_dbfs = peak;
        warning.message = loia::format("Post-master peak {:.3f} dBFS, {} samples exceeded 0 dBFS. ", peak, clipped_samples);
        warning.message +=
            float_wav ? "32-bit float WAV preserved these samples unclipped. Integer PCM or MP3 would clip." : "Reduce master_volume_db.";
    }
    return warning;
}

loia::Optional<LintFinding> clipping_finding(const AudioRenderResult &audio) {
    if (auto warning = audio.clipping_warning())
        return LintFinding{.rule = LintRule::AUDIO_CLIPPING, .severity = Severity::WARNING, .message = loia::move(warning->message)};
    return loia::nullopt;
}
} // namespace engrave
