#!/usr/bin/env python3
"""Write module_deps.bzl files: module deps derived from import declarations.

Every `cc_module_library` / `cc_module_binary` / `cc_module_test` in one or more Bazel
packages gets three generated values in its package's `module_deps.bzl`, keyed by target name:

  MODULE_DEPS[t]       providers of the modules that t's interface and partition units
                       import (public `deps`)
  MODULE_IMPL_DEPS[t]  providers imported only by t's C++ sources and internal partitions
                       (`implementation_deps`)
  SRC_IMPORTS[t]       {package-relative C++ source: [module names]} for `src_imports`;
                       present only for targets with C++ sources

Target facts (srcs, interface, module_name, partitions, internal_partitions, local_defines)
come from `bazel query ... --output=streamed_jsonproto`. Unit facts come from the sources:
`export module X;`, `module X;`, `module X:p;`, `[export] import X;` and `import :p;`
(resolved against the unit's primary module), each optionally with attributes
(`import X [[maybe_unused]];`); any other line the preprocessor would read as an import
directive is an error. A non-partition implementation unit `module X;` imports X implicitly.
Modules from other repositories and multi-package layouts are configured through the repo's
config file (default <package-root>/bazel/module_deps.json):

  {
    "packages": ["engrave/base", "engrave/audio"],
    "externals": {"loia.core": "@loia//:core", ...},
    "local_macros": ["TEST_HAS_ENGRAVING"],
    "config_macros": {"ENGRAVE_PLAYBACK_HARNESS": "//bazel:playback_harness_enabled"},
    "reexports": {"//engrave/core:engrave_core": ["//engrave/api:engrave_api"]}
  }

`packages` defaults to `[""]` (single root package, writing `bazel/module_deps.bzl`). Each
non-root package `pkg` writes `<pkg>/module_deps.bzl`, using `:target` for same-package deps
and `//other_pkg:target` for cross-package deps.

Imports under `#if` are decided per target when the condition only uses `local_macros`
(defined iff in the target's local_defines), become a `select()` on the mapped
config_setting for `config_macros`, and otherwise count for every branch with a warning.
`reexports` adds public deps a target has no import line for: a source-less facade that
forwards another target's modules to its consumers.

BUILD reads the values with `MODULE_DEPS.get("t", [])`, `MODULE_IMPL_DEPS.get("t", [])` and
`SRC_IMPORTS.get("t", {})`, so a target the file does not know yet still loads.

    tools/gen_module_deps.py --package-root .            rewrite generated module_deps.bzl file(s)
    tools/gen_module_deps.py --package-root . --check    exit 1 with a diff when stale, or
                                                         when BUILD does not use the values
    ... --cache-dir DIR                                  reuse the query while the generator,
                                                         BUILD/.bzl files and file names are
                                                         unchanged, and the scans of unchanged
                                                         sources by an unchanged generator

--check (never cached) also verifies the BUILD wiring per select() branch (the query keeps
branches with --noproto:flatten_selects): each target's deps / implementation_deps list the
generated providers in the same branch (unconditional or under the same config_setting), no
other module provider is listed by hand, src_imports matches, and every key BUILD reads names a
module target.
Output is deterministic: sorted keys and labels, LF endings.
"""

from __future__ import annotations

import argparse
import difflib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from collections.abc import Sequence
from dataclasses import dataclass, field
from pathlib import Path

RULE_KINDS = ("cc_module_library", "cc_module_binary", "cc_module_test")
CPP_SOURCE_SUFFIXES = frozenset({".cpp", ".cc", ".cxx", ".c++"})
DEFAULT_CONFIG = "bazel/module_deps.json"
DEFAULT_OUTPUT = "bazel/module_deps.bzl"

_IDENT = r"[A-Za-z_]\w*"
_MODULE_NAME = rf"{_IDENT}(?:\s*\.\s*{_IDENT})*"
_MODULE_DECL = re.compile(
    rf"^\s*(export\s+)?module\s+({_MODULE_NAME})\s*(?::\s*({_MODULE_NAME}))?\s*(?:\[\[.*?\]\]\s*)*;"
)
_MODULE_OTHER = re.compile(r"^\s*(?:export\s+)?module\s*(?::\s*private\s*)?;")
# An attribute-specifier-seq may follow the module name (`import loia.core [[maybe_unused]];`).
_ATTRIBUTES = r"(?:\s*\[\[.*?\]\])*"
_IMPORT = re.compile(
    rf"^\s*(?:export\s+)?import(?:\s*:\s*({_MODULE_NAME})|\s+({_MODULE_NAME})(?:\s*:\s*({_MODULE_NAME}))?)"
    rf"{_ATTRIBUTES}\s*;\s*$"
)
_HEADER_UNIT = re.compile(r"^\s*(?:export\s+)?import\s*[<\"]")
# A line the preprocessor treats as an import directive: `import` followed on the same line by an
# identifier, `:` (not `::`), `<` or `"`. Anything of that shape _IMPORT does not parse is an error,
# never a silently dropped dependency.
_IMPORT_LIKE = re.compile(r"^\s*(?:export\s+)?import(?:\s+[A-Za-z_]|\s*:(?!:)|\s*[<\"])")
_DIRECTIVE = re.compile(r"^\s*#\s*(\w+)\s*(.*)$")
_DEFINED = re.compile(rf"^(!?)\s*defined\s*(?:\(\s*({_IDENT})\s*\)|\s+({_IDENT}))$")
_RAW_PREFIX = re.compile(r"(?:u8|u|U|L)?R$")


class GenError(Exception):
    pass


# ---------------------------------------------------------------------------
# Source scanning
# ---------------------------------------------------------------------------


