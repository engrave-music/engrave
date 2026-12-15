<div align="center">
  <picture>
    <source
      media="(prefers-color-scheme: dark)"
      srcset="https://raw.githubusercontent.com/engrave-music/.github/main/assets/logo/engrave-music-dark-framed.svg"
    />
    <source
      media="(prefers-color-scheme: light)"
      srcset="https://raw.githubusercontent.com/engrave-music/.github/main/assets/logo/engrave-music-light-framed.svg"
    />
    <img
      alt="engrave"
      src="https://raw.githubusercontent.com/engrave-music/.github/main/assets/logo/engrave-music-light-framed.svg"
      width="128"
    />
  </picture>

  <h1>engrave</h1>

  <p>Native, headless C++23 music engraving, rendering, and audio synthesis engine.</p>

  <p>
    <a href="https://github.com/engrave-music/engrave/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/engrave-music/engrave/actions/workflows/ci.yml/badge.svg" /></a>
    <a href="LICENSE.txt"><img alt="License: GPL-3.0-only" src="https://img.shields.io/badge/License-GPL--3.0--only-blue.svg" /></a>
    <img alt="C++23" src="https://img.shields.io/badge/C%2B%2B-23-00599C.svg" />
    <img alt="Bazel" src="https://img.shields.io/badge/Build-Bazel-43A047.svg" />
    <img alt="Platform: Windows | Linux" src="https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-555555.svg" />
  </p>

  <p>
    <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
  </p>
</div>

