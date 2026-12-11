#!/usr/bin/env python3
"""Write <package>/bazel/module_deps.bzl: module deps derived from import declarations.

Every `cc_module_library` / `cc_module_binary` / `cc_module_test` in one Bazel package
gets three generated values, keyed by target name:

  MODULE_DEPS[t]       providers of the modules that t's interface and partition units
                       import (public `deps`)
  MODULE_IMPL_DEPS[t]  providers imported only by t's C++ sources and internal partitions
                       (`implementation_deps`)
  SRC_IMPORTS[t]       {package-relative C++ source: [module names]} for `src_imports`;
                       present only for targets with C++ sources

Target facts (srcs, interface, module_name, partitions, internal_partitions, local_defines)
come from `bazel query ... --output=streamed_jsonproto`. Unit facts come from the sources:
`export module X;`, `module X;`, `module X:p;`, `[export] import X;` and `import :p;`
(resolved against the unit's primary module). A non-partition implementation unit
`module X;` imports X implicitly. Modules from other repositories map to labels through
the package's config file (default <package>/bazel/module_deps.json):

  {
    "externals": {"loia.core": "@loia//:core", ...},
    "local_macros": ["TEST_HAS_ENGRAVING"],
    "config_macros": {"ENGRAVE_PLAYBACK_HARNESS": "//bazel:playback_harness_enabled"}
  }

Imports under `#if` are decided per target when the condition only uses `local_macros`
(defined iff in the target's local_defines), become a `select()` on the mapped
config_setting for `config_macros`, and otherwise count for every branch with a warning.

    tools/gen_module_deps.py --package-root .            rewrite bazel/module_deps.bzl
    tools/gen_module_deps.py --package-root . --check    exit 1 with a diff when stale, or
                                                         when BUILD does not use the values

--check also verifies the BUILD wiring: each target's deps / implementation_deps contain the
generated providers, no other module provider is listed by hand, and src_imports matches.
Output is deterministic: sorted keys and labels, LF endings.
"""

from __future__ import annotations

import argparse
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

RULE_KINDS = ("cc_module_library", "cc_module_binary", "cc_module_test")
CPP_SOURCE_SUFFIXES = frozenset({".cpp", ".cc", ".cxx", ".c++"})
DEFAULT_CONFIG = "bazel/module_deps.json"
DEFAULT_OUTPUT = "bazel/module_deps.bzl"

_IDENT = r"[A-Za-z_]\w*"
_MODULE_NAME = rf"{_IDENT}(?:\s*\.\s*{_IDENT})*"
_MODULE_DECL = re.compile(
    rf"^\s*(export\s+)?module\s+({_MODULE_NAME})\s*(?::\s*({_MODULE_NAME}))?\s*(?:\[\[.*\]\])?\s*;"
)
_MODULE_OTHER = re.compile(r"^\s*(?:export\s+)?module\s*(?::\s*private\s*)?;")
_IMPORT = re.compile(
    rf"^\s*(?:export\s+)?import\s+(?::\s*({_MODULE_NAME})|({_MODULE_NAME})(?:\s*:\s*({_MODULE_NAME}))?)\s*;"
)
_HEADER_UNIT = re.compile(r"^\s*(?:export\s+)?import\s*[<\"]")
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
    text = path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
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
    deps: list[str]
    implementation_deps: list[str]
    src_imports: dict[str, list[str]] | None


def _attr_map(rule: dict) -> dict[str, dict]:
    return {a["name"]: a for a in rule.get("attribute", [])}


