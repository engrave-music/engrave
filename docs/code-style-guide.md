# Code Style Guide

This is a concise code style guide for the `engrave` engine fork. Contributors and agents should follow these guidelines unless there is a compelling reason to deviate.

If not specified here, follow the style of modern refactored code nearby. Build, formatting, linting, and test commands live in [README.md](../README.md), not in this guide.

## Naming

Enforced by [.clang-tidy](../.clang-tidy):

- Types (`struct`, `enum`, `union`): `CamelCase`.
- Functions, methods, parameters, variables, and struct fields: `lower_case` (no `m_` prefix; avoid trailing `_` on public/plain data fields, while trailing `_` is permitted for private implementation fields per `.clang-tidy`).
- Enum constants: `UPPER_CASE`.
- Short uppercase template parameters or domain acronyms (`T`, `ID`) are fine.

## Basic Types

Prefer the concise fixed-width and pointer-sized aliases from `<base/types.h>` (compiler built-in aliases with zero `<cstdint>` or `<cstddef>` include; also re-exported by `<base/traits.h>` and `base::types`):

```cpp
#include <base/types.h>

// Fixed-width, pointer-sized, and floating-point aliases in namespace base (and base::types):
// base::i8, base::i16, base::i32, base::i64
// base::u8, base::u16, base::u32, base::u64
// base::isize, base::usize, base::iptr, base::uptr
// base::f32, base::f64
```

Use `engrave-music/base` (`@base`, `<base/...>`) across headers and implementations to avoid pulling heavy `libc++` headers (`<array>`, `<string_view>`, `<utility>`, `<type_traits>`, `<concepts>`, `<functional>`, `<algorithm>`, `<span>`, `<optional>`, `<expected>`, `<vector>`, `<string>`, `<memory>`, `<format>`, `<charconv>`, `<cstdint>`, `<thread>`, `<mutex>`, `<condition_variable>`, `<chrono>`):

- Views & sum types: `base::StrView` (`npos`-free; `find*`/`rfind*` return `base::Optional<base::usize>`), `base::Span`, `base::Array`, `base::Optional` (including `base::Optional<T&>` and niche-optimized `base::Optional<base::Box<T>>` / `base::Optional<base::FnRef<Sig>>`), `base::Expected` (including `base::Expected<T&, E>`; check `Optional<bool>` and `Expected<bool, E>` explicitly via `.has_value()` / `.is_ok()`), non-null `base::FnRef`, `base::Pair`, `base::Defer`.
- Owned containers & pointers: `base::Vec<T>` (1.5× growth, `Vec::filled(count, val)`, `realloc`/`memmove` fast paths via `base::TriviallyRelocatable<T>`), `base::SmallVec<T, N>` (non-self-referential inline storage), `base::String` (24-byte non-self-referential SSO, `npos`-free, `String::repeated(ch, count)` / `append_repeated` / `assign_repeated`), non-null deep-`const` `base::Box<T>` (use 8-byte niche `base::Optional<base::Box<T>>` when nullable and `base::move(b).into_raw()` to release), backed by the centralized link-time allocator seam (`<base/alloc.h>`).
- Formatting, charconv & concurrency: `base::format` / `base::format_to` / `base::StrBuf` (`consteval`-checked `<base/fmt.h>`), locale-independent `<base/charconv.h>` (`base::from_chars` / `base::from_chars_prefix` / `base::to_chars` / `base::append_chars` for radix `[2, 36]` integers and IEEE-754 floats with shortest round-trip and `base::FloatFormat::{General, Fixed, Scientific}`; keep `<charconv>` only for C99 hex floats in `muse::String::to_double` / `muse::AsciiStringView::to_double`), data-owning `base::Mutex<T>` (or `base::Mutex<void>`) with `base::MutexGuard<T>`, predicate-required `base::CondVar`, `base::OnceFlag`/`base::call_once`, auto-joining `base::Thread` with built-in `base::StopToken` (and `base::Thread::spawn_detached`), and `base::Duration`/`base::SteadyClock`/`base::SystemClock`/`base::SystemTime`.
- Public `engrave/include/engrave/` headers use `@base` (`base::String`, `base::StrView`, `base::Vec`, `base::Span`, `base::u8`, `base::Optional`, `base::Expected`, `base::Box`, `<engrave/fn.h>`, `<engrave/fs.h>`) with no JSON, third-party container, or engine-internal leaks.

