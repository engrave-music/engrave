# Code Style Guide

This is a concise code style guide for the `engrave` engine. Contributors and agents should follow these guidelines across `engrave/`, `src/`, and `muse/` unless there is a compelling reason to deviate.

If not specified here, follow the style of clean `@loia`/data-oriented code nearby (not inherited MuseScore patterns). Build, formatting, linting, and test commands live in [README.md](../README.md) and [AGENTS.md](../AGENTS.md), not in this guide.

## Naming

Enforced by [.clang-tidy](../.clang-tidy):

- Types (`struct`, `enum`, `union`): `CamelCase`.
- Functions, methods, parameters, variables, and struct fields: `lower_case` (no `m_` prefix; avoid trailing `_` on public/plain data fields, while trailing `_` is permitted for private implementation fields per `.clang-tidy`).
- Enum constants: `UPPER_CASE`.
- Short uppercase template parameters or domain acronyms (`T`, `ID`) are fine.

## Basic Types

Prefer the concise fixed-width and pointer-sized aliases from `<loia/types.h>` (compiler built-in aliases with zero `<cstdint>` or `<cstddef>` include; also re-exported by `<loia/traits.h>` and `loia::types`):

```cpp
#include <loia/types.h>

// Fixed-width, pointer-sized, and floating-point aliases in namespace loia (and loia::types):
// loia::i8, loia::i16, loia::i32, loia::i64
// loia::u8, loia::u16, loia::u32, loia::u64
// loia::isize, loia::usize, loia::iptr, loia::uptr
// loia::f32, loia::f64
```

Use `engrave-music/loia` (`@loia`, `<loia/...>`) across headers and implementations to avoid pulling heavy `libc++` headers (`<array>`, `<string_view>`, `<utility>`, `<type_traits>`, `<concepts>`, `<functional>`, `<algorithm>`, `<span>`, `<optional>`, `<expected>`, `<variant>`, `<tuple>`, `<vector>`, `<deque>`, `<string>`, `<memory>`, `<atomic>`, `<random>`, `<limits>`, `<format>`, `<charconv>`, `<bit>`, `<bitset>`, `<cctype>`, `<cmath>`, `<cstring>`, `<cstdint>`, `<thread>`, `<mutex>`, `<condition_variable>`, `<chrono>`):

- Views & sum types: `loia::StrView` (`npos`-free; `find*`/`rfind*` return `loia::Optional<loia::usize>`), `loia::Span`, `loia::Array`, `loia::Optional` (including `loia::Optional<T&>` and niche-optimized `loia::Optional<loia::Box<T>>` / `loia::Optional<loia::FnRef<Sig>>`), `loia::Expected` (including `loia::Expected<T&, E>`; check `Optional<bool>` and `Expected<bool, E>` explicitly via `.has_value()` / `.is_ok()`), `loia::Variant`, `loia::Tuple`, non-null `loia::FnRef`, `loia::Pair`, `loia::Defer`.
- Owned containers & pointers: `loia::Vec<T>` (1.5× growth, `Vec::filled(count, val)`, `realloc`/`memmove` fast paths via `loia::TriviallyRelocatable<T>`), `loia::SmallVec<T, N>` (non-self-referential inline storage), `loia::Ring<T>` (circular deque), `loia::String` (24-byte non-self-referential SSO, `npos`-free, `String::repeated(ch, count)` / `append_repeated` / `assign_repeated`), non-null deep-`const` `loia::Box<T>` (use 8-byte niche `loia::Optional<loia::Box<T>>` when nullable and `loia::move(b).into_raw()` to release), `loia::Arc<T>` / `loia::Weak<T>`, backed by the centralized link-time allocator seam (`<loia/alloc.h>`).
- Bits, ASCII, formatting, charconv & concurrency: `<loia/bit.h>` (`loia::popcount`, `loia::countr_zero`, etc.), `<loia/bitset.h>` (`loia::BitSet<N>` with `find_first`/`find_next`), `<loia/ascii.h>` (`loia::to_ascii_lower`, `loia::is_ascii_digit`, `loia::is_ascii_space`, etc.), `loia::format` / `loia::format_to` / `loia::StrBuf` (`consteval`-checked `<loia/fmt.h>`), locale-independent `<loia/charconv.h>` (`loia::from_chars` / `loia::from_chars_prefix` / `loia::from_chars_hex*` / `loia::to_chars` / `loia::append_chars` for radix `[2, 36]` integers, IEEE-754 decimal/scientific floats with shortest round-trip and `loia::FloatFormat::{General, Fixed, Scientific}`, and C99 hex floats), `loia::Atomic<T>`, data-owning `loia::Mutex<T>` (or `loia::Mutex<void>`) with `loia::MutexGuard<T>`, predicate-required `loia::CondVar`, `loia::OnceFlag`/`loia::call_once`, auto-joining `loia::Thread` with built-in `loia::StopToken` (and `loia::Thread::spawn_detached`), and `loia::Duration`/`loia::SteadyClock`/`loia::SystemClock`/`loia::SystemTime`.
- **UTF-8 everywhere**: Use UTF-8 `loia::String`, `loia::StrView`, and `muse::text_ops` across engine internals (legacy `muse::String`, `muse::Char`, `UtfCodec`, and `textscan.h` are retired); never add `std::string` or `std::u16string` usage. External UTF-16 belongs strictly at Win32 OS boundaries (already isolated in `<loia/fs.h>`) and XML/legacy-importer ingress decoding.
- Public `engrave/include/engrave/` headers use `@loia` (`loia::String`, `loia::StrView`, `loia::Vec`, `loia::Span`, `loia::u8`, `loia::Optional`, `loia::Expected`, `loia::Variant`, `loia::Tuple`, `loia::Box`, `<engrave/fn.h>`, `<engrave/fs.h>`) with no JSON, third-party container, or engine-internal leaks.