def strip_comments_and_literals(text: str) -> str:
    """Blank out comments and string/char literals, keeping newlines and directive lines intact."""
    out: list[str] = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            # A backslash-newline continues a // comment.
            while j != -1 and text[j - 1] == "\\":
                out.append("\n")
                j = text.find("\n", j + 1)
            i = n if j == -1 else j
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            end = n if j == -1 else j + 2
            out.append(" " + "\n" * text.count("\n", i, end))
            i = end
            continue
        if c == '"':
            prefix = _RAW_PREFIX.search(text[max(0, i - 3) : i])
            if prefix and (i - len(prefix.group(0)) == 0 or not _is_ident_char(text[i - len(prefix.group(0)) - 1])):
                open_paren = text.find("(", i + 1)
                delim = text[i + 1 : open_paren]
                close = text.find(")" + delim + '"', open_paren + 1)
                end = n if close == -1 else close + len(delim) + 2
                out.append('""' + "\n" * text.count("\n", i, end))
                i = end
                continue
            i = _skip_quoted(text, i, '"', out)
            continue
        if c == "'" and not (i > 0 and _is_ident_char(text[i - 1])):
            i = _skip_quoted(text, i, "'", out)
            continue
        out.append(c)
        i += 1
    return "".join(out)


def _is_ident_char(c: str) -> bool:
    return c.isalnum() or c == "_"


def _skip_quoted(text: str, i: int, quote: str, out: list[str]) -> int:
    j = i + 1
    n = len(text)
    while j < n and text[j] != quote and text[j] != "\n":
        j += 2 if text[j] == "\\" else 1
    out.append(quote + quote)
    return min(j + 1, n) if j < n and text[j] == quote else j


@dataclass(frozen=True)
class Import:
    module: str  # resolved name; a leading ":" marks a partition of the unit's own primary
    cond: tuple  # conjunction of (macro, polarity) terms; ("?", text) for an unparsed condition
    line: int


@dataclass
class Unit:
    path: str
    decl_primary: str | None = None  # X in `[export] module X[:p];`
    decl_partition: str | None = None
    exported: bool = False
    imports: list[Import] = field(default_factory=list)

    @property
    def declared(self) -> str | None:
        if self.decl_primary is None:
            return None
        return self.decl_primary + (":" + self.decl_partition if self.decl_partition else "")


def _parse_condition(kind: str, expr: str) -> tuple:
    expr = expr.strip()
    if kind == "ifdef":
        return ((expr.split()[0], True),) if expr else (("?", "#ifdef"),)
    if kind == "ifndef":
        return ((expr.split()[0], False),) if expr else (("?", "#ifndef"),)
    if expr in ("0", "1"):
        return (("#const", expr == "1"),)
    m = _DEFINED.match(expr)
    if m:
        return ((m.group(2) or m.group(3), not m.group(1)),)
    return (("?", "#if " + expr),)


def _negate(cond: tuple) -> tuple:
    if len(cond) == 1 and cond[0][0] != "?":
        macro, polarity = cond[0]
        return ((macro, not polarity),)
    return (("?", "#else of " + " && ".join(str(t) for t in cond)),)


def scan_unit(path: Path, rel: str) -> Unit:
    return scan_text(path.read_text(encoding="utf-8", errors="replace"), rel)


def scan_text(text: str, rel: str) -> Unit:
    text = text.replace("\r\n", "\n")
    stripped = strip_comments_and_literals(text)
    # Join backslash continuations so multi-line directives parse as one line.
    lines = stripped.split("\n")
    unit = Unit(rel)
    stack: list[tuple] = []  # condition of each open #if group (current branch)
    lineno = 0
    while lineno < len(lines):
        line = lines[lineno]
        start = lineno
        while line.endswith("\\") and lineno + 1 < len(lines):
            lineno += 1
            line = line[:-1] + " " + lines[lineno]
        lineno += 1
        d = _DIRECTIVE.match(line)
        if d:
            kind, rest = d.group(1), d.group(2)
            if kind in ("if", "ifdef", "ifndef"):
                stack.append(_parse_condition(kind, rest))
            elif kind == "elif" or kind == "elifdef" or kind == "elifndef":
                if stack:
                    stack[-1] = (("?", f"#{kind} {rest.strip()}"),)
            elif kind == "else":
                if stack:
                    stack[-1] = _negate(stack[-1])
            elif kind == "endif":
                if stack:
                    stack.pop()
            continue
        cond = tuple(term for group in stack for term in group)
        m = _MODULE_DECL.match(line)
        if m:
            if unit.decl_primary is not None:
                raise GenError(f"{rel}:{start + 1}: second module declaration")
            unit.exported = bool(m.group(1))
            unit.decl_primary = re.sub(r"\s+", "", m.group(2))
            unit.decl_partition = re.sub(r"\s+", "", m.group(3)) if m.group(3) else None
            continue
        if _MODULE_OTHER.match(line):
            continue
        m = _IMPORT.match(line)
        if m:
            if m.group(1):
                name = ":" + re.sub(r"\s+", "", m.group(1))
            else:
                name = re.sub(r"\s+", "", m.group(2))
                if m.group(3):
                    name += ":" + re.sub(r"\s+", "", m.group(3))
            unit.imports.append(Import(name, cond, start + 1))
            continue
        if _HEADER_UNIT.match(line):
            raise GenError(f"{rel}:{start + 1}: header units are not supported: {line.strip()}")
        if _IMPORT_LIKE.match(line):
            raise GenError(f"{rel}:{start + 1}: malformed import declaration: {line.strip()}")
    return unit


# ---------------------------------------------------------------------------
# Bazel target facts
# ---------------------------------------------------------------------------


def normalize_label(label: str) -> str:
    """Canonical `@repo//pkg:name` / `//pkg:name` / `:name` spelling for comparisons."""
    if label.startswith(":"):
        return label
    if label.startswith("@") and "//" not in label:
        repo = label[1:]
        return f"@{repo}//:{repo}"
    repo, _, rest = label.partition("//")
    if ":" not in rest:
        rest = rest + ":" + rest.rsplit("/", 1)[-1]
    return f"{repo}//{rest}"


def canonical_label(label: str, package: str = "") -> str:
    """Resolve `:name` against `package` and normalize to `//pkg:name` or `@repo//pkg:name`."""
    if label.startswith(":"):
        return f"//{package}{label}"
    return normalize_label(label)


def package_label(label: str, package: str) -> str:
    """Shorten a repo-local label to `:name` when it belongs to `package`; keep external spellings intact."""
    prefix = f"//{package}:"
    if label.startswith(prefix):
        return ":" + label[len(prefix) :]
    return label


def _join_package(base: str, subpkg: str) -> str:
    if not subpkg:
        return base
    return base + subpkg if base.endswith("//") else f"{base}/{subpkg}"


