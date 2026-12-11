# engrave

Independent headless C++23 music engraving, rendering, and audio playback engine (`vendor/engrave` submodule of `engrave-mcp`).

## Judgment Calls & Non-Mechanical Rules

- **Zero upstream cherry-pickability constraint**: `engrave/`, `src/`, and `muse/` are one owned codebase. Fix, simplify, or delete legacy code in place instead of adding wrapper layers; never bulk-merge `upstream/*` or force-push `main`.
- **Native `xclang` only**: Validate on native Windows/Linux via Bazel (`xclang` Clang 23, Itanium ABI, `-fno-exceptions -fno-rtti`); never use WSL or probe host MSVC STL/`libstdc++`.
- **C++23 module P1779 `inline`**: Member functions defined inside a struct body in a `.cppm` interface are not implicitly `inline`. Mark short hot accessors/trivial getters `inline` explicitly in `.cppm` files. Keep `to_<type>()` casts beside their type and avoid late definitions across partitions.
- **Tiered golden parity**: Pure structural refactors must preserve all 251 golden artifacts identically (`tests/gate.py --quick` per step, full gate at milestones). Intentional trims or bugfixes may update `tests/data/golden` + `allow.json` once musical fidelity and MuseScore 4.6–5.0 interop are verified.
- **Checks**: `tools/format.py`, `tools/lint.py`, `tools/check_repo_rules.py`, `tools/gen_module_deps.py --check` (never hand-edit generated `bazel/module_deps.bzl`).

## Domain Contracts

- MuseScore 4.70 compatibility export contract: [docs/write470.md](docs/write470.md)
- Audio render threading invariants & musical precedence rules: [docs/playback.md](docs/playback.md)
- MNX deliberate schema departures: [docs/mnx.md](docs/mnx.md)