### `loia` Contracts

Code using `@loia` types, containers, or algorithms must follow `loia`'s compile-time value and callable contracts (see `docs/contracts.md` in `engrave-music/loia`):

- **Nothrow destructors & moves**: Stored types must have `noexcept` destructors and `noexcept` move operations (`NothrowMoveOrImmovable` / `NothrowRelocatable`). When declaring a copy constructor or copy assignment operator, explicitly `= default` (or mark `noexcept`) the move operations so implicit moves are not suppressed.
- **Nothrow comparisons, comparators, hashers, and equality**: All `==`/`<` operators on elements or keys, custom `Compare`/`Hash`/`KeyEqual` functors (including transparent overloads), function-pointer comparators (`bool (*)(K, K) noexcept`), and comparator/equality lambdas passed to `loia::sort`, `loia::stable_sort`, `loia::lower_bound`, `loia::upper_bound`, `loia::equal`, `loia::unique`, `BTree*`, `Flat*`, or `Hash*` must be `noexcept`. Unary predicates (`find_if`, `erase_if`, `retain`), visitors, monadic callbacks, constructors, and copies may still throw. Where a comparison itself must throw (e.g., cooperative write-budget polling), use an explicit loop or local helper.
- **Recursive types & explicit-category `operator<=>`**: Spell `noexcept` explicitly on defaulted recursive comparisons (`bool operator==(const Node &) const noexcept = default;`). `loia` omits `operator<=>` / `<compare>`, so never write `auto operator<=>(...) = default;` on structs holding `loia::` members — specify the explicit ordering category (`std::strong_ordering`, etc.) and `noexcept`.
- **Composite associative keys**: Prefer `loia::Pair<A, B>` (or a struct with `noexcept` comparisons) over `std::pair<A, B>`.

## Structs and Data Layout

Always use `struct`, do not use `class` for custom types. This avoids `public:` boilerplate in struct definitions and inheritance lists.

- **Separate data from behavior**: Keep data as plain `struct` definitions with free functions or focused systems rather than monolithic stateful OOP hierarchies.
- **Owned value semantics**: Value types own their data. Do not add copy-on-write wrappers, reference-counted buffers, or `std::shared_ptr` ownership graphs where single ownership (`loia::Box<T>`) or flat storage works. Avoid copies on hot paths by passing views (`loia::StrView`, `loia::Span`) or references.
- **Data-oriented layout, relocatability, and typed pools**: Prefer homogeneous contiguous typed pools (`loia::Vec<T>`, `loia::SmallVec<T, N>`, or `muse::SlabPool` when pointer stability is required) referenced by compact integer indices, spans, or tagged handles — over both pointer-chasing node graphs and heterogeneous polymorphic arrays (`loia::Vec<loia::Variant<...>>` or `loia::Vec<loia::Box<loia::Dyn<...>>>`). Plain Rule-of-Zero aggregates automatically propagate `loia::TriviallyRelocatable<T>` from their fields; custom non-self-referential owning types can opt in safely via `using trivially_relocatable_self = MyType;` or specializing `loia::IsTriviallyRelocatable<MyType>`.