def _repo_rel(package: str, rel: str) -> str:
    return f"{package}/{rel}" if package else rel


def output_path_for_package(package: str, root_output: str = DEFAULT_OUTPUT) -> str:
    """Output `.bzl` path relative to `--package-root` for `package`."""
    return root_output if not package else f"{package}/module_deps.bzl"


@dataclass
class Target:
    name: str
    kind: str
    srcs: list[str]
    interface: str | None
    module_name: str | None
    partitions: dict[str, str]  # src -> module name
    internal_partitions: dict[str, str]
    local_defines: set[str]
    # Label lists keep their select() structure: condition label (None: unconditional) -> labels.
    deps: dict[str | None, set[str]]
    implementation_deps: dict[str | None, set[str]]
    # Condition label (None: unconditional or //conditions:default) -> {src: modules}.
    src_imports: dict[str | None, dict[str, list[str]]] | None
    package: str = ""

    @property
    def label(self) -> str:
        return f"//{self.package}:{self.name}"

    @property
    def display_label(self) -> str:
        return f":{self.name}" if not self.package else f"//{self.package}:{self.name}"


DEFAULT_CONDITION = "//conditions:default"


def _attr_branches(attr: dict, value_key: str) -> list[tuple[str | None, object]]:
    """(condition, value) pairs of a query attribute, select() branches included.

    The query runs with --noproto:flatten_selects, so a configurable attribute arrives as a
    selectorList whose elements are concatenated. A select() element that has only a
    //conditions:default branch is unconditional (None); every other branch keeps its condition.
    """
    selector = attr.get("selectorList")
    if selector is None:
        return [(None, attr[value_key])] if value_key in attr else []
    branches: list[tuple[str | None, object]] = []
    for element in selector.get("elements", []):
        entries = element.get("entries", [])
        only_default = all(e.get("label") == DEFAULT_CONDITION for e in entries)
        for entry in entries:
            if value_key not in entry:
                continue
            condition = None if only_default else entry.get("label")
            branches.append((condition, entry[value_key]))
    return branches


def _attr_map(rule: dict) -> dict[str, dict]:
    return {a["name"]: a for a in rule.get("attribute", [])}


def parse_query_packages(
    lines: list[str], package: str, packages: Sequence[str] = ("",)
) -> dict[str, dict[str, Target]]:
    """Parse streamed_jsonproto lines across `packages`; `package` is the repo/base prefix (`//`, `@engrave//`)."""
    repo_prefix = package.partition("//")[0] + "//"
    prefix_to_subpkg = {f"{_join_package(package, sub)}:": sub for sub in packages}
    targets_by_pkg: dict[str, dict[str, Target]] = {sub: {} for sub in packages}

    for raw in lines:
        if not raw.strip():
            continue
        record = json.loads(raw)
        rule = record.get("rule")
        if not rule or rule.get("ruleClass") not in RULE_KINDS:
            continue
        rule_name = rule["name"]
        rule_pkg, sep, _ = rule_name.rpartition(":")
        pkg_prefix = rule_pkg + sep
        if not sep or pkg_prefix not in prefix_to_subpkg:
            scope = package if tuple(packages) == ("",) else ", ".join(sorted(prefix_to_subpkg))
            raise GenError(f"{rule_name} is outside package {scope}")
        subpkg = prefix_to_subpkg[pkg_prefix]
        pkg_label = rule_pkg

        def local(label: str, _prefix: str = pkg_prefix, _pkg: str = pkg_label) -> str:
            if not label.startswith(_prefix):
                raise GenError(f"{label} is outside package {_pkg}")
            return label[len(_prefix) :]

        def dep_label(label: str, _prefix: str = pkg_prefix) -> str:
            if label.startswith(_prefix):
                return ":" + label[len(_prefix) :]
            if repo_prefix != "//" and label.startswith(repo_prefix):
                # `@engrave//bazel:x` seen from the host is `//bazel:x` in the repo's own spelling.
                label = "//" + label[len(repo_prefix) :]
            return normalize_label(label)

        attrs = _attr_map(rule)

        def strings(name: str, _attrs: dict[str, dict] = attrs) -> list[str]:
            # Every branch counts for target facts (sources, defines), as with a flattened select.
            values: list[str] = []
            for _, branch in _attr_branches(_attrs.get(name, {}), "stringListValue"):
                values += [v for v in branch if v not in values]
            return values

        def labels(name: str, _attrs: dict[str, dict] = attrs) -> dict[str | None, set[str]]:
            out: dict[str | None, set[str]] = {}
            for condition, branch in _attr_branches(_attrs.get(name, {}), "stringListValue"):
                key = None if condition is None else dep_label(condition)
                out.setdefault(key, set()).update(dep_label(d) for d in branch)
            return out

        def keyed(name: str, _attrs: dict[str, dict] = attrs) -> dict[str, str]:
            out: dict[str, str] = {}
            for _, entries in _attr_branches(_attrs.get(name, {}), "labelKeyedStringDictValue"):
                out.update({local(e["key"]): e["value"] for e in entries})
            return out

        name = local(rule_name)
        interface = attrs.get("interface", {}).get("stringValue") or None
        module_name = attrs.get("module_name", {}).get("stringValue") or None
        src_imports_attr = attrs.get("src_imports", {})
        src_imports = None
        if src_imports_attr.get("explicitlySpecified"):
            src_imports = {}
            for condition, entries in _attr_branches(src_imports_attr, "stringListDictValue"):
                key = None if condition in (None, DEFAULT_CONDITION) else dep_label(condition)
                src_imports.setdefault(key, {}).update({e["key"]: list(e.get("value", [])) for e in entries})
        targets_by_pkg[subpkg][name] = Target(
            name=name,
            kind=rule["ruleClass"],
            srcs=[local(s) for s in strings("srcs")],
            interface=local(interface) if interface else None,
            module_name=module_name,
            partitions=keyed("partitions"),
            internal_partitions=keyed("internal_partitions"),
            local_defines={d.split("=", 1)[0] for d in strings("local_defines")},
            deps=labels("deps"),
            implementation_deps=labels("implementation_deps"),
            src_imports=src_imports,
            package=subpkg,
        )
    if not any(targets_by_pkg.values()):
        scope = ", ".join(_join_package(package, sub) for sub in packages)
        raise GenError(f"bazel query found no {'/'.join(RULE_KINDS)} targets in {scope}")
    return targets_by_pkg