## Structs and Data Layout

Always use `struct`, do not use `class` for custom types. This avoids `public:` boilerplate in struct definitions and inheritance lists.

- **Separate data from behavior**: Keep data as plain `struct` definitions with free functions or focused systems rather than monolithic stateful OOP hierarchies.
- **Owned value semantics**: Value types own their data. Do not add copy-on-write wrappers, reference-counted buffers, or `std::shared_ptr` ownership graphs where single ownership (`base::Box<T>`) or flat storage works. Avoid copies on hot paths by passing views (`base::StrView`, `base::Span`) or references.
- **Data-oriented layout, relocatability, and typed pools**: Prefer homogeneous contiguous typed pools (`base::Vec<T>`, `base::SmallVec<T, N>`, or `muse::SlabPool` when pointer stability is required) referenced by compact integer indices, spans, or tagged handles — over both pointer-chasing node graphs and heterogeneous polymorphic arrays (`std::vector<std::variant<...>>` or `std::vector<dyn::Box<...>>`). Plain Rule-of-Zero aggregates automatically propagate `base::TriviallyRelocatable<T>` from their fields; custom non-self-referential owning types can opt in safely via `using trivially_relocatable_self = MyType;` or specializing `base::IsTriviallyRelocatable<MyType>`.

## Polymorphism and Callables

Never introduce `virtual` functions, abstract base classes, or vtable hierarchies. Pick the mechanism that matches how the code varies and keep compile-time coupling bounded:

- **Typed pools + handles (default for domain entities)**: When the type set is small and known and objects live in collections, store each concrete type in its own pool and reference heterogeneous sequences via compact handles rather than storing type-erased objects.
- **Behavioral polymorphism via `dyn`**: Use `dyn::Box<Trait>` or `dyn::SmallBox<Trait, N>` from `<dyn/dyn.h>` only for open behavioral seams where the trait contract is stable and adding new implementations should keep consumers decoupled (such as `AudioEncoder` codecs). Do not store owning `dyn::Box` objects in heterogeneous data arrays, and isolate `<dyn/dyn.h>` to seam headers rather than pulling it into ubiquitous core headers.
- **Closed sum types via `std::variant`**: Use `std::variant` only for genuine sum-type payloads where the set of alternatives is small and closed and callers mainly add new operations (such as wire DTOs, command/AST nodes, or small cold metadata unions). Avoid `std::vector<std::variant<...>>` for hot-path or large domain stores, and avoid pulling wide variants into widely included headers because every consumer inherits all alternative definitions.
- **Single-signature callables**:
  - **Non-storing inline callbacks**: When a callback does not cross a compilation boundary and is not stored, prefer a template parameter (`template <class Fn>`).
  - **Non-owning synchronous callbacks**: Use non-null `muse::FnRef<Sig>` (`"global/fn.h"`) internally or `engrave::FnRef<Sig>` (`<engrave/fn.h>`) in public APIs — a 16-byte trivially copyable view with zero heap allocation and no `<dyn/dyn.h>` include. Wrap optional callbacks in 16-byte niche-optimized `base::Optional<FnRef<Sig>> = base::nullopt`.
  - **Owning stored callbacks**: Use `base::UniqueFn<Sig>` (`<base/unique_fn.h>`, aliased as `muse::UniqueFn<Sig>` in `"global/unique_fn.h"`) instead of `std::function` — self-contained with 32-byte SBO and no `<dyn/dyn.h>` include. Public `engrave/include/engrave/` headers rely only on `@base` (including `<engrave/fn.h>`), `<engrave/fs.h>` (with Windows UTF-16 helpers isolated in `<engrave/fs_win32.h>`), and minimal standard vocabulary (`std::variant`, `std::tuple`, `std::error_code`) — never `std::function`, `<filesystem>`, JSON, or third-party container headers.

## Containers and JSON