def parse_query(lines: list[str], package: str) -> dict[str, Target]:
    """Parse streamed_jsonproto lines; `package` is the label prefix of the package (`//`, `@engrave//`)."""
    prefix = package + ":"

    def local(label: str) -> str:
        if not label.startswith(prefix):
            raise GenError(f"{label} is outside package {package}")
        return label[len(prefix) :]

    def dep_label(label: str) -> str:
        return ":" + label[len(prefix) :] if label.startswith(prefix) else normalize_label(label)

    targets: dict[str, Target] = {}
    for raw in lines:
        if not raw.strip():
            continue
        record = json.loads(raw)
        rule = record.get("rule")
        if not rule or rule.get("ruleClass") not in RULE_KINDS:
            continue
        attrs = _attr_map(rule)

        def strings(name: str) -> list[str]:
            return list(attrs.get(name, {}).get("stringListValue", []))

        def keyed(name: str) -> dict[str, str]:
            entries = attrs.get(name, {}).get("labelKeyedStringDictValue", [])
            return {local(e["key"]): e["value"] for e in entries}

        name = local(rule["name"])
        interface = attrs.get("interface", {}).get("stringValue") or None
        module_name = attrs.get("module_name", {}).get("stringValue") or None
        src_imports_attr = attrs.get("src_imports", {})
        src_imports = None
        if src_imports_attr.get("explicitlySpecified"):
            src_imports = {e["key"]: list(e.get("value", [])) for e in src_imports_attr.get("stringListDictValue", [])}
        targets[name] = Target(
            name=name,
            kind=rule["ruleClass"],
            srcs=[local(s) for s in strings("srcs")],
            interface=local(interface) if interface else None,
            module_name=module_name,
            partitions=keyed("partitions"),
            internal_partitions=keyed("internal_partitions"),
            local_defines={d.split("=", 1)[0] for d in strings("local_defines")},
            deps=[dep_label(d) for d in strings("deps")],
            implementation_deps=[dep_label(d) for d in strings("implementation_deps")],
            src_imports=src_imports,
        )
    if not targets:
        raise GenError(f"bazel query found no {'/'.join(RULE_KINDS)} targets in {package}")
    return targets


def run_query(bazel: str, workspace: Path, package: str, startup: list[str], query_args: list[str]) -> list[str]:
    expr = f'kind("{"|".join(RULE_KINDS)}", {package}:*)'
    cmd = [bazel, *startup, "query", *query_args, "--output=streamed_jsonproto", expr]
    r = subprocess.run(cmd, cwd=workspace, capture_output=True, text=True, encoding="utf-8", check=False)
    if r.returncode != 0:
        raise GenError(f"bazel query failed ({r.returncode}): {' '.join(cmd)}\n{r.stderr[-6000:]}")
    return r.stdout.splitlines()


_MISSING_KEY = re.compile(r'key "([^"]+)" not found in dictionary')
_BOOTSTRAP = "MODULE_DEPS = {}\nMODULE_IMPL_DEPS = {}\nSRC_IMPORTS = {}\n"


def query_with_bootstrap(output: Path, run) -> list[str]:
    """Runs `run()` (the query); BUILD cannot load while it indexes a target the .bzl lacks (a new target),
    so such keys get empty placeholder entries until the query passes. The .bzl is restored afterwards."""
    original = output.read_bytes() if output.is_file() else None
    text = original.decode("utf-8") if original is not None else _BOOTSTRAP
    added: list[str] = []
    try:
        if original is None:
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(text, encoding="utf-8", newline="\n")
        while True:
            try:
                return run()
            except GenError as exc:
                missing = _MISSING_KEY.search(str(exc))
                if not missing or missing.group(1) in added or len(added) >= 200:
                    raise
            key = json.dumps(missing.group(1))
            added.append(missing.group(1))
            text += f"MODULE_DEPS.setdefault({key}, [])\nMODULE_IMPL_DEPS.setdefault({key}, [])\n"
            text += f"SRC_IMPORTS.setdefault({key}, {{}})\n"
            output.write_text(text, encoding="utf-8", newline="\n")
    finally:
        if original is None:
            output.unlink(missing_ok=True)
        elif added:
            output.write_bytes(original)


# ---------------------------------------------------------------------------
# Resolution
# ---------------------------------------------------------------------------


@dataclass
class Config:
    externals: dict[str, str]
    local_macros: frozenset[str]
    config_macros: dict[str, str]