`engrave` is a native, headless C++ score engine library providing core music notation, layout, engraving, rendering, import/export, and audio synthesis capabilities. It is built with [Bazel](https://bazel.build/) and a hermetic Clang 23 (`xclang`) toolchain targeting the Itanium ABI across Windows (MinGW/UCRT) and Linux.

The library serves as the core engraving and playback engine for the [`engrave-mcp`](https://github.com/engrave-music/engrave-mcp) Model Context Protocol (MCP) host.

## Relationship to MuseScore

`engrave` is an independent headless engraving and playback engine originally forked from MuseScore core (derived from MuseScore 5.0 development).

- **Historical Origin**: Forked from upstream MuseScore commit `32f0a26e5b`, with the MuseScore framework (commit `da3885cb`) absorbed into `engrave/base/` and `engrave/audio/`. `engrave` now evolves independently with no upstream code-compatibility or cherry-pickability constraint, while preserving MuseScore 4.6–5.0 `.mscz`/`.mscx` file interoperability.
- The library omits the desktop interface, interactive widgets, and cloud services.
- **Attribution & Disclaimer**: `engrave` acknowledges original copyright and contributions from MuseScore Limited and the MuseScore community. It is an independent library project and is not affiliated with, endorsed by, or maintained by MuseScore or Muse Group.

## Supported Formats

Capabilities can be queried programmatically via `Engine::capabilities()`.

### Input Formats

- **MuseScore**: `.mscz` (compressed archive) and `.mscx` (uncompressed XML), versions 4.60 to 5.00. Files prior to 4.60 (`mscVersion < 460`) return `ErrorCode::UNSUPPORTED`; versions above 5.00 (`mscVersion > 500`) are rejected.
- **MusicXML**: Uncompressed `.musicxml` / `.xml` and compressed `.mxl`.
- **MIDI**: Standard MIDI Files (`.mid`, `.midi`, `.kar`).
- **Guitar Pro**: Guitar Pro 1–7 (`.gtp`, `.gp3`, `.gp4`, `.gp5`, `.gpx`, `.gp`, `.gp6`, `.gp7`) and PowerTab (`.ptb`).
- **MNX**: W3C MNX JSON (schema 27; import only in the public API — see [docs/mnx.md](docs/mnx.md)).

### Export Formats

- **Score Files** (`Document::export_score`, `Document::export_score_with_warnings`):
  - **MuseScore**: `.mscz` and `.mscx` (default native version `"5.00"`). A bounded compatibility writer is available for version `"4.70"` (interoperable with MuseScore 4.7.0–4.7.6; see [docs/write470.md](docs/write470.md)).
  - **MusicXML**: Uncompressed MusicXML and compressed `.mxl`.
  - **MIDI**: Standard MIDI File, with configurable repeat expansion and RPN controls.
  - **Excerpt Export**: Export an individual linked part or excerpt as a standalone score via `ExportOptions::score`.
- **Visual Rendering** (`Document::render` via Cairo):
  - **PDF**: Multi-page vector document.
  - **PNG**: High-resolution raster images per page (36 to 1200 DPI; transparent or score-styled background), with parallel multi-page PNG encoding when multiple audio/worker threads are enabled.
  - **SVG**: Scalable vector graphics per page.
  - Layout always uses pages; native `layoutMode` values are preserved on read/write.
  - Inclusive page range selection (`first_page` to `last_page`), cooperative cancellation (`RenderOptions::cancelled`), and streaming byte budgets (`RenderOptions::max_bytes`).
- **Audio Synthesis** (`Document::render_audio` and two-phase `Document::prepare_audio` + `PreparedAudio::run` via FluidSynth):
  - Encoders: **WAV** (16, 24, 32-bit float), **FLAC** (16, 24-bit), **Opus** (Ogg container, 48 kHz), **MP3** (`bitrate_kbps` defaults to 128 kbps, 32–512 kbps, for both Opus and MP3).
  - Multi-track mixing: Per-track volume (dB), stereo pan/balance, mute, solo, and SoundFont selection.
  - Reverb: Aux send/return with Muse Reverb DSP.
  - Output paths: `Document::render_audio` streams encoded bytes chunk-by-chunk to a caller-supplied `ByteSink`; `Document::prepare_audio` + `PreparedAudio::run` decouples owner-thread score setup from off-owner-thread direct-to-file synthesis and encoding.
- **Geometry & Query**:
  - `Document::outline`, `Document::query`, and `Document::get`: Structural inspection of score metadata, elements, and properties via stable typed handles.
  - `Document::read_music`: Bar-aligned musical windows including notes, rhythms, signatures, expressive markings, and spanners.
  - `Document::positions`: Exact 1200-DPI layout units for page-local measure/segment bounding boxes and repeat-expanded playback event positions.

## Building

`engrave` uses [Bazel](https://bazel.build/) (pinned in `.bazelversion`) with a hermetic Clang 23 (`xclang`) C++23 `-fno-exceptions -fno-rtti` toolchain across Windows and Linux (targeting the Itanium ABI on Windows via `@xclang//platforms:x86_64-w64-mingw32`, UCRT). `bazel/engrave.bazelrc` resolves `xclang` and third-party Bzlmod modules from `https://raw.githubusercontent.com/engrave-music/bazel-registry/main` ahead of the Bazel Central Registry (`https://bcr.bazel.build/`).

### Prerequisites

- **Bazelisk** (or Bazel matching `.bazelversion`)
- **Python** 3 and **Git** (for asset installation and manifest verification)
- **[Pixi](https://pixi.sh/)** (optional, for running `engrave_output_test`'s runtime-font tests): pins `font-ttf-ubuntu` in `pixi.toml` / `pixi.lock`.

All C/C++ third-party dependencies (Cairo, FreeType, libpng, pixman, zlib, FluidSynth, stb_vorbis, loia, HarfBuzz, libflac, LAME, libopus, libopusenc, pugixml, GoogleTest) are statically linked Bzlmod modules pinned in `MODULE.bazel` from `engrave-music/bazel-registry` / BCR. `@loia` (`import loia.json;` / `import loia.reflect;`) is the engine's only JSON library.

### Runtime & Link Model

Non-sanitizer profiles (`release`, `dist`, `debug`, `releasedbg`) link with `-nostdlib++ --unwindlib=none` and `engrave/base/runtime/cxxabi_shim.cpp` (`//:cxxabi_shim`, propagated transitively by `//:engrave_api`), resulting in zero `libc++`, `libc++abi`, or `libunwind` runtime dependencies:

- **Allocation & OOM**: `cxxabi_shim` provides weak replaceable global `operator new`/`delete` overloads backed by `malloc`/`free` and `_aligned_malloc`/`posix_memalign`. Under `-fno-exceptions`, the default `operator new` traps on OOM and nothrow overloads delegate to the base overloads to preserve 1:1 allocator pairing for partial replacements (embedders needing custom nothrow OOM recovery replace the nothrow overloads as well).
- **Thread-local exit ordering (Linux)**: PIE builds resolve glibc 2.18+ `__cxa_thread_atexit_impl` at load time, preserving TLS-before-static shutdown order. The `pthread_key_create` + `__cxa_atexit` fallback applies only to glibc 2.17 / non-PIE static executables (where main-thread TLS destructors interleave with `__cxa_atexit` statics and DSO unload is unsupported). Windows uses MinGW's `libmingw32.a(tls_atexit.o)`.
- **Sanitizer carve-outs**: `--config=asan` links `xclang`'s prebuilt `asan/libc++.a` + `libunwind` (compiling `cxxabi_shim.cpp` out); `--config=tsan` links `libclang_rt.tsan*` + `libunwind` for TSan-aware `__cxa_guard_*` and `operator new`/`delete`.
- **Static-link embedders**: `//:engrave` assumes `-nostdlib++` linking; embedders linking against a standard C++ runtime (`libc++`/`libstdc++`) must account for `//:cxxabi_shim`'s non-weak `__cxa_guard_*`, `__cxa_pure_virtual`, and (on Linux) `__cxa_thread_atexit` definitions.

### Build Commands (Windows and Linux)

```bash
bazelisk build --config=release //:engrave
```

### Configuration Flags

- `--config=<release|dist|debug|releasedbg|asan|tsan>`: Select optimization/debug/sanitizer profile (`bazel/engrave.bazelrc`).
- `--//bazel:playback_harness=true`: Enable opt-in playback capture instrumentation (`ENGRAVE_PLAYBACK_HARNESS`).

The `asan` profile enables ASan and fatal UBSan on Linux and Windows x86-64. ASan enables LSan on Linux x86-64; Windows x86-64 has no LSan support. The `tsan` profile enables ThreadSanitizer on glibc Linux and macOS only (Windows targets reject `--features=tsan`) and is mutually exclusive with `asan`.

## Asset Installation

Runtime assets (SMuFL music fonts, text fonts, instrument templates, engraving styles, and MPE profiles) are installed using `tools/install_assets.py`. The installer reads committed Git blobs to preserve exact bytes regardless of local line-ending settings.

```bash
# Install assets to a target directory
python tools/install_assets.py <destination_dir>

# Verify installed files against the pinned manifest (engrave/assets.json)
python tools/install_assets.py <destination_dir> --verify
```

Pass `<destination_dir>` to `EngineOptions::resources` when initializing the engine.

## Public API

Public C++23 module interfaces live under `engrave/api/modules/` (exported by `//:engrave` and `//:engrave_fs`):

- `engrave.cppm` (`export module engrave;`): Primary public module umbrella re-exporting all `:engine`, `:document`, `:output`, `:audio`, `:edit`, `:ops`, `:query`, `:music`, `:music_text`, `:handle`, `:fn`, `:value`, `:describe`, `:export_warning`, `:error`, and `:version` partitions.
- `engine.cppm` (`engrave:engine`): `Engine` runtime lifecycle, font registration, SoundFont configuration, and document creation/opening.
- `document.cppm` (`engrave:document`): `Document` operations: layout, editing (`edit`, `write_phrase`), atomic rollback and named in-memory snapshots (`EditMode::Atomic`, `checkpoint`, `restore_checkpoint`, `drop_checkpoint`), rendering, audio synthesis (`render_audio`, `prepare_audio`), export, positions, music readback (`read_music`), and queries (`outline`, `query`, `get`).
- `output.cppm` (`engrave:output`): Export and render options (`ExportOptions`, `RenderOptions`, formats) and the in-capture export progress probe (`ExportProgress`, `export_progress()`).
- `audio.cppm` (`engrave:audio`): Audio rendering options, mixer parameters, track selection, format settings, and two-phase render handles (`AudioOptions`, `AudioFormat`, `AudioRenderResult`, `ByteSink`, `PreparedAudio`).
- `edit.cppm` (`engrave:edit`): Batch score edit operation variant and result types (`Op`, `Batch`, `OpResult`, `BatchRejection`, `EditResult`) for atomic or prefix execution.
- `ops.cppm` (`engrave:ops`): Typed batch edit operation groups (measures, notes, parts, property, spanners, text, phrase).
- `query.cppm` (`engrave:query`): Score inspection, element handles, and property queries.
- `music.cppm` (`engrave:music`): Structured musical window (notes, typed marks and lines) and phrase-entry types (`MusicRange`, `MusicWindow`, `MeasureMusic`, `Mark`, `Phrase`, `PhraseLane`).
- `music_text.cppm` (`engrave:music_text`): Text forms of the same music: the phrase codec (`parse_phrase`, `print_phrase`, `to_phrase`), the window printer (`print_window`), pitch, fraction and grace tokens, and the mark vocabulary (`mark_vocabulary`).
- `handle.cppm` (`engrave:handle`): Document-scoped `ElementId` values, score/layout addresses (`ScoreSel`, `SegmentAddress`, `PageAddress`, `SystemAddress`, `SpannerSegmentAddress`), and edit references (`OpRef`, `MeasureIndex`, `StaffIndex`, `RelativePosition`, `Ref`, `EditAddress`, `EntryAddress`).
- `fn.cppm` (`engrave:fn`): Non-owning callable reference (`FnRef<Sig>`) used for synchronous callback parameters (e.g., `ByteSink`, cancellation hooks).
- `fs.cppm` (`export module engrave.fs;`): Pure-UTF-8, zero-exception filesystem, path, and streaming file facade (`engrave::fs::*`, `File`, `engrave::fs::Error` / `loia::IoError`, Windows `WideString` helpers) re-exported directly from `@loia`.
- `value.cppm` (`engrave:value`): Typed property and style values (`Value`, `ValueKind`, `Unit`, `Fraction`, `Point`, `Size`, `Color`, `Enum`, `Transposition`).
- `describe.cppm` (`engrave:describe`): Element type, property, and style catalogue descriptors (`PropInfo`, `TypeInfo`, `StyleInfo`).
- `export_warning.cppm` (`engrave:export_warning`): Structured warnings emitted by compatibility exporters.
- `error.cppm` (`engrave:error`): Error codes (`ErrorCode`) and `Result<T>` monadic wrapper.
- `version.cppm` (`engrave:version`): Engine version information.

### Execution Model and Lifecycle Rules

The engine operates on a single dedicated owner thread per process for DOM access, with detached audio execution and internal DOM-free worker threads (see `engrave/api/modules/engine.cppm`, `engrave/api/modules/audio.cppm`, and [docs/playback.md](docs/playback.md)):

- **One Active Runtime Per Process**: `Engine::create()` validates options and returns `ErrorCode::UNSUPPORTED` while an Engine or its Documents are active. Documents remain usable on the original thread after their Engine is destroyed. Once the Engine and its last Document are destroyed, the process can create another Engine. Initialization failures also allow retries.
- **Owner Thread Affiliation**: Every `Engine` and `Document` call (including `Document::prepare_audio()`) must occur on the thread that created the engine; calling from another thread aborts.
- **Prepared Audio & Internal Workers**: `Document::prepare_audio()` detaches from `Document` on the owner thread; `PreparedAudio::run()` and `~PreparedAudio()` may run on any thread while the owner serves other requests. At most one audio render may be active per `Engine` (a concurrent `prepare_audio` or `render_audio` returns `ErrorCode::RESOURCE_LIMIT`). Every `PreparedAudio` must be destroyed before destroying the last `Engine`/`Document`, or teardown aborts. Inside a render, `EngineOptions::audio_threads` / `ENGRAVE_AUDIO_THREADS` fans out DOM-free per-track synthesis, async audio encoding, and multi-page PNG encoding onto internal worker threads.

## Testing

### Test Layout

- `tests/integration/`: Standalone executable integration test scripts (`test_assets.py`, `test_excerpts.py`, `test_engine_audio.py`, `test_archives.py`, `test_upstream_gtest.py`, `test_playback_dod.py`). Run directly; never imported as Python modules.
- `tests/engrave_testing/`: Shared helper package (`golden`, `paths`, `public_output`, `dependencies`, `inventory`, `links`, `export_formats`, `playback_harness`, etc.).
- `tests/gate.py`: Public C++ boundary gate runner.
- `tests/data/`: Golden baselines, test inputs, and platform allow-lists (`tests/data/golden/allow.json`).

### Building Test Binaries

```bash
bazelisk build --config=release //:engine_tests
```

### Running the Public Boundary Gate

`tests/gate.py` builds and runs the public API, import, playback, and adapter suites, asset verification, MNX schema validation, independent semantic checks, and indexed public-output comparisons (`gate-inventory.json` selects the 251 master API artifacts from the verified platform index).

```bash
python tools/install_assets.py .runtime/assets
python tests/gate.py --build-dir build/gate --assets .runtime/assets --soundfont /path/to/FluidR3Mono_GM.sf3 --output notes/runs/gate
```

Key options and environment requirements:

- **Fresh output directory**: Always pass a new `--output` directory under `notes/runs/<name>` (never `.runtime/`, which holds runtime assets only).
- **Quick vs. full**: `--quick` skips the `engine-audio` corpus check for faster per-step verification; run without `--quick` at milestones and engine bumps.
- `--no-audio` runs the SoundFont-free gate, including 226 indexed outputs across 25 fixtures. Add `--goldens-only` to run just the manifest check and comparison.
- **Build and caches**: The gate builds with Bazel (`xclang`) and installs `--pixi-manifest` (default: `pixi.toml`) if needed for Ubuntu test font fixtures. Staging copies the binaries the build event protocol reports into `--build-dir`, keeps an existing copy only when its SHA-256 matches, and fails when a reported output is missing or an `engine_tests` binary is not staged. `--skip-build` reuses binaries already staged in `--build-dir` (the `engrave-mcp` wrapper uses this by default). `--repo-cache` and `--disk-cache` select Bazel cache directories (default: `build/.bazel_repo_cache` and `build/.bazel_disk_cache`).
- **Fixture root**: No checkout path is compiled into test binaries. They read fixtures from `ENGRAVE_TEST_SOURCE_ROOT` (the gate and CI export it), else the `bazel run` workspace, else the first engine checkout (or host checkout's `vendor/engrave`) above the executable or working directory. `engraving_playback_tests` takes `--engraving-data`/`ENGRAVING_TESTS_DATA_ROOT` or searches the same way.
- **Persistent Bazel JVM for Windows agent sessions**: Register `tools/bazel_server_mcp.py` (stdlib-only stdio MCP server exposing `bazel_server_start` and `bazel_server_status`, with `--warm` background keepalive and `--project NAME=PATH` / `--config projects.json` mapping) in your IDE/agent MCP config so the Bazel JVM stays warm outside per-command Windows Job Objects.
- **Standalone Python environment**: In a fork-only checkout, create a Python 3.13 venv and install pinned dependencies plus `engrave_testing` in editable mode:
  ```bash
  python -m venv .venv
  .venv/bin/python -m pip install -r tests/requirements.txt
  .venv/bin/python -m pip install -e .
  ```
  (Windows: `.venv/Scripts/python.exe`). All normalization/validation dependencies match the host `pixi.lock` pins (`jsonschema 4.26.0`, `numpy 2.5.4`, `soundfile 0.14.0`, `Pillow 13.0.0`, `PyMuPDF 2.0`, `psutil 7.2.2`); the gate rejects mismatched versions (PyMuPDF 2.1 alters normalized PDF bytes). Linux also requires system DejaVu fonts (for example `fonts-dejavu-core`).

### Running a Single Fork Test Script Directly

With `engrave-testing` installed via `pip install -e .`, run scripts directly. Without an editable install, prepend `tests` and `tools` to `PYTHONPATH`:

```bash
PYTHONPATH="tests:tools${PYTHONPATH:+:$PYTHONPATH}" python tests/integration/test_assets.py --binary build/gate/assets_test --assets .runtime/assets --font /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf --soundfont /path/to/FluidR3Mono_GM.sf3 --output notes/runs/test-assets
```

```powershell
$env:PYTHONPATH = "tests;tools;$env:PYTHONPATH"
python tests/integration/test_assets.py --binary build/gate/assets_test.exe --assets .runtime/assets --font C:/Windows/Fonts/arial.ttf --soundfont /path/to/FluidR3Mono_GM.sf3 --output notes/runs/test-assets
```

### Continuous Integration

`.github/workflows/ci.yml` runs on pushes to `main`, pull requests, and manual dispatch:

- **`python-checks`**: Installs `tests/requirements.txt` and `pip install -e .`, then runs `tools/test_install_assets.py`, `tools/test_gen_pid_support.py`, `tools/gen_pid_support.py --check`, `tools/test_bazel_server_mcp.py`, `tools/test_prune_bazel_cache.py`, `tests/test_gate.py`, and `tools/mnx_codegen.py --check`.
- **`build-test`** builds release unit tests and `example_embedder` on Windows and Linux with Bazel and hermetic `xclang`. It verifies runtime assets, then runs `cxxabi_partial_override_test` (weak allocator overload pairing), `engrave_core_tests`, `engrave_output_test` (with `tests/data/engine_audio/sine.sf2` and a generated second sine SoundFont), the MNX schema check, both upstream GTest suites, and the SoundFont-free golden comparison.
- **`asan`** runs four shards of `engrave_core_tests`, two shards of `engrave_output_test` (with the two sine SoundFonts), the MNX schema check, both upstream GTest suites, and the SoundFont-free golden probes on Linux with ASan, LSan, and UBSan (`--config=asan`).
- **`tsan`** runs two shards of `engrave_output_test` (with the two sine SoundFonts and `engrave_output_probe`) on Linux with ThreadSanitizer (`--config=tsan`), covering parallel audio synthesis, async encoding, background `PreparedAudio::run`, and multi-page PNG encoding. Each sanitizer job uses a disk cache key distinct from release.
- The full gate with audio goldens and the audio corpus are manual milestone checks.

## Documentation and Style Tools

- [docs/playback.md](docs/playback.md): Audio render threading invariants and deliberate musical precedence rules.
- [docs/mnx.md](docs/mnx.md): Deliberate MNX schema and importer departures.
- [docs/write470.md](docs/write470.md): Bounded MuseScore 4.70 compatibility export contract.

Style tools use `clang-format` / `clang-tidy` 23.1.4 on `PATH`. From an enclosing `engrave-mcp` checkout, generate the compilation database with `pixi run compdb` and lint the engine from the host root with `pixi run lint -- --engine`. In a standalone fork checkout (with `compile_commands.json` at the fork root or under `build/<profile>/`), run from the fork root:

```bash
python tools/format.py --check .
python tools/lint.py .
python tools/setup_hooks.py
```

Modular units are linted through a scoped clice configuration written to `clice.local.toml` under `.clice` for the run, so a standalone checkout needs no `clice.toml`; do not add one, since clice would then isolate the engine from an enclosing host project. `.bazelignore` keeps Bazel and `tools/gen_module_deps.py` out of `build/`, `.pixi/`, `.runtime/`, and worktrees. The installed pre-commit hook checks staged blobs without modifying the index. Naming lint checks compiled owned translation units and rejects empty selections and `--fix`. Third-party directories are excluded.

## License

`engrave` is free software licensed under the **GNU General Public License version 3.0 (GPLv3)**. See [LICENSE.txt](LICENSE.txt).

Bundled font families and third-party components are licensed under their respective terms (including GNU FreeFont with embedding exception, MScore with font exception, SIL Open Font License 1.1, LGPL 2.1, MIT, and BSD). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the complete attribution and license inventory.