## Polymorphism and Callables

Never introduce `virtual` functions, abstract base classes, or vtable hierarchies. Pick the mechanism that matches how the code varies and keep compile-time coupling bounded:

- **Typed pools + handles (default for domain entities)**: When the type set is small and known and objects live in collections, store each concrete type in its own pool and reference heterogeneous sequences via compact handles rather than storing type-erased objects.
- **Behavioral polymorphism via `<loia/dyn.h>`**: Use macro-free fat-pointer traits (`loia::DynRef<[const] Trait>`, `loia::Box<loia::Dyn<Trait>>`, and their 16-byte niche `loia::Optional<...>` specializations) only for open behavioral seams where the trait contract is stable and adding new implementations should keep consumers decoupled (such as `AudioEncoder` codecs). Do not store owning `loia::Box<loia::Dyn<...>>` objects in heterogeneous data arrays, and isolate `<loia/dyn.h>` to seam headers rather than pulling it into ubiquitous core headers.
- **Closed sum types via `loia::Variant`**: Use `loia::Variant` only for genuine sum-type payloads where the set of alternatives is small and closed and callers mainly add new operations (such as wire DTOs, command/AST nodes, or small cold metadata unions). Avoid `loia::Vec<loia::Variant<...>>` for hot-path or large domain stores, and avoid pulling wide variants into widely included headers because every consumer inherits all alternative definitions.
- **Single-signature callables**:
  - **Non-storing inline callbacks**: When a callback does not cross a compilation boundary and is not stored, prefer a template parameter (`template <class Fn>`).
  - **Non-owning synchronous callbacks**: Use non-null `loia::FnRef<Sig>` (`<loia/fn.h>`) internally or `engrave::FnRef<Sig>` (`<engrave/fn.h>`) in public APIs — a 16-byte trivially copyable view with zero heap allocation. Wrap optional callbacks in 16-byte niche-optimized `loia::Optional<loia::FnRef<Sig>> = loia::nullopt`.
  - **Owning stored callbacks**: Use `loia::UniqueFn<Sig, InlineBytes>` (`<loia/unique_fn.h>`, supporting `R(Args...) [const | &&] [noexcept]` with configurable inline SBO) instead of `std::function`. Public `engrave/include/engrave/` headers rely only on `@loia` (including `<engrave/fn.h>` and `<engrave/fs.h>`, backed by `<loia/path.h>`, `<loia/fs.h>`, `<loia/io_error.h>`) and `<compare>` — never `std::function`, `<filesystem>`, `<system_error>`, `<cstdio>`, JSON, or third-party container headers. Prefer `<loia/path.h>`, `<loia/fs.h>`, `<loia/env.h>`, and `<loia/io.h>` for path, filesystem, environment, and stdout/stderr I/O.

## Containers and JSON

- **No node-based associative containers**: Do not use `std::map`, `std::unordered_map`, `std::set`, `std::unordered_set`, `std::multimap`, or `std::multiset`. Use `@loia` containers directly (with thin internal vocabulary headers under `muse/framework/global/` only where noted):
  - `loia::HashMap`, `loia::HashSet`, `loia::SegmentedHashMap`, `loia::SegmentedHashSet`, and `loia::Hash` (`<loia/hash_map.h>`, `<loia/hash.h>`) for lookup-only data (`loia::String` and `std::string` keys support transparent `loia::StrView` lookup; use `Segmented*` when references or pointers must survive insertion).
  - `loia::BTreeMap`, `loia::BTreeSet`, `loia::BTreeMultiMap`, `loia::BTreeMultiSet` (`<loia/btree.h>`) for large or dynamically mutated ordered containers (`BTreeMap` provides aliasing-safe `insert_or_assign` and transparent lookup).
  - `loia::FlatMap` and `loia::FlatSet` (`<loia/flat_set.h>`) for small or monotonically built ordered data.
  - `muse::SlabPool` (`"global/slab_pool.h"`, backed by `loia::Vec<loia::Box<Chunk>>`) for pointer-stable homogeneous typed pools indexed by compact `uint32_t` slots with re-entrant `detach`/`finish_destroy` teardown and ASan slot poisoning.
