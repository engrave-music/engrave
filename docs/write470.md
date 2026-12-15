# MuseScore 4.70 Export Contract

Bounded backward-compatibility writer (`ExportOptions::native_version = "4.70"` on `Format::MSCX`/`Format::MSCZ`, targeting MuseScore 4.7.0–4.7.6).

## Fail-Closed & Ordering Rules

- Any `native_version` other than `"5.00"` or `"4.70"`, or non-default `native_version` on non-`MSCX`/`MSCZ` formats, returns `ErrorCode::UNSUPPORTED` with `B470_UNSUPPORTED_TARGET`.
- `ExportOptions::fail_on_loss` (default `false`) refuses any degradation warning after planning and before serialization: `ErrorCode::UNSUPPORTED`, message `this export has warnings; use export_score_with_warnings`, the normalized plan warnings in `Error::export_warnings`, and no bytes. `Document::export_score` always sets it; `Document::export_score_with_warnings` with the default returns `{bytes, warnings}` on degradations. Unsupported features and invalid ties refuse unconditionally (no override exists).
- Every `B470_*` warning MUST carry a frozen `code`, exact `message`, and non-empty `object { kind, id }` (never anonymous).
- **Ordering**: On success, `build_write470_plan` collects degradations (`SHARED_PART`, `GROUP_BRACKET`, authored `INSTRUMENT_GROUP_NAME`, `STAVE_SHARING_LABEL`, `MASK_STYLE`, `LYRICS_STACKING_STYLE`, `PAGE_LOCK`), then `warn_active_instrument_groups` appends remaining `INSTRUMENT_GROUP_NAME` warnings. On refusal, degradations precede `B470_UNSUPPORTED_FEATURE`; an invalid tie returns early with `B470_INVALID_TIE` only.
- **Deduplication & indices**: Deduplicate identical warnings in first-occurrence order. Non-EID locators keep document-wide score indices (`0` = master, then excerpts in source order) even for single-excerpt export.
- **Cancellation & budgets**: Both planning (`CONVERTING`) and streaming XML serialization (`SERIALIZING`, 4 KiB chunks) poll `CaptureOptions::cancelled` and enforce `max_working_bytes` / `max_bytes`.

## Frozen Warning Codes

| Code | Exact Frozen Message | Object `{ kind, id }` |
| --- | --- | --- |
| `B470_SHARED_PART_DROPPED` | Shared-part mapping was removed; its staves and content were retained as ordinary parts. | `"shared_part"`, `<SharedPart-EID>` (incl. disabled) |
| `B470_STAVE_SHARING_LABEL_DROPPED` | Stave-sharing label was removed. | `"stave_sharing_label"`, `<label-EID>` |
| `B470_MASK_STYLE_DROPPED` | Score style maskSlurs was omitted. 4.70 draws without masking. | `"score"`, `<score-EID>` |
| `B470_MASK_STYLE_DROPPED` | Score style maskTies was omitted. 4.70 draws without masking. | `"score"`, `<score-EID>` |
| `B470_LYRICS_STACKING_STYLE_DROPPED` | Score style lyricsStackingOrder was omitted. 4.70 places lyrics after pedals. | `"score"`, `<score-EID>` |
| `B470_TEMPO_BEAT_UNIT_DROPPED` | Explicit tempo beat unit was omitted. Tempo and display text were retained. | `"tempo"`, `<tempo-EID>` when the display does not encode the beat |
| `B470_MMREST_DECORATION_DROPPED` | Multi-measure rest decoration was removed. | `"measure"`, `<first-measure-EID>` |
| `B470_PAGE_LOCK_DROPPED` | Page lock was removed. | `"page_lock"`, `"<start-measure-EID>..<end-measure-EID>"` |
| `B470_GROUP_BRACKET_DROPPED` | Group bracket was removed. | `"group_bracket"`, `"<start-staff-EID>:<zero-based-column>"` |
| `B470_INSTRUMENT_GROUP_NAME_DROPPED` | Instrument group-name override was removed. | `"part"`, `<part-EID>` (once per part) |
| `B470_INVALID_TIE` | Cannot write 4.70: tied notes have different pitches. | `"tie"` + EID; else nearest addressable ancestor; else `"tie"` + locator below |
| `B470_UNSUPPORTED_FEATURE` | Cannot write 4.70: the source feature has no defined downgrade. | Owning source object kind + EID |
| `B470_UNSUPPORTED_TARGET` | Cannot write the requested score version. | `"request"`, `"version:<requested value>"` |

## Tie Locator Fallback & Key Refusal Boundaries

- Never stringify an invalid-EID sentinel; fallback locator format:
  `locator:score:<s>/measure:<m>/tick:<t>/track:<k>/note:<n>/tieFor` (zero-based score/measure/note, 480 ticks/quarter, track index).
- Refuse Jianpu staves (`StaffType[@group="jianpu"]`), custom `KeySig/jianpuNumbering`, `jianpu_number` text style references, active `jianpu*` styles, active newer tremolo/chord-line properties, authored automation curves, unsupported per-element slur/tie masking, and active 5.00-only `Sid` values (all `Sid` values are exhaustively classified via `static_assert`).
- Omit `lyricsStackingOrder`. Each score or embedded excerpt with lyrics and a stacking order other than the 4.70 order (after pedals, value 0) generates `B470_LYRICS_STACKING_STYLE_DROPPED`, including the 5.00 default. Strict export refuses this layout change. Lyric text and syllables are preserved.
- Omit the score-level `maskSlurs` and `maskTies` tags. Each explicitly enabled style with matching notation generates a `B470_MASK_STYLE_DROPPED` warning for its score, including embedded excerpts. 4.70 draws these lines without masking. Strict export (`fail_on_loss: true`) refuses this visual degradation.
- Neutral feature-gated styles (`jianpu*` without Jianpu staff, `dashBarWidth == barWidth`) and dropped stave-sharing sidecar data (`StaveSharingState`, `StaveSharingChange`, `staveSharingChangeMinDistance`) are omitted without warning.