def parse_query(lines: list[str], package: str) -> dict[str, Target]:
    """Parse streamed_jsonproto lines for a single package (`//`, `@engrave//`)."""
    return parse_query_packages(lines, package, ("",))[""]


def run_query(
    bazel: str, workspace: Path, packages: str | Sequence[str], startup: list[str], query_args: list[str]
) -> list[str]:
    pkg_list = [packages] if isinstance(packages, str) else list(packages)
    scope = " + ".join(f"{pkg}:*" for pkg in pkg_list)
    expr = f'kind("{"|".join(RULE_KINDS)}", {scope})'
    # Keep select() branches: the wiring check compares each configuration's providers.
    cmd = [bazel, *startup, "query", *query_args, "--output=streamed_jsonproto", "--noproto:flatten_selects", expr]
    r = subprocess.run(cmd, cwd=workspace, capture_output=True, text=True, encoding="utf-8", check=False)
    if r.returncode != 0:
        raise GenError(f"bazel query failed ({r.returncode}): {' '.join(cmd)}\n{r.stderr[-6000:]}")
    return r.stdout.splitlines()


# ---------------------------------------------------------------------------
# Resolution
# ---------------------------------------------------------------------------


@dataclass
class Config:
    externals: dict[str, str]
    local_macros: frozenset[str]
    config_macros: dict[str, str]
    reexports: dict[str, list[str]] = field(default_factory=dict)
    packages: tuple[str, ...] = ("",)


def _parse_packages(raw: object, path: Path) -> tuple[str, ...]:
    if not isinstance(raw, list) or not raw:
        raise GenError(f"{path}: 'packages' must be a non-empty list of package paths")
    seen: set[str] = set()
    parsed: list[str] = []
    for item in raw:
        if not isinstance(item, str):
            raise GenError(f"{path}: 'packages' entry must be a string, got {item!r}")
        if "//" in item or ":" in item or "\\" in item or "@" in item:
            raise GenError(f"{path}: invalid package path {item!r}")
        pkg = item.strip("/")
        if pkg and any(part in ("", ".", "..") for part in pkg.split("/")):
            raise GenError(f"{path}: invalid package path {item!r}")
        if pkg in seen:
            raise GenError(f"{path}: duplicate package {pkg!r}")
        seen.add(pkg)
        parsed.append(pkg)
    return tuple(parsed)


def load_config(path: Path) -> Config:
    data = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    unknown = set(data) - {"externals", "local_macros", "config_macros", "reexports", "packages", "$comment"}
    if unknown:
        raise GenError(f"{path}: unknown keys {sorted(unknown)}")
    packages = _parse_packages(data["packages"], path) if "packages" in data else ("",)
    return Config(
        externals=dict(data.get("externals", {})),
        local_macros=frozenset(data.get("local_macros", [])),
        config_macros=dict(data.get("config_macros", {})),
        reexports={k: list(v) for k, v in data.get("reexports", {}).items()},
        packages=packages,
    )


@dataclass
class Result:
    deps: dict[str, dict[str | None, set[str]]]  # target -> config_setting|None -> labels
    impl_deps: dict[str, dict[str | None, set[str]]]
    src_imports: dict[str, dict[str | None, dict[str, list[str]]]]  # target -> setting|None -> {src: modules}
    warnings: list[str]


def _evaluate(cond: tuple, target: Target, config: Config, where: str, warnings: list[str]) -> tuple[bool, tuple]:
    """Returns (included, symbolic terms) for one import under `cond` in `target`."""
    symbolic: list[tuple[str, bool]] = []
    unknown: list[str] = []
    for macro, value in cond:
        if macro == "#const":
            if not value:
                return False, ()
        elif macro == "?":
            unknown.append(value)
        elif macro in config.local_macros:
            if (macro in target.local_defines) != value:
                return False, ()
        elif macro in config.config_macros:
            symbolic.append((macro, value))
        else:
            unknown.append(("" if value else "!") + macro)
    if unknown:
        warnings.append(f"{where}: import under unresolved condition {', '.join(unknown)} counted for every branch")
    if len(symbolic) > 1:
        raise GenError(f"{where}: import depends on more than one config macro: {symbolic}")
    if symbolic and not symbolic[0][1]:
        raise GenError(f"{where}: import under a negated config macro is not supported")
    return True, tuple(symbolic)