- **JSON via `<loia/json.h>` and `<loia/json_reflect.h>`**: Prefer reflected structs (`loia::from_json` / `loia::to_json`, `JsonMeta`, `JsonNullPolicy::Reject` / `json_reject_null`, `JsonEnum`, `JsonCodec`, `JsonNullable`) for typed wire and schema models (such as MNX), total `loia::JsonRef` (`try_*`, `try_int<T>`, `*_or`, `elements()`, `members()`) for dynamic or lenient DOM access, and streaming `loia::JsonReader` / `loia::JsonWriter` for selective partial reads or archive serialization (prefer zero-copy `JsonReader::read_string_view`, `next_object_key_view`, and `next_object_key_view_with_offset` with a reusable scratch `loia::String` when strings or keys are inspected transiently rather than owned). Public `engrave/include/engrave/` headers must not expose any JSON or reflection header.
- **No Boost**: Do not introduce Boost dependencies.

## Headers

Use `#pragma once` (never `#ifndef` include guards). Group includes in the following order, separated by blank lines:

```cpp
// 1. Interface header of the current .cpp file
#include "sniff.h"

// 2. Standard library headers
#include <cassert>

// 3. Third-party headers
#include <loia/algo.h>
#include <loia/ascii.h>
#include <loia/dyn.h>
#include <loia/hash_map.h>
#include <loia/json.h>
#include <loia/str_view.h>

// 4. Project headers (muse/..., engraving/..., engrave/...)
#include "global/io/buffer.h"
#include "global/serialization/xmlstreamreader.h"
```

- **No translation-unit-local entities in headers**: Namespace-scope functions and variables in headers are `inline` (`inline constexpr` for constants), never `static`, and headers never open an anonymous namespace. Internal linkage in a header is a TU-local exposure that blocks C++ modules.
- **Casts travel with the type**: A `to_<type>()` downcast is defined right after its type in that type's header as a `static_cast`. Code that casts includes the type's header; a header that would need an include cycle for it defines the accessor out of line instead.
- **No late definitions**: Do not define a member of one type at the bottom of another type's header to dodge include order. Move the body to a `.cpp` or make the dependency explicit. DOM handles resolve through `resolve_dom_handle()` (`infrastructure/dompoolstore.h`), which needs neither `Score` nor a leaf type to be complete.

## Unused Values, Assertions, and Error Handling

- **Unused values**: Mark intentionally unused parameters/variables with `[[maybe_unused]]`. Discard `[[nodiscard]]` return values explicitly with `loia::ignore = expr;`, never `(void)` casts.
- **Assertions and panic**: Use `<cassert>` `assert(...)` for internal preconditions checked in debug builds, `loia::unreachable()` (`<loia/utility.h>`) for impossible branches, and small local `check(condition, message)` / `panic(message)` helpers for invariants that must stay checked in release builds.
- **Error handling**: Distinguish the 3 kinds of failures by asking who can act on the failure:
  - **Expected failures** (invalid arguments, malformed score/JSON input, unknown IDs, resource limits, and OS/filesystem failures on caller-supplied paths or runtime caches): the immediate caller acts on it — return `loia::Expected` (`Result<T>` / `loia::IoResult<T>`), never throw.
  - **Rare failures** (unmigrated deep engine internals or store limits where no result channel exists and only a distant recovery boundary can handle the failure): throw a runtime exception.
  - **Fatal failures** (owner-thread or global-invariant corruption): no caller can recover — terminate or panic.

## Redundancy and Comments

- **No redundant or dead paths**: Every branch must be reachable. When replacing an old path, migrate all callers and delete the old path in the same change.
- **Comments**: Default to self-explanatory names and zero tautological comments. Add a comment only to explain a non-obvious _why_, an un-enforced invariant, or an external platform/library quirk. Do not add section-banner comments or comments that narrate git history.

