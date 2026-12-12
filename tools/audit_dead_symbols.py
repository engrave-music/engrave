#!/usr/bin/env python3
"""Offline inventory of out-of-line C++ methods that nothing appears to call.

Opt-in and lexical: it is a candidate list for a human to confirm, never a gate, and PR CI does
not run it. One pass reads every C++ file under the scanned roots, blanks comments and string
literals (the same scanner tools/check_repo_rules.py uses), and records

  * each out-of-line method definition `Class::name(...) {` that starts a line in an owned
    engine source (engrave/, muse/, src/ minus thirdparty/ and test(s)/ directories),
  * every identifier token, counted per root kind: engine, tests (engine test directories), and
    extra (each --extra-root, such as the engrave-mcp host).

A method's references are its token count minus the tokens its own declarations and definitions
account for. Methods named the same on several classes share one count, so a collision can only
hide a dead method, never report a live one. The inventory skips constructors, destructors and
operators, anything declared `virtual`, `override` or `final` anywhere (a virtual call site does
not name the class), methods of classes declared in the public interface (engrave/modules), and
definitions in test directories.

    python tools/audit_dead_symbols.py                         dead candidates in the engine
    python tools/audit_dead_symbols.py --extra-root ../..      also count references in the host
    python tools/audit_dead_symbols.py --max-refs 1 --json     near-dead too, as JSON
    python tools/audit_dead_symbols.py --path src/engraving/dom/segment.cpp

Standard library only.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
from collections import Counter
from collections.abc import Iterable, Sequence
from dataclasses import asdict, dataclass, field
from pathlib import Path

from check_repo_rules import CPP_SOURCE_EXTENSIONS, OWNED_DIRS, PUBLIC_MODULES_DIR, strip_cpp_comments_and_strings

ENGINE_ROOT = Path(__file__).resolve().parents[1]

TEST_DIR_NAMES = frozenset({"tests", "test"})
# Vendored code and build, environment, and scratch trees; hidden directories are skipped too.
SKIP_DIR_NAMES = frozenset({"thirdparty", "build", "notes", "node_modules", "__pycache__"})

_IDENT_RE = re.compile(r"[A-Za-z_]\w*")
# `Qualified::name(` at the start of a line, after an optional return type on the same line;
# the body brace is checked separately so declarations and calls that start a line are skipped.
_DEFINITION_RE = re.compile(
    r"[ \t]*+(?:[\w:<>,*&~]++[ \t*&]++)*+"
    r"(?P<qual>(?:[A-Za-z_]\w*+(?:<[^<>()\n]*+>)?::)++)(?P<name>~?[A-Za-z_]\w*+)[ \t]*\("
)
# A member declaration: `name(...)` closed by `;` or `= default/delete/0;` on the same statement.
_DECLARATION_RE = re.compile(
    r"(?<![\w:.>])(?P<name>[A-Za-z_]\w*)\s*\([^;{}]*\)[^;{}()]*;",
)
_VIRTUAL_DECL_RE = re.compile(r"\bvirtual\b[^;{}()]*?\b(?P<name>~?[A-Za-z_]\w*)\s*\(")
_OVERRIDE_DECL_RE = re.compile(r"\b(?P<name>[A-Za-z_]\w*)\s*\([^;{}]*\)[^;{}()]*?\b(?:override|final)\b")
_TYPE_DECL_RE = re.compile(
    r"\b(?:struct|class|union)\s+(?:\[\[[^\]]*\]\]\s*)?(?P<name>[A-Za-z_]\w*)\s*(?:final\s*)?[:{;]"
)
_DECLARATION_PREFIX_RE = re.compile(r"\s*(?:[\w:<>,*&]+\s+)*[\w:<>,]*[\s*&]+")
_STATEMENT_KEYWORDS = frozenset(
    {
        "return",
        "else",
        "do",
        "case",
        "goto",
        "throw",
        "new",
        "delete",
        "co_return",
        "co_await",
        "co_yield",
        "not",
        "and",
        "or",
    }
)
_KEYWORDS = frozenset(
    {"if", "for", "while", "switch", "return", "sizeof", "alignof", "decltype", "static_assert", "catch", "requires"}
)


@dataclass
class Definition:
    qualified: str
    name: str
    owner: str
    path: str
    line: int


@dataclass
class Candidate:
    qualified: str
    path: str
    line: int
    engine_refs: int
    test_refs: int
    extra_refs: int
    references: int = field(default=0)


@dataclass
class Inventory:
    definitions: list[Definition] = field(default_factory=list)
    tokens: dict[str, Counter[str]] = field(
        default_factory=lambda: {"engine": Counter(), "tests": Counter(), "extra": Counter()}
    )
    own_mentions: Counter[str] = field(default_factory=Counter)
    virtual_names: set[str] = field(default_factory=set)
    public_types: set[str] = field(default_factory=set)
    files: int = 0


def _rel(path: Path, root: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def _is_test_path(rel: str) -> bool:
    return any(part in TEST_DIR_NAMES for part in rel.split("/")[:-1])


def _is_owned_definition_path(rel: str) -> bool:
    parts = rel.split("/")
    return len(parts) >= 2 and parts[0] in OWNED_DIRS and not _is_test_path(rel)


def cpp_files(root: Path) -> Iterable[Path]:
    """Every C++ file under root, skipping build trees, vendored code, hidden trees, and Bazel symlinks."""
    for directory, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIR_NAMES and not d.startswith((".", "bazel-")))
        for name in sorted(filenames):
            if Path(name).suffix in CPP_SOURCE_EXTENSIONS:
                yield Path(directory, name)


def _body_follows(text: str, pos: int) -> bool:
    """Whether the parenthesis opening at pos closes into a function body rather than `;`."""
    depth = 0
    i = pos
    n = len(text)
    while i < n:
        c = text[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                break
        i += 1
    if depth:
        return False
    rest = text[i + 1 : i + 400]
    brace = rest.find("{")
    semi = rest.find(";")
    return brace != -1 and (semi == -1 or brace < semi)


def scan_text(inventory: Inventory, text: str, rel: str, kind: str, *, owned: bool, public: bool) -> None:
    """Fold one file's tokens, declarations, and (for owned sources) definitions into the inventory."""
    stripped = strip_cpp_comments_and_strings(text)
    inventory.files += 1
    inventory.tokens[kind].update(_IDENT_RE.findall(stripped))
    for match in _VIRTUAL_DECL_RE.finditer(stripped):
        inventory.virtual_names.add(match.group("name"))
    for match in _OVERRIDE_DECL_RE.finditer(stripped):
        inventory.virtual_names.add(match.group("name"))
    if public:
        inventory.public_types.update(m.group("name") for m in _TYPE_DECL_RE.finditer(stripped))
    for match in _DECLARATION_RE.finditer(stripped):
        line_start = stripped.rfind("\n", 0, match.start()) + 1
        prefix = stripped[line_start : match.start()]
        # A member declaration has a return type before its name on the same line; a call
        # statement has nothing, a keyword, or an operator there.
        words = prefix.split()
        if not words or not _DECLARATION_PREFIX_RE.fullmatch(prefix) or _STATEMENT_KEYWORDS.intersection(words):
            continue
        inventory.own_mentions[match.group("name")] += 1
    offset = 0
    for lineno, line in enumerate(stripped.split("\n"), 1):
        start = offset
        offset += len(line) + 1
        if "::" not in line or "(" not in line:
            continue
        match = _DEFINITION_RE.match(line)
        if not match:
            continue
        name = match.group("name")
        if name in _KEYWORDS or not _body_follows(stripped, start + match.end() - 1):
            continue
        inventory.own_mentions[name] += 1
        if not owned:
            continue
        qual = match.group("qual")[:-2]
        owner = re.sub(r"<[^<>]*>", "", qual.split("::")[-1])
        inventory.definitions.append(Definition(f"{qual}::{name}", name, owner, rel, lineno))