def resolve_packages(
    targets_by_pkg: dict[str, dict[str, Target]], units: dict[str, Unit], config: Config
) -> dict[str, Result]:
    providers: dict[str, str] = {}  # module name -> canonical label (or external label spelling)

    def provide(module: str, label: str) -> None:
        other = providers.get(module)
        if other is not None and other != label:
            raise GenError(f"module {module} is provided by both {other} and {label}")
        providers[module] = label

    for module, label in config.externals.items():
        provide(module, label)
    own_modules: dict[str, set[str]] = {}
    all_targets: dict[str, Target] = {}
    for pkg_targets in targets_by_pkg.values():
        for t in pkg_targets.values():
            all_targets[t.label] = t
            own: set[str] = set()
            if t.module_name:
                provide(t.module_name, t.label)
                own.add(t.module_name)
            for module in t.partitions.values():
                provide(module, t.label)
                own.add(module)
            own.update(t.internal_partitions.values())
            own_modules[t.label] = own

    # Check declarations against the BUILD facts.
    for pkg_targets in targets_by_pkg.values():
        for t in pkg_targets.values():
            # exported: True / False, or None when either is fine (a non-exported partition may be an interface).
            expected: list[tuple[str, str, bool | None]] = []
            if t.interface:
                module = t.module_name or ""
                expected.append((t.interface, module, None if ":" in module else True))
            expected += [(src, m, True) for src, m in t.partitions.items()]
            expected += [(src, m, False) for src, m in t.internal_partitions.items()]
            for src, module, exported in expected:
                repo_src = _repo_rel(t.package, src)
                unit = units[repo_src]
                if unit.declared != module or exported not in (None, unit.exported):
                    decl = ("export " if unit.exported else "") + f"module {unit.declared}"
                    raise GenError(f"{repo_src}: declares `{decl}` but {t.display_label} lists it as {module}")

    reexports_by_label: dict[str, list[str]] = {}
    unknown_reexports: list[str] = []
    for raw_key, labels in config.reexports.items():
        if raw_key.startswith("//"):
            target_label = normalize_label(raw_key)
        elif raw_key.startswith(":"):
            target_label = f"//{raw_key}"
        else:
            target_label = f"//:{raw_key}"
        if target_label not in all_targets:
            unknown_reexports.append(raw_key)
        else:
            reexports_by_label.setdefault(target_label, []).extend(labels)
    if unknown_reexports:
        raise GenError(f"reexports names targets that do not exist: {sorted(unknown_reexports)}")

    results_by_pkg: dict[str, Result] = {}
    for pkg, pkg_targets in targets_by_pkg.items():
        warnings: list[str] = []
        result = Result({}, {}, {}, warnings)
        for t in sorted(pkg_targets.values(), key=lambda t: t.name):
            own = own_modules[t.label]
            iface_srcs = ([t.interface] if t.interface else []) + list(t.partitions)
            impl_srcs = list(t.internal_partitions)
            cpp_srcs = sorted(s for s in t.srcs if Path(s).suffix in CPP_SOURCE_SUFFIXES)
            public: dict[str | None, set[str]] = {}
            private: dict[str | None, set[str]] = {}
            per_src: dict[str, list[tuple[str, tuple]]] = {}

            def unit_imports(src: str, _t: Target = t, _warnings: list[str] = warnings) -> list[tuple[str, tuple]]:
                repo_src = _repo_rel(_t.package, src)
                unit = units[repo_src]
                found: list[tuple[str, tuple]] = []
                if unit.decl_primary and not unit.exported and not unit.decl_partition:
                    found.append((unit.decl_primary, ()))  # `module X;` imports X
                for imp in unit.imports:
                    name = imp.module
                    if name.startswith(":"):
                        if not unit.decl_primary:
                            raise GenError(f"{repo_src}:{imp.line}: partition import {name} outside a named module")
                        name = unit.decl_primary + name
                    where = f"{repo_src}:{imp.line} ({_t.display_label})"
                    included, symbolic = _evaluate(imp.cond, _t, config, where, _warnings)
                    if included:
                        found.append((name, symbolic))
                return found

            def add(
                bucket: dict[str | None, set[str]],
                src: str,
                module: str,
                symbolic: tuple,
                _own: set[str] = own,
                _t: Target = t,
            ) -> None:
                if module in _own:
                    return
                provider = providers.get(module)
                if provider is None:
                    repo_src = _repo_rel(_t.package, src)
                    raise GenError(
                        f"{repo_src}: imports {module}, which no target in the package or externals entry provides"
                    )
                label = package_label(provider, _t.package)
                setting = package_label(config.config_macros[symbolic[0][0]], _t.package) if symbolic else None
                bucket.setdefault(setting, set()).add(label)

            for src in iface_srcs:
                for module, symbolic in unit_imports(src):
                    add(public, src, module, symbolic)
            for src in impl_srcs:
                for module, symbolic in unit_imports(src):
                    add(private, src, module, symbolic)
            for src in cpp_srcs:
                found = unit_imports(src)
                per_src[src] = found
                for module, symbolic in found:
                    add(private, src, module, symbolic)

            public.setdefault(None, set()).update(
                package_label(canonical_label(label, t.package), t.package)
                for label in reexports_by_label.get(t.label, [])
            )

            # A provider listed unconditionally is not repeated under a select or in implementation_deps.
            always_public = public.setdefault(None, set())
            always_private = private.setdefault(None, set())
            always_private -= always_public
            for setting in public.keys() - {None}:
                public[setting] -= always_public
            for setting in private.keys() - {None}:
                private[setting] -= always_public | always_private | public.get(setting, set())
            result.deps[t.name] = {k: v for k, v in public.items() if v or k is None}
            result.impl_deps[t.name] = {k: v for k, v in private.items() if v or k is None}

            if cpp_srcs:
                settings = {sym[0][0] for found in per_src.values() for _, sym in found if sym}
                if len(settings) > 1:
                    raise GenError(
                        f"{t.display_label}: C++ sources depend on more than one config macro: {sorted(settings)}"
                    )
                variants: dict[str | None, dict[str, list[str]]] = {}
                for setting_macro in [None, *settings]:
                    setting_label = (
                        package_label(config.config_macros[setting_macro], t.package) if setting_macro else None
                    )
                    variants[setting_label] = {
                        src: sorted({m for m, sym in found if not sym or sym[0][0] == setting_macro})
                        for src, found in per_src.items()
                    }
                result.src_imports[t.name] = variants
        results_by_pkg[pkg] = result
    return results_by_pkg


def resolve(targets: dict[str, Target], units: dict[str, Unit], config: Config) -> Result:
    return resolve_packages({"": targets}, units, config)[""]


# ---------------------------------------------------------------------------
# Output
# ---------------------------------------------------------------------------


def _label_key(label: str) -> tuple[int, str]:
    return (0 if label.startswith(":") else 1 if label.startswith("//") else 2, label)


def _list(items, indent: str) -> str:
    items = list(items)
    if not items:
        return "[]"
    inner = "".join(f"{indent}    {json.dumps(x)},\n" for x in items)
    return "[\n" + inner + indent + "]"


def _label_value(variants: dict[str | None, set[str]], indent: str) -> str:
    base = _list(sorted(variants.get(None, set()), key=_label_key), indent)
    parts = [base]
    for setting in sorted(k for k in variants if k is not None):
        labels = _list(sorted(variants[setting], key=_label_key), indent + "    ")
        parts.append(
            "select({\n"
            f"{indent}    {json.dumps(setting)}: {labels},\n"
            f'{indent}    "//conditions:default": [],\n'
            f"{indent}}})"
        )
    return " + ".join(parts)


def _dict_value(mapping: dict[str, list[str]], indent: str) -> str:
    if not mapping:
        return "{}"
    inner = "".join(f"{indent}    {json.dumps(k)}: {_list(v, indent + '    ')},\n" for k, v in sorted(mapping.items()))
    return "{\n" + inner + indent + "}"