## Python Test Boundaries

- Shared test helpers live only in the `engrave_testing` package; executable scripts under `tests/integration/` never import other `test_*` scripts.

## Concurrency in Tests

Tests for concurrent code must be deterministic and coordinate via observable state transitions (events, barriers, condition variables, atomics, futures), never `sleep` or wall-clock timing assumptions.

## Commit Messages

Format commit headlines as `<type>(<scope>): <subject>` (omitting type or scope when not applicable), with an optional bulleted body separated by a blank line:

```text
refactor(render): align cairo painter pen transform with upstream geometry

- Updates pen scaling logic to account for current staff magnification.
- Normalizes point coordinate transformations before rasterization.
- Verifies visual output against golden rendering baselines.
```

## Legacy Code Modernization (One Engine)

`engrave/`, `src/`, and `muse/` are one owned codebase with **zero upstream MuseScore cherry-pickability constraint**. Inherited MuseScore pointer-chasing DOM classes still exist under `src/` and `muse/` only as technical debt awaiting cleanup — never treat them as an off-limits "old engine" layer to wrap around.

- Fix, simplify, replace, or delete legacy code directly in place rather than accumulating adapters in `engrave/`.
- Aggressively strip desktop/UI/interactive leftovers (`UndoStack`/`UndoCommand`, cursor/selection/palette, accessibility, messageboxes, UI-only properties, single-implementation DI interfaces, dead compat paths).
- Dissolve remaining `muse/framework/global` shims into `@loia` and keep production code on direct UTF-8 `loia::String`/`StrView` + `loia::Box`/`loia::Arc`. All 6 phases of the One-Engine Modernization Roadmap are complete: production `std::` containers, `std::unique_ptr`/`std::shared_ptr`/`std::weak_ptr`, `EngravingObject`/`EngravingItem` virtual hierarchies, 38 Phase 6B layout-owned artifact DOM classes, and `EditDeltaLog`/`RollbackSnapshot`/`MscMemoryArchive` are retired; Phase 6C dense score backbone, Phase 6D typed generational DOM pools & handles, and Phase 6E engine-level `ScoreCheckpoint` shallow pool snapshot rollback with COW `meta_tags_`/`automation_data_` are complete (`!__is_polymorphic(EngravingObject)` with `sizeof(EngravingObject) == 48`, `sizeof(EngravingItem) == 136`, `sizeof(Segment) == 360`, `sizeof(ItemLayoutData) <= 144`, `sizeof(SourceHandle) == 16`, `sizeof(DomId) == 8`, all `105` concrete DOM types in `TypedDomPool<T>` via `DomPoolStore` + `LayoutDomPool`, static `ElementType` dispatch tables, C++20 destroying `operator delete` via `DestroyDispatch`, `EIDRegister` & `LinkGroupPool` unified on 8 B `DomId`, 0 raw stored authored DOM pointers across all `105` concrete DOM classes, value-struct owner `LayoutData`, 48 B tagged `ShapeElement`, `PaintSortEntry` pipeline, `RetireScope`/`shape_borrowers_` deleted, value `Measure::mstaves_`, dense `MeasureBaseList` + 4 B `ticks_`, dense `SegmentList` + `SegmentKey`, compact bitmask + `SmallVec` `Segment::elist_` + lazy `pre_appended_items_`, and `OwnedPtr<T>` for pool-backed DOM nodes via destroying delete — matching the flat playback/audio pipeline in [playback.md](playback.md)).
- **Tiered parity**: Pure structural, container, and ownership refactors must preserve all golden artifacts identically via `tests/gate.py` and `test_playback_dod.py`. Intentional trims, simplifications, or bugfixes may update goldens when musical fidelity, audio quality, and MuseScore 4.6–5.0 interop are verified and justified.
- While `EngravingObject` still remains in use under `src/engraving/`, every `EngravingObject` subclass must stay non-polymorphic (`!__is_polymorphic(T)`), keep `alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__`, and keep `DECLARE_CLASSOF` / `item_type_allows` and the static `ElementType` dispatch tables (`ElementTypeTraits`, `DestroyDispatch`, etc.) in sync with `EngravingObject::type()` (`const ElementType type_`).