def build_inventory(engine_root: Path, extra_roots: Sequence[Path] = ()) -> Inventory:
    """Read every C++ file under the engine and the extra roots once."""
    inventory = Inventory()
    public_dir = (engine_root / PUBLIC_MODULES_DIR).resolve()
    # The engine is scanned first, so an extra root holding it (the host's vendor/engrave) skips it.
    roots: list[tuple[Path, str]] = [(engine_root / d, "engine") for d in OWNED_DIRS] + [
        (r, "extra") for r in extra_roots
    ]
    seen: set[Path] = set()
    for root, root_kind in roots:
        base = engine_root if root_kind == "engine" else root
        for path in cpp_files(root):
            resolved = path.resolve()
            if resolved in seen:
                continue
            seen.add(resolved)
            rel = _rel(path, base)
            kind = root_kind
            if root_kind == "engine" and _is_test_path(rel):
                kind = "tests"
            owned = root_kind == "engine" and _is_owned_definition_path(rel)
            public = root_kind == "engine" and resolved.is_relative_to(public_dir)
            scan_text(
                inventory, path.read_text(encoding="utf-8", errors="replace"), rel, kind, owned=owned, public=public
            )
    return inventory


def candidates(inventory: Inventory, *, max_refs: int = 0, paths: Sequence[str] = ()) -> list[Candidate]:
    """Definitions referenced at most max_refs times beyond their own declarations and definitions."""
    found: list[Candidate] = []
    for definition in inventory.definitions:
        name = definition.name
        if name.startswith("~") or name == definition.owner or name.startswith("operator"):
            continue
        if name in inventory.virtual_names or definition.owner in inventory.public_types:
            continue
        if paths and not any(definition.path == p or definition.path.startswith(p.rstrip("/") + "/") for p in paths):
            continue
        engine = inventory.tokens["engine"][name]
        tests = inventory.tokens["tests"][name]
        extra = inventory.tokens["extra"][name]
        references = max(0, engine + tests + extra - inventory.own_mentions[name])
        if references <= max_refs:
            found.append(
                Candidate(definition.qualified, definition.path, definition.line, engine, tests, extra, references)
            )
    found.sort(key=lambda c: (c.path, c.line))
    return found