def _src_value(variants: dict[str | None, dict[str, list[str]]], indent: str) -> str:
    if len(variants) == 1:
        return _dict_value(variants[None], indent)
    (setting,) = [k for k in variants if k is not None]
    return (
        "select({\n"
        f"{indent}    {json.dumps(setting)}: {_dict_value(variants[setting], indent + '    ')},\n"
        f'{indent}    "//conditions:default": {_dict_value(variants[None], indent + "    ")},\n'
        f"{indent}}})"
    )


def render(result: Result, regenerate: str) -> str:
    out = [
        f"# Generated by tools/gen_module_deps.py from import declarations; do not edit.\n# Regenerate: {regenerate}\n",
        '"""Module deps, implementation deps, and per-source imports of each module target."""\n',
    ]
    for name, table, value in (
        ("MODULE_DEPS", result.deps, _label_value),
        ("MODULE_IMPL_DEPS", result.impl_deps, _label_value),
        ("SRC_IMPORTS", result.src_imports, _src_value),
    ):
        body = "".join(f"    {json.dumps(k)}: {value(table[k], '    ')},\n" for k in sorted(table))
        out.append(f"{name} = {{\n{body}}}\n")
    return "\n".join(out)


# ---------------------------------------------------------------------------
# BUILD wiring check
# ---------------------------------------------------------------------------


def _branch_name(condition: str | None) -> str:
    return "unconditionally" if condition is None else f"under select {condition}"


def check_wiring_packages(
    targets_by_pkg: dict[str, dict[str, Target]],
    results_by_pkg: dict[str, Result],
    config: Config,
    *,
    all_targets: dict[str, dict[str, Target]] | None = None,
) -> list[str]:
    """Compare BUILD wiring with the generated values branch by branch across packages.

    A provider the generator selects under a config_setting must sit in that select() branch,
    and an unconditional provider outside any select(); a union over all branches would let an
    unconditional edge stand in for a conditional one (or the reverse) unnoticed.
    """
    provider_source = all_targets if all_targets is not None else targets_by_pkg
    all_provider_canonical = {
        t.label
        for pkg_targets in provider_source.values()
        for t in pkg_targets.values()
        if t.module_name or t.partitions
    }
    all_provider_canonical |= {normalize_label(label) for label in config.externals.values()}

    errors: list[str] = []
    for pkg, targets in targets_by_pkg.items():
        result = results_by_pkg[pkg]
        provider_labels = {package_label(label, pkg) for label in all_provider_canonical}
        for t in sorted(targets.values(), key=lambda t: t.name):
            for attr, actual, variants in (
                ("deps", t.deps, result.deps[t.name]),
                ("implementation_deps", t.implementation_deps, result.impl_deps[t.name]),
            ):
                want = {
                    None if k is None else package_label(canonical_label(k, pkg), pkg): {
                        package_label(canonical_label(label, pkg), pkg) for label in v
                    }
                    for k, v in variants.items()
                }
                have = {k: set(v) for k, v in actual.items()}
                wanted_somewhere = {label for labels in want.values() for label in labels}
                for condition in sorted(want.keys() | have.keys(), key=lambda k: (k is not None, k or "")):
                    wanted = want.get(condition, set())
                    listed = have.get(condition, set())
                    missing = sorted(wanted - listed)
                    extra = sorted(label for label in listed - wanted if label in provider_labels)
                    where = "" if condition is None else f" under select {condition}"
                    if missing:
                        errors.append(f"{t.display_label}: {attr} lacks generated module providers {missing}{where}")
                    misplaced = [label for label in extra if label in wanted_somewhere]
                    by_hand = [label for label in extra if label not in wanted_somewhere]
                    if by_hand:
                        errors.append(
                            f"{t.display_label}: {attr} lists module providers by hand {by_hand}{where}; "
                            "use the generated values"
                        )
                    for label in misplaced:
                        expected = sorted(
                            (_branch_name(k) for k, v in want.items() if label in v),
                            key=lambda n: n != "unconditionally",
                        )
                        errors.append(
                            f"{t.display_label}: {attr} lists {label} {_branch_name(condition)}, "
                            f"but the generated values list it {' and '.join(expected)}; use the generated values"
                        )
            variants = result.src_imports.get(t.name)
            if variants is None:
                if t.src_imports:
                    errors.append(f"{t.display_label}: sets src_imports but has no C++ sources")
            elif t.src_imports is None:
                errors.append(f"{t.display_label}: missing src_imports = SRC_IMPORTS[{t.name!r}]")
            else:
                want_src = {
                    None if k is None else package_label(canonical_label(k, pkg), pkg): v for k, v in variants.items()
                }
                have_src = {k: {src: sorted(mods) for src, mods in v.items()} for k, v in t.src_imports.items()}
                if want_src != have_src:
                    errors.append(f"{t.display_label}: src_imports differs from SRC_IMPORTS[{t.name!r}]")
    return errors


def check_wiring(targets: dict[str, Target], result: Result, config: Config) -> list[str]:
    """Compare single-package BUILD wiring with the generated values branch by branch."""
    pkg = next(iter(targets.values())).package if targets else ""
    return check_wiring_packages({pkg: targets}, {pkg: result}, config)


# A literal key; computed keys ("prefix_" + name) are covered by the attribute comparison.
_BUILD_KEY = re.compile(r'\b(MODULE_DEPS|MODULE_IMPL_DEPS|SRC_IMPORTS)\s*(?:\.\s*get\s*\(|\[)\s*"([^"]*)"\s*[,\]]')
_ENTRY = re.compile(r'^    "([^"]+)": ', re.M)


def check_build_keys(build_text: str, build_name: str, targets: dict[str, Target]) -> list[str]:
    """Every generated-dict key BUILD reads must name a module target of the package."""
    errors = []
    for m in _BUILD_KEY.finditer(build_text):
        if m.group(2) not in targets:
            line = build_text.count("\n", 0, m.start()) + 1
            errors.append(f'{build_name}:{line}: {m.group(1)} key "{m.group(2)}" names no module target')
    return errors


