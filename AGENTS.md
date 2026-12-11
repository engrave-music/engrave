# engrave

Independent, native, headless C++23 music engraving, rendering, and audio
playback engine library (`github.com/engrave-music/engrave`), originally forked
from MuseScore core and consumed by `engrave-mcp` as `vendor/engrave`.

## One-Engine Charter & Modernization Scope

- **Fully independent engine — zero upstream cherry-pickability constraint**:
  Do not preserve MuseScore file layouts, class hierarchies, container types,
  UTF-16 strings, or desktop abstractions for merge/cherry-pick ease. Upstream
  MuseScore is only a historical origin and occasional spec/behavior reference
  to re-implement idiomatically in our architecture. Never bulk-merge frozen
  `upstream/*` branches and never force-push `main`.
- **One owned codebase (no "old vs. modern" split)**: `engrave/`, `src/`, and
  `muse/` are all first-class owned code. Fix, simplify, replace, or delete
  legacy code directly in place instead of building adapter layers around it.
- **What to keep**: All supported input/export formats (`.mscz`/`.mscx`
  4.6–5.0, MusicXML, MIDI, MNX, Guitar Pro/PowerTab, PDF/PNG/SVG,
  WAV/FLAC/Opus/MP3), all music-notation domains, and clean MuseScore 4.6–5.0
  score interoperability.
- **What to aggressively trim and modernize**:
  - Strip desktop, GUI, and interactive leftovers (`UndoStack`/`UndoCommand`,
    interactive cursor/selection/palette, accessibility, messageboxes, UI-only
    properties, dead compat/DI layers).
  - Dissolve remaining `muse/framework/global` shims into `@loia` and keep
    production code on direct UTF-8 `loia::String`/`loia::StrView` +
    `muse::text_ops` (legacy `muse::String`, `muse::Char`, `UtfCodec`,
    `ByteArray`, all production `std::` containers, and production
    `std::unique_ptr`/`std::shared_ptr`/`std::weak_ptr` are retired in favor of
    `loia::Box`/`loia::Arc` and `OwnedPtr<T>` for pool-backed DOM nodes via
    destroying delete; UTF-16 stays isolated strictly at Win32 OS and XML/legacy
    importer ingress seams).
  - Collapse artificial adapter boundaries between `engrave/`, `muse/`, and
    `src/`.
  - All 6 phases of the One-Engine Modernization Roadmap are complete —
    `EngravingObject`/`EngravingItem` virtual hierarchies, Phase 6B layout-owned
    artifact DOM nodes, the Phase 6C dense score backbone, Phase 6D typed
    generational DOM pools & handles, and Phase 6E engine-level
    `ScoreCheckpoint` shallow pool snapshot rollback with COW
    `meta_tags_`/`automation_data_` (retiring `EditDeltaLog` +
    `RollbackSnapshot` + `MscMemoryArchive`):
    `!__is_polymorphic(EngravingObject)` (`sizeof(EngravingObject) == 48`,
    `sizeof(EngravingItem) == 136`, `sizeof(Segment) == 360`,
    `sizeof(ItemLayoutData) <= 144`, `sizeof(SourceHandle) == 16`,
    `sizeof(DomId) == 8`) with static `ElementType` dispatch tables (`105`
    concrete DOM types), C++20 destroying `operator delete` via
    `DestroyDispatch`, all `105` concrete DOM types allocated in
    `TypedDomPool<T>` via `DomPoolStore` + `LayoutDomPool`, `EIDRegister` and
    `LinkGroupPool` unified on 8 B `DomId`, 0 raw stored authored DOM pointers
    across all `105` concrete DOM classes, 38 layout-owned artifact DOM classes
    retired into owner `LayoutData` value structs, 48 B tagged `ShapeElement`,
    `PaintSortEntry` paint pipeline, `RetireScope`/`shape_borrowers_` deleted,
    value `Measure::mstaves_`, dense `MeasureBaseList` + 4 B `ticks_`, dense
    `SegmentList` + `SegmentKey`, and compact bitmask + `SmallVec`
    `Segment::elist_` + lazy `pre_appended_items_` (matching the flat
    `TrackEvents` playback architecture in [docs/playback.md](docs/playback.md)).

## Build, Toolchain & Validation

- **Toolchain**: Bazel + hermetic `xclang` (Clang 23 + bundled `libc++` +
  `compiler-rt` + `lld`, C++23, `-fno-exceptions`) targeting the Itanium ABI on
  both Windows (`x86_64-w64-mingw32`, UCRT) and Linux (`x86_64-unknown-linux-gnu`,
  glibc). Neither MSVC STL nor GCC `libstdc++` is used anywhere — never analyze,
  probe, or compile-check against host MSVC STL or `libstdc++` headers. Validate
  on both native Windows and native Linux; never use WSL.
- **Tiered parity & gates**:
  - **Pure structural/container/ownership refactors**: Must preserve all 251
    golden artifacts identically (`tests/gate.py` — `--quick` per step, full
    gate at milestones; plus `tests/integration/test_playback_dod.py` 4-dump
    identity harness for playback changes).
  - **Intentional trims, simplifications, or bugfixes**: May update goldens
    (`tests/data/golden` + `tests/data/golden/allow.json`) when musical
    fidelity, audio quality, and MuseScore 4.6–5.0 interop are verified and the
    delta is justified.
- **Module deps**: module targets take `deps`, `implementation_deps`, and
  `src_imports` from the generated `bazel/module_deps.bzl`
  (`tools/gen_module_deps.py`, from `import` lines; `tests/gate.py` runs
  `--check`). Only non-module deps are written by hand in `BUILD.bazel`.
- **Formatting & linting**: Keep owned C++ files formatted (`tools/format.py`)
  and lint-clean (`tools/lint.py`, using `clice 1.2+` for modular C++23 units).
  Keep public `engrave/modules/` interfaces (`engrave`, `engrave.fs`,
  `engrave.testing`) free of internal engine, JSON, or third-party leaks.

## Engineering Discipline

- **`loia` contracts**: Types stored in `loia::` sum types and containers must
  have `noexcept` destructors and `noexcept` move operations; binary `==`/`<`,
  custom comparators, key-equality predicates, and hashers (including lambdas)
  invoked by `loia::` containers or algorithms must be `noexcept`. See
  [docs/code-style-guide.md](docs/code-style-guide.md) and `docs/contracts.md`
  in `engrave-music/loia`.
- **Evidence**: State which claims are source-reviewed, compiled, or executed;
  never conflate them.
- **No tautologies**: Comments explain _why_ or invariants, never restate code
  or identifiers; tests check against independent expectations.
- **Documentation freshness**: Update docs in the same milestone as behavior or
  architecture changes.
- **Multi-worker & workspace hygiene**: Edit only assigned files, never revert
  other workers' changes, keep temporary worktrees under ignored `.worktrees/`,
  and place run outputs under ignored `notes/runs/`.

## Documentation Map

- Code style & modernization rules: [docs/code-style-guide.md](docs/code-style-guide.md)
- Offline audio & flat MPE playback: [docs/playback.md](docs/playback.md)
- Playback identity & perf harness: [docs/playback-harness.md](docs/playback-harness.md)
- MNX model & schema departures: [docs/mnx.md](docs/mnx.md)
- Bounded MuseScore 4.70 writer: [docs/write470.md](docs/write470.md)
- Runtime asset manifest: [docs/assets.md](docs/assets.md)
- Build, testing & CI overview: [README.md](README.md)