def format_table(found: Sequence[Candidate]) -> str:
    lines = [f"{'symbol':60} {'refs':>4} {'eng':>4} {'test':>4} {'extra':>5}  definition"]
    for c in found:
        lines.append(
            f"{c.qualified:60} {c.references:>4} {c.engine_refs:>4} {c.test_refs:>4} {c.extra_refs:>5}  {c.path}:{c.line}"
        )
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine-root", type=Path, default=ENGINE_ROOT, help="engine checkout (default: this one)")
    parser.add_argument(
        "--extra-root",
        type=Path,
        action="append",
        default=[],
        help="another tree whose references count (repeatable), e.g. the engrave-mcp host checkout",
    )
    parser.add_argument("--max-refs", type=int, default=0, help="report methods with at most this many references")
    parser.add_argument(
        "--path", action="append", default=[], help="only report definitions in this engine file or directory"
    )
    parser.add_argument("--json", action="store_true", help="print the candidates as JSON")
    args = parser.parse_args(argv)

    engine_root = args.engine_root.resolve()
    inventory = build_inventory(engine_root, [root.resolve() for root in args.extra_root])
    found = candidates(inventory, max_refs=args.max_refs, paths=args.path)
    if args.json:
        print(json.dumps([asdict(c) for c in found], indent=2))
    else:
        print(format_table(found))
        print(
            f"\n{len(found)} candidate(s) with <= {args.max_refs} reference(s) among "
            f"{len(inventory.definitions)} out-of-line methods in {inventory.files} files",
            file=sys.stderr,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
