# MNX Deliberate Schema & Importer Departures

`Engine::open` supports `Format::MNX` import (`Document::export_score` returns `ErrorCode::UNSUPPORTED` for MNX; exporter is internal/test-only). Malformed input returns `ErrorCode::INVALID_INPUT` with located diagnostics and never throws.

Deliberate departures from W3C MNX JSON Schema and `mnxdom`:

- **Strict integers**: JSON numbers with fractional or exponent parts (`4.0`, `5e-1`, `1e2`) or values outside 32-bit `int` are rejected.
- **`null` & duplicate keys**: `null` for an optional member reads as absent; duplicate object keys are rejected in both fixed objects and maps.
- **Comments/extensions & unknown fields**: `_c` and `_x` contents are skipped unchecked (and not emitted by the exporter); all other unknown members (`unevaluatedProperties: false`) are rejected.
- **Safety bounds in `build_index`**: Rejects staff numbers outside the part, `> 64` staves, non-positive denominators/multiples, fractions finer than `1/65536` or `> 2^26`, time counts outside `1..1024`, scores `> 10^6` whole notes, measure numbers `< 0` or `> 2^20`, staff positions beyond `±1024`, self-event ties, backwards slurs, tempos/repeats `< 1`, endings/MMRs past last measure, `> 16` dots, sub-beams outside parent beam or across parts, octaves beyond `±20`, `diatonicDelta` beyond `±7`, keys beyond `±30` fifths, transposition `> 70` steps, and rationals requiring `> 31`-bit terms.
- **Importer semantics**: Measure repeats discard covered measure contents; unrepresentable tuplets import events without the tuplet; gaps split into multiple rests; ottavas ending at measure end without a local time signature use the active time signature (default 4/4).