def missing_entries(current: str, result: Result) -> list[str]:
    """Targets with no entry in the checked-in file (a target added without regenerating)."""
    present = set(_ENTRY.findall(current))
    return sorted(set(result.deps) - present)


# ---------------------------------------------------------------------------
# Cache (regeneration without --check)
# ---------------------------------------------------------------------------

CACHE_VERSION = 3
_WORKSPACE_FILES = ("MODULE.bazel", "MODULE.bazel.lock", ".bazelrc", "user.bazelrc")


def generator_digest() -> str:
    """Digest of this generator: cached query results and unit scans are only as good as the code
    that produced them, so a scanner or parser edit invalidates both."""
    return hashlib.sha256(Path(__file__).read_bytes()).hexdigest()


def _ignored_dirs(root: Path) -> set[str]:
    path = root / ".bazelignore"
    if not path.is_file():
        return set()
    lines = path.read_text(encoding="utf-8").splitlines()
    return {line.strip().strip("/") for line in lines if line.strip() and not line.startswith("#")}


def query_key(
    root: Path, workspace: Path, output: Path | Sequence[Path], config: Path, args: argparse.Namespace
) -> str:
    """Digest of what the query result depends on, short of external repositories: the generator,
    query flags, workspace module/rc files, the config, the content of every BUILD/.bzl/.bazelrc in
    the package tree (not the generated output(s): target facts do not read them), and the names of
    all other files there (a new source can change a glob)."""
    h = hashlib.sha256()

    def add(*parts: str | bytes) -> None:
        for part in parts:
            h.update(part.encode("utf-8") if isinstance(part, str) else part)
            h.update(b"\0")

    add(str(CACHE_VERSION), generator_digest(), args.package, *args.startup_arg, "|", *args.query_arg)
    for name in _WORKSPACE_FILES:
        path = workspace / name
        add(name, path.read_bytes() if path.is_file() else b"<none>")
    add("config", config.read_bytes() if config.is_file() else b"<none>")
    outputs = [output] if isinstance(output, Path) else list(output)
    skip = {*(p.resolve() for p in outputs), config.resolve()}
    ignored = _ignored_dirs(root)
    for dirpath, dirnames, filenames in os.walk(root):
        rel_dir = Path(dirpath).relative_to(root).as_posix()
        rel_dir = "" if rel_dir == "." else rel_dir + "/"
        dirnames[:] = sorted(d for d in dirnames if not d.startswith((".", "bazel-")) and rel_dir + d not in ignored)
        for name in sorted(filenames):
            path = Path(dirpath, name)
            if name in ("BUILD", "BUILD.bazel") or name.endswith((".bzl", ".bazelrc")):
                if path.resolve() not in skip:
                    add(rel_dir + name, path.read_bytes())
            else:
                add(rel_dir + name)
    return h.hexdigest()


def _unit_to_json(unit: Unit) -> dict:
    return {
        "primary": unit.decl_primary,
        "partition": unit.decl_partition,
        "exported": unit.exported,
        "imports": [[i.module, [list(term) for term in i.cond], i.line] for i in unit.imports],
    }


def _unit_from_json(rel: str, data: dict) -> Unit:
    imports = [Import(m, tuple(tuple(term) for term in cond), line) for m, cond, line in data["imports"]]
    return Unit(rel, data["primary"], data["partition"], data["exported"], imports)


def _read_cache(path: Path | None) -> dict:
    if path is None or not path.is_file():
        return {}
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) and data.get("version") == CACHE_VERSION else {}