def load_config(path: Path) -> Config:
    data = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    unknown = set(data) - {"externals", "local_macros", "config_macros", "$comment"}
    if unknown:
        raise GenError(f"{path}: unknown keys {sorted(unknown)}")
    return Config(
        externals=dict(data.get("externals", {})),
        local_macros=frozenset(data.get("local_macros", [])),
        config_macros=dict(data.get("config_macros", {})),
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


def resolve(targets: dict[str, Target], units: dict[str, Unit], config: Config) -> Result:
    providers: dict[str, str] = {}  # module name -> label

    def provide(module: str, label: str) -> None:
        other = providers.get(module)
        if other is not None and other != label:
            raise GenError(f"module {module} is provided by both {other} and {label}")
        providers[module] = label

    for module, label in config.externals.items():
        provide(module, label)
    own_modules: dict[str, set[str]] = {}
    for t in targets.values():
        own: set[str] = set()
        if t.module_name:
            provide(t.module_name, ":" + t.name)
            own.add(t.module_name)
        for module in t.partitions.values():
            provide(module, ":" + t.name)
            own.add(module)
        own.update(t.internal_partitions.values())
        own_modules[t.name] = own

    # Check declarations against the BUILD facts.
    for t in targets.values():
        # exported: True / False, or None when either is fine (a non-exported partition may be an interface).
        expected: list[tuple[str, str, bool | None]] = []
        if t.interface:
            module = t.module_name or ""
            expected.append((t.interface, module, None if ":" in module else True))
        expected += [(src, m, True) for src, m in t.partitions.items()]
        expected += [(src, m, False) for src, m in t.internal_partitions.items()]
        for src, module, exported in expected:
            unit = units[src]
            if unit.declared != module or exported not in (None, unit.exported):
                decl = ("export " if unit.exported else "") + f"module {unit.declared}"
                raise GenError(f"{src}: declares `{decl}` but :{t.name} lists it as {module}")

    warnings: list[str] = []
    result = Result({}, {}, {}, warnings)
    for t in sorted(targets.values(), key=lambda t: t.name):
        own = own_modules[t.name]
        iface_srcs = ([t.interface] if t.interface else []) + list(t.partitions)
        impl_srcs = list(t.internal_partitions)
        cpp_srcs = sorted(s for s in t.srcs if Path(s).suffix in CPP_SOURCE_SUFFIXES)
        public: dict[str | None, set[str]] = {}
        private: dict[str | None, set[str]] = {}
        per_src: dict[str, list[tuple[str, tuple]]] = {}

        def unit_imports(src: str) -> list[tuple[str, tuple]]:
            unit = units[src]
            found: list[tuple[str, tuple]] = []
            if unit.decl_primary and not unit.exported and not unit.decl_partition:
                found.append((unit.decl_primary, ()))  # `module X;` imports X
            for imp in unit.imports:
                name = imp.module
                if name.startswith(":"):
                    if not unit.decl_primary:
                        raise GenError(f"{src}:{imp.line}: partition import {name} outside a named module")
                    name = unit.decl_primary + name
                where = f"{src}:{imp.line} (:{t.name})"
                included, symbolic = _evaluate(imp.cond, t, config, where, warnings)
                if included:
                    found.append((name, symbolic))
            return found

        def add(bucket: dict[str | None, set[str]], src: str, module: str, symbolic: tuple) -> None:
            if module in own:
                return
            label = providers.get(module)
            if label is None:
                raise GenError(f"{src}: imports {module}, which no target in the package or externals entry provides")
            setting = config.config_macros[symbolic[0][0]] if symbolic else None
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
                raise GenError(f":{t.name}: C++ sources depend on more than one config macro: {sorted(settings)}")
            variants: dict[str | None, dict[str, list[str]]] = {}
            for setting_macro in [None, *settings]:
                variants[config.config_macros[setting_macro] if setting_macro else None] = {
                    src: sorted({m for m, sym in found if not sym or sym[0][0] == setting_macro})
                    for src, found in per_src.items()
                }
            result.src_imports[t.name] = variants
    return result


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


def check_wiring(targets: dict[str, Target], result: Result, config: Config) -> list[str]:
    provider_labels = {":" + t.name for t in targets.values() if t.module_name or t.partitions}
    provider_labels |= {normalize_label(label) for label in config.externals.values()}
    errors: list[str] = []
    for t in sorted(targets.values(), key=lambda t: t.name):
        for attr, actual, variants in (
            ("deps", t.deps, result.deps[t.name]),
            ("implementation_deps", t.implementation_deps, result.impl_deps[t.name]),
        ):
            want = {normalize_label(label) for labels in variants.values() for label in labels}
            have = set(actual)
            missing = sorted(want - have)
            extra = sorted(label for label in have - want if label in provider_labels)
            if missing:
                errors.append(f":{t.name}: {attr} lacks generated module providers {missing}")
            if extra:
                errors.append(f":{t.name}: {attr} lists module providers by hand {extra}; use the generated values")
        variants = result.src_imports.get(t.name)
        if variants is None:
            if t.src_imports:
                errors.append(f":{t.name}: sets src_imports but has no C++ sources")
        elif t.src_imports is None:
            errors.append(f":{t.name}: missing src_imports = SRC_IMPORTS[{t.name!r}]")
        elif len(variants) == 1 and {k: sorted(v) for k, v in t.src_imports.items()} != variants[None]:
            errors.append(f":{t.name}: src_imports differs from SRC_IMPORTS[{t.name!r}]")
    return errors


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------


def find_bazel() -> str:
    for exe in ("bazelisk", "bazel"):
        found = shutil.which(exe)
        if found:
            return found
    raise GenError("bazelisk/bazel not found on PATH; pass --bazel")


def generate(args: argparse.Namespace) -> tuple[str, Result, dict[str, Target], Config]:
    root = args.package_root.resolve()
    config = load_config(root / args.config)
    if args.query_file:
        lines = args.query_file.read_text(encoding="utf-8").splitlines()
    else:
        workspace = (args.workspace or root).resolve()
        bazel = args.bazel or find_bazel()
        lines = query_with_bootstrap(
            root / args.output,
            lambda: run_query(bazel, workspace, args.package, args.startup_arg, args.query_arg),
        )
    targets = parse_query(lines, args.package)
    units: dict[str, Unit] = {}
    for t in targets.values():
        files = [*([t.interface] if t.interface else []), *t.partitions, *t.internal_partitions]
        files += [s for s in t.srcs if Path(s).suffix in CPP_SOURCE_SUFFIXES]
        for rel in files:
            if rel not in units:
                units[rel] = scan_unit(root / rel, rel)
    result = resolve(targets, units, config)
    regenerate = "python tools/gen_module_deps.py --package-root ."
    if args.regenerate_hint:
        regenerate = args.regenerate_hint
    return render(result, regenerate), result, targets, config


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--package-root", type=Path, default=Path.cwd(), help="Bazel package directory (default: cwd)")
    p.add_argument("--package", default="//", help="label prefix of the package in the query (default: //)")
    p.add_argument("--workspace", type=Path, help="directory to run bazel query in (default: --package-root)")
    p.add_argument(
        "--config", default=DEFAULT_CONFIG, help=f"config, relative to the package (default: {DEFAULT_CONFIG})"
    )
    p.add_argument(
        "--output", default=DEFAULT_OUTPUT, help=f"output, relative to the package (default: {DEFAULT_OUTPUT})"
    )
    p.add_argument("--bazel", help="bazel/bazelisk executable (default: from PATH)")
    p.add_argument("--startup-arg", action="append", default=[], help="bazel startup option (repeatable)")
    p.add_argument("--query-arg", action="append", default=[], help="bazel query option (repeatable)")
    p.add_argument("--query-file", type=Path, help="use saved streamed_jsonproto output instead of running bazel")
    p.add_argument("--regenerate-hint", help="command line written into the generated header")
    p.add_argument("--check", action="store_true", help="fail with a diff when the output is stale or BUILD is unwired")
    p.add_argument("-q", "--quiet", action="store_true", help="print warnings only")
    args = p.parse_args(argv)
    try:
        text, result, targets, config = generate(args)
    except GenError as exc:
        print(f"gen_module_deps: error: {exc}", file=sys.stderr)
        return 2
    for warning in result.warnings:
        print(f"gen_module_deps: warning: {warning}", file=sys.stderr)
    output = args.package_root.resolve() / args.output
    current = output.read_text(encoding="utf-8").replace("\r\n", "\n") if output.is_file() else ""
    if args.check:
        if current != text:
            sys.stdout.writelines(
                difflib.unified_diff(
                    current.splitlines(keepends=True),
                    text.splitlines(keepends=True),
                    f"{args.output} (checked in)",
                    f"{args.output} (generated)",
                )
            )
            print(f"gen_module_deps: {output} is stale; rerun without --check", file=sys.stderr)
            return 1
        errors = check_wiring(targets, result, config)
        if errors:
            print("\n".join(f"gen_module_deps: {e}" for e in errors), file=sys.stderr)
            return 1
        if not args.quiet:
            print(f"gen_module_deps: {output} is up to date ({len(targets)} targets)")
        return 0
    if current != text:
        output.parent.mkdir(parents=True, exist_ok=True)
        with output.open("w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"gen_module_deps: wrote {output} ({len(targets)} targets)")
    elif not args.quiet:
        print(f"gen_module_deps: {output} is up to date ({len(targets)} targets)")
    return 0


if __name__ == "__main__":
    os.environ.setdefault("PYTHONUTF8", "1")
    sys.exit(main())