- **No node-based associative containers**: Do not use `std::map`, `std::unordered_map`, `std::set`, `std::unordered_set`, `std::multimap`, or `std::multiset`. Use the thin internal vocabulary headers under `muse/framework/global/` instead of including third-party container headers directly:
  - `muse::HashMap`, `muse::HashSet`, `muse::SegmentedHashMap`, `muse::SegmentedHashSet`, and `muse::Hash` (`"global/hashmap.h"`, backed by `ankerl::unordered_dense`) for lookup-only data (`base::String` and `std::string` keys support transparent `base::StrView` lookup; use `Segmented*` when references or pointers must survive insertion).
  - `muse::BTreeMap`, `muse::BTreeSet`, `muse::BTreeMultiMap`, `muse::BTreeMultiSet` (`"global/btree.h"`, backed by `gtl::btree_*` with `gtl::Less<Key>` default comparator for transparent lookup and three-way comparisons) for large or dynamically mutated ordered containers (`BTreeMap` provides aliasing-safe `insert_or_assign`).
  - `muse::FlatMap` (`"global/flatmap.h"`, backed uniformly by `base::Vec`) and `muse::FlatSet` (`"global/flatset.h"`, backed by `amc::FlatSet`) for small or monotonically built ordered data.
  - `muse::SlabPool` (`"global/slab_pool.h"`, backed by `base::Vec<base::Box<Chunk>>`) for pointer-stable homogeneous typed pools indexed by compact `uint32_t` slots with re-entrant `detach`/`finish_destroy` teardown and ASan slot poisoning.
- **JSON via `<base/json.h>` and `<base/json_reflect.h>`**: Prefer reflected structs (`base::from_json` / `base::to_json`, `JsonMeta`, `JsonNullPolicy::Reject` / `json_reject_null`, `JsonEnum`, `JsonCodec`, `JsonNullable`) for typed wire and schema models (such as MNX), total `base::JsonRef` (`try_*`, `try_int<T>`, `*_or`, `elements()`, `members()`) for dynamic or lenient DOM access, and streaming `base::JsonReader` / `base::JsonWriter` for selective partial reads or archive serialization (prefer zero-copy `JsonReader::read_string_view`, `next_object_key_view`, and `next_object_key_view_with_offset` with a reusable scratch `base::String` when strings or keys are inspected transiently rather than owned). Public `engrave/include/engrave/` headers must not expose any JSON or reflection header.
- **No Boost**: Do not introduce Boost dependencies.

## Headers

Use `#pragma once` (never `#ifndef` include guards). Group includes in the following order, separated by blank lines:

```cpp
// 1. Interface header of the current .cpp file
#include "sniff.h"

// 2. Standard library headers
#include <algorithm>
#include <cctype>
#include <string_view>

// 3. Third-party headers
#include <base/json.h>
#include <dyn/dyn.h>

// 4. Project headers (muse/..., engraving/..., engrave/...)
#include "global/hashmap.h"
#include "global/io/buffer.h"
#include "global/serialization/xmlstreamreader.h"
```

## Unused Values, Assertions, and Error Handling

- **Unused values**: Mark intentionally unused parameters/variables with `[[maybe_unused]]`. Discard `[[nodiscard]]` return values explicitly with `base::ignore = expr;` (or `std::ignore = expr;` when `<tuple>` is already included), never `(void)` casts.
- **Assertions and panic**: Use `<cassert>` `assert(...)` for internal preconditions checked in debug builds, `std::unreachable()` for impossible branches, and small local `check(condition, message)` / `panic(message)` helpers for invariants that must stay checked in release builds.
- **Error handling**: Distinguish the 3 kinds of failures by asking who can act on the failure:
  - **Expected failures** (invalid arguments, malformed score/JSON input, unknown IDs, resource limits): the immediate caller acts on it — return `base::Expected` (`Result<T>`), never throw.
  - **Rare failures** (unexpected OS failures or internal store limits whose only sensible handler is a distant recovery boundary): throw a runtime exception.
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

## Scope and Upstream Code

Legacy MuseScore code under `src/` and `muse/` still contains inherited classes and virtual hierarchies until refactored, not because it is off-limits. Structural, ownership, and data-oriented refactoring of legacy subsystems is encouraged as long as observable behavior is preserved and verified against the engine gate (`tests/gate.py`) and playback identity harness (`test_playback_dod.py`) — keep upstream cherry-pick ease secondary to engine architecture. Remove single-implementation DI interfaces, redundant abstractions, and legacy allocation churn when refactoring a subsystem; any newly written or refactored subsystem (such as `engrave/` and the flat playback/audio pipeline in [playback.md](playback.md)) follows all rules above. While `EngravingObject` remains in use under `src/engraving/`, any `EngravingObject` subclasses must keep `DECLARE_CLASSOF` / `item_type_allows` in sync with `EngravingObject::type()` (`const ElementType type_`) so `item_cast` dispatch stays sound.