def _write_cache(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_text(json.dumps(data, separators=(",", ":")), encoding="utf-8")
    os.replace(tmp, path)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------


def find_bazel() -> str:
    for exe in ("bazelisk", "bazel"):
        found = shutil.which(exe)
        if found:
            return found
    raise GenError("bazelisk/bazel not found on PATH; pass --bazel")


@dataclass
class GeneratedPackage:
    package: str
    output_rel: str
    text: str
    result: Result
    targets: dict[str, Target]


def generate_packages(args: argparse.Namespace) -> tuple[dict[str, GeneratedPackage], Config]:
    root = args.package_root.resolve()
    config_path = root / args.config
    config = load_config(config_path)
    packages = config.packages
    root_output = getattr(args, "output", DEFAULT_OUTPUT)
    if root_output != DEFAULT_OUTPUT and "" not in packages:
        raise GenError("--output only applies to the root package; sub-packages always write <pkg>/module_deps.bzl")
    output_rels = {pkg: output_path_for_package(pkg, root_output) for pkg in packages}
    cache_path = None
    if getattr(args, "cache_dir", None) is not None:
        tag = hashlib.sha256(f"{root}|{args.package}".encode()).hexdigest()[:16]
        cache_path = args.cache_dir.resolve() / f"module_deps-{tag}.json"
    cache = _read_cache(cache_path)
    key = None
    if args.query_file:
        lines = args.query_file.read_text(encoding="utf-8").splitlines()
    else:
        workspace = (args.workspace or root).resolve()
        if cache_path is not None:
            key = query_key(root, workspace, [root / rel for rel in output_rels.values()], config_path, args)
        if key is not None and cache.get("query_key") == key:
            lines = cache["query"]
        else:
            query_pkgs = [_join_package(args.package, sub) for sub in packages]
            query_scope: str | list[str] = query_pkgs[0] if len(query_pkgs) == 1 else query_pkgs
            lines = run_query(args.bazel or find_bazel(), workspace, query_scope, args.startup_arg, args.query_arg)
    targets_by_pkg = parse_query_packages(lines, args.package, packages)
    generator = generator_digest()
    # Unit scans are keyed on the source digest and on the scanner that produced them.
    cached_units = cache.get("units", {}) if cache.get("generator") == generator else {}
    units: dict[str, Unit] = {}
    unit_cache: dict[str, list] = {}
    for pkg, pkg_targets in targets_by_pkg.items():
        for t in pkg_targets.values():
            files = [*([t.interface] if t.interface else []), *t.partitions, *t.internal_partitions]
            files += [s for s in t.srcs if Path(s).suffix in CPP_SOURCE_SUFFIXES]
            for rel in files:
                repo_rel = _repo_rel(pkg, rel)
                if repo_rel in units:
                    continue
                data = (root / repo_rel).read_bytes()
                digest = hashlib.sha1(data).hexdigest()
                hit = cached_units.get(repo_rel)
                if hit and hit[0] == digest:
                    units[repo_rel] = _unit_from_json(repo_rel, hit[1])
                else:
                    units[repo_rel] = scan_text(data.decode("utf-8", errors="replace"), repo_rel)
                unit_cache[repo_rel] = [digest, _unit_to_json(units[repo_rel])]
    results_by_pkg = resolve_packages(targets_by_pkg, units, config)
    if cache_path is not None and key is not None:
        _write_cache(
            cache_path,
            {"version": CACHE_VERSION, "generator": generator, "query_key": key, "query": lines, "units": unit_cache},
        )
    regenerate = "python tools/gen_module_deps.py --package-root ."
    if args.regenerate_hint:
        regenerate = args.regenerate_hint
    generated = {
        pkg: GeneratedPackage(
            package=pkg,
            output_rel=output_rels[pkg],
            text=render(results_by_pkg[pkg], regenerate),
            result=results_by_pkg[pkg],
            targets=targets_by_pkg[pkg],
        )
        for pkg in packages
    }
    return generated, config


def generate(args: argparse.Namespace) -> tuple[str, Result, dict[str, Target], Config]:
    generated, config = generate_packages(args)
    if len(generated) != 1:
        raise GenError("generate() expects a single package; use generate_packages() for multi-package configs")
    (pkg_out,) = generated.values()
    return pkg_out.text, pkg_out.result, pkg_out.targets, config


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--package-root", type=Path, default=Path.cwd(), help="Bazel package directory (default: cwd)")
    p.add_argument("--package", default="//", help="label prefix of the package in the query (default: //)")
    p.add_argument("--workspace", type=Path, help="directory to run bazel query in (default: --package-root)")
    p.add_argument(
        "--config", default=DEFAULT_CONFIG, help=f"config, relative to the package (default: {DEFAULT_CONFIG})"
    )
    p.add_argument(
        "--output",
        default=DEFAULT_OUTPUT,
        help=f"output for the root package, relative to --package-root (default: {DEFAULT_OUTPUT}); "
        "sub-packages always write <pkg>/module_deps.bzl",
    )
    p.add_argument("--bazel", help="bazel/bazelisk executable (default: from PATH)")
    p.add_argument("--startup-arg", action="append", default=[], help="bazel startup option (repeatable)")
    p.add_argument("--query-arg", action="append", default=[], help="bazel query option (repeatable)")
    p.add_argument("--query-file", type=Path, help="use saved streamed_jsonproto output instead of running bazel")
    p.add_argument(
        "--cache-dir", type=Path, help="reuse the query result and unit scans across runs (not with --check)"
    )
    p.add_argument("--regenerate-hint", help="command line written into the generated header")
    p.add_argument("--check", action="store_true", help="fail with a diff when the output is stale or BUILD is unwired")
    p.add_argument("-q", "--quiet", action="store_true", help="print warnings only")
    args = p.parse_args(argv)
    if args.check and args.cache_dir:
        p.error("--check always queries and scans afresh; drop --cache-dir")
    try:
        generated, config = generate_packages(args)
    except GenError as exc:
        print(f"gen_module_deps: error: {exc}", file=sys.stderr)
        return 2
    for pkg_out in generated.values():
        for warning in pkg_out.result.warnings:
            print(f"gen_module_deps: warning: {warning}", file=sys.stderr)
    root = args.package_root.resolve()
    if args.check:
        errors: list[str] = []
        all_targets = {pkg: pkg_out.targets for pkg, pkg_out in generated.items()}
        for pkg, pkg_out in generated.items():
            output = root / pkg_out.output_rel
            current = output.read_text(encoding="utf-8").replace("\r\n", "\n") if output.is_file() else ""
            errors += [
                f"{pkg_out.output_rel} has no entry for {pkg_out.targets[name].display_label}; rerun without --check"
                for name in missing_entries(current, pkg_out.result)
            ]
            pkg_dir = root / pkg if pkg else root
            build = next((pkg_dir / n for n in ("BUILD.bazel", "BUILD") if (pkg_dir / n).is_file()), None)
            if build is not None:
                build_rel = _repo_rel(pkg, build.name)
                errors += check_build_keys(build.read_text(encoding="utf-8"), build_rel, pkg_out.targets)
            if current != pkg_out.text:
                sys.stdout.writelines(
                    difflib.unified_diff(
                        current.splitlines(keepends=True),
                        pkg_out.text.splitlines(keepends=True),
                        f"{pkg_out.output_rel} (checked in)",
                        f"{pkg_out.output_rel} (generated)",
                    )
                )
                errors.append(f"{output} is stale; rerun without --check")
            else:
                errors += check_wiring_packages(
                    {pkg: pkg_out.targets},
                    {pkg: pkg_out.result},
                    config,
                    all_targets=all_targets,
                )
        if errors:
            print("\n".join(f"gen_module_deps: {e}" for e in errors), file=sys.stderr)
            return 1
        if not args.quiet:
            if len(generated) == 1:
                (pkg_out,) = generated.values()
                print(f"gen_module_deps: {root / pkg_out.output_rel} is up to date ({len(pkg_out.targets)} targets)")
            else:
                total = sum(len(pkg_out.targets) for pkg_out in generated.values())
                print(f"gen_module_deps: {len(generated)} package(s) up to date ({total} targets)")
        return 0
    for pkg_out in generated.values():
        output = root / pkg_out.output_rel
        current = output.read_text(encoding="utf-8").replace("\r\n", "\n") if output.is_file() else ""
        if current != pkg_out.text:
            output.parent.mkdir(parents=True, exist_ok=True)
            with output.open("w", encoding="utf-8", newline="\n") as f:
                f.write(pkg_out.text)
            print(f"gen_module_deps: wrote {output} ({len(pkg_out.targets)} targets)")
        elif not args.quiet:
            print(f"gen_module_deps: {output} is up to date ({len(pkg_out.targets)} targets)")
    return 0


if __name__ == "__main__":
    os.environ.setdefault("PYTHONUTF8", "1")
    sys.exit(main())
