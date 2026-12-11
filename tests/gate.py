#!/usr/bin/env python3
"""Public C++ boundary gate. See README.md for coverage and invocation."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import zipfile
from collections.abc import Iterable
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from pathlib import Path

from engrave_testing import golden as g
from engrave_testing.dependencies import validate_dependencies
from engrave_testing.inventory import golden_inventory, validate_actual, validate_allow_usage
from engrave_testing.paths import REPO_ROOT, pixi_env
from engrave_testing.public_output import (
    compare,
    describe_audio_file,
    describe_render,
    describe_render_pdf,
    probe_command,
)

PROFILES = ("release", "dist", "debug", "releasedbg", "asan", "tsan")
# Binaries of //:engine_tests the gate runs; staging fails when the build did not produce one.
ENGINE_TEST_BINARIES = (
    "archive_test",
    "assets_test",
    "cxxabi_partial_override_test",
    "engine_audio_probe",
    "engrave_core_tests",
    "engrave_output_probe",
    "engrave_output_test",
    "engraving_playback_tests",
    "example_embedder",
    "excerpts_test",
    "import_export_probe",
    "mpe_tests",
    "semantic_dump",
    "write470_probe",
)
GOLDEN_BINARIES = ("engrave_output_probe", "semantic_dump")


def _find_bazel(env_prefix: Path) -> str:
    found_bazel = shutil.which("bazel")
    if found_bazel:
        return found_bazel
    candidates = [
        env_prefix / "Library/bin/bazelisk.exe",
        env_prefix / "bin/bazelisk",
        env_prefix / "Library/bin/bazel.exe",
        env_prefix / "bin/bazel",
    ]
    for cand in candidates:
        if cand.is_file():
            return str(cand)
    found_bazelisk = shutil.which("bazelisk")
    if found_bazelisk:
        return found_bazelisk
    raise RuntimeError("bazelisk/bazel not found; run `pixi install` or add bazel to PATH")


def _sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _is_stageable(src: Path) -> bool:
    """Whether a build output is a binary or runtime library the gate runs from the staging dir.

    A missing output counts when its name allows it, so it is reported instead of skipped."""
    if os.name == "nt":
        return src.suffix.lower() in {".exe", ".dll"}
    if src.suffix == ".so" or ".so." in src.name:
        return True
    if src.suffix in {".a", ".o", ".h", ".pch", ".pcm"}:
        return False
    return not src.exists() or os.access(src, os.X_OK)


def _stage_bep_outputs(bep_path: Path, out_dir: Path, expected: Iterable[str] = ()) -> list[Path]:
    """Copy the executables and runtime libraries a Bazel build reported in its BEP into `out_dir`.

    Fails when the BEP names a file set it never defines, an output it names is missing, nothing
    is staged, or an `expected` binary (base name without suffix) is not among the staged files.
    A file already in `out_dir` is kept only when its content is identical (SHA-256), never on
    matching size and mtime. Returns the staged destination paths."""
    named_sets: dict[str, dict] = {}
    root_ids: dict[str, list[str]] = {"default": [], "runtime_dynamic_libraries": []}
    for line in bep_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line.strip():
            continue
        event = json.loads(line)
        if "namedSetOfFiles" in event:
            set_id = event.get("id", {}).get("namedSet", {}).get("id")
            if set_id:
                named_sets[set_id] = event["namedSetOfFiles"]
        elif "completed" in event:
            for group in event["completed"].get("outputGroup", []):
                if (name := group.get("name")) in root_ids:
                    for fs in group.get("fileSets", []):
                        if "id" in fs:
                            root_ids[name].append(fs["id"])

    visited: set[str] = set()
    # Default outputs take precedence over runtime files with the same basename.
    stack = root_ids["runtime_dynamic_libraries"] + root_ids["default"]
    if not stack:
        raise RuntimeError(f"{bep_path}: the build reported no output file sets to stage")
    files: list[Path] = []
    undefined: list[str] = []
    while stack:
        sid = stack.pop()
        if sid in visited:
            continue
        visited.add(sid)
        if sid not in named_sets:
            undefined.append(sid)
            continue
        node = named_sets[sid]
        for f in node.get("files", []):
            uri = f.get("uri")
            if uri:
                parsed = urllib.parse.urlparse(uri)
                if parsed.scheme == "file":
                    files.append(Path(urllib.request.url2pathname(parsed.path)))
        for child in node.get("fileSets", []):
            if "id" in child:
                stack.append(child["id"])

    if undefined:
        raise RuntimeError(f"{bep_path}: output file sets {sorted(undefined)} are referenced but never defined")

    def fold(name: str) -> str:
        return name.casefold() if os.name == "nt" else name

    sources = [src for src in files if _is_stageable(src)]
    missing = sorted({str(src) for src in sources if not src.is_file()})
    if missing:
        raise RuntimeError(f"{bep_path}: build outputs missing on disk: {missing}")
    if not sources:
        raise RuntimeError(f"{bep_path}: no executables or runtime libraries among {len(files)} reported output(s)")

    out_dir.mkdir(parents=True, exist_ok=True)
    staged: dict[str, Path] = {}
    for src in sources:
        name = fold(src.name)
        if name in staged:
            continue
        dst = out_dir / src.name
        staged[name] = dst
        if dst.is_file() and dst.stat().st_size == src.stat().st_size and _sha256(dst) == _sha256(src):
            continue
        if dst.exists():
            os.chmod(dst, 0o755)
            dst.unlink()
        shutil.copy2(src, dst)
        os.chmod(dst, 0o755)

    suffix = ".exe" if os.name == "nt" else ""
    absent = sorted(name for name in expected if fold(name + suffix) not in staged)
    if absent:
        raise RuntimeError(f"{bep_path}: expected binaries were not staged: {absent}")
    return list(staged.values())


_PRODUCTION_SOURCE_EXTENSIONS = frozenset(
    {
        ".h",
        ".hh",
        ".hpp",
        ".hxx",
        ".inl",
        ".c",
        ".cc",
        ".cpp",
        ".cxx",
        ".m",
        ".mm",
        ".ixx",
        ".cppm",
        ".ccm",
    }
)
_PRODUCTION_HEADER_EXTENSIONS = frozenset({".h", ".hh", ".hpp", ".hxx", ".inl"})
_PRODUCTION_MODULE_INTERFACE_EXTENSIONS = frozenset({".cppm", ".ixx", ".ccm"})
_PRODUCTION_INTERFACE_EXTENSIONS = _PRODUCTION_HEADER_EXTENSIONS | _PRODUCTION_MODULE_INTERFACE_EXTENSIONS
_PRODUCTION_INCLUDE_DIRECTIVE = re.compile(r'^\s*#\s*include\s*(?:<([^>]+)>|"([^"]+)")')
_FORBIDDEN_PRODUCTION_IMPORT_RE = re.compile(
    r'^\s*(?:export\s+)?import\s+(?:std(?:\.compat)?\s*;|<[^>]+>\s*;|"[^"]+"\s*;)',
    re.MULTILINE,
)
_DIRECTIVE_QUOTED_PREFIX_RE = re.compile(r"^\s*(?:#\s*include|(?:export\s+)?import)\s+$")

# C++ STL headers, <c*> C-wrapper headers, and banned C integer/limit headers
# (replaced by @loia headers in engine production code).
_FORBIDDEN_PRODUCTION_STD_HEADERS = frozenset(
    {
        "algorithm",
        "any",
        "array",
        "assert.h",
        "atomic",
        "barrier",
        "bit",
        "bitset",
        "cassert",
        "ccomplex",
        "cctype",
        "cerrno",
        "cfenv",
        "cfloat",
        "charconv",
        "chrono",
        "cinttypes",
        "ciso646",
        "climits",
        "clocale",
        "cmath",
        "codecvt",
        "compare",
        "complex",
        "concepts",
        "condition_variable",
        "coroutine",
        "csetjmp",
        "csignal",
        "cstdalign",
        "cstdarg",
        "cstdbool",
        "cstddef",
        "cstdint",
        "cstdio",
        "cstdlib",
        "cstring",
        "ctgmath",
        "ctime",
        "cuchar",
        "cwchar",
        "cwctype",
        "deque",
        "errno.h",
        "exception",
        "execution",
        "expected",
        "filesystem",
        "flat_map",
        "flat_set",
        "float.h",
        "format",
        "forward_list",
        "fstream",
        "functional",
        "future",
        "generator",
        "hazard_pointer",
        "initializer_list",
        "inplace_vector",
        "inttypes.h",
        "iomanip",
        "ios",
        "iosfwd",
        "iostream",
        "istream",
        "iterator",
        "latch",
        "limits",
        "limits.h",
        "linalg",
        "list",
        "locale",
        "map",
        "math.h",
        "mdspan",
        "memory",
        "memory_resource",
        "mutex",
        "new",
        "numbers",
        "numeric",
        "optional",
        "ostream",
        "print",
        "queue",
        "random",
        "ranges",
        "ratio",
        "rcu",
        "regex",
        "scoped_allocator",
        "semaphore",
        "set",
        "shared_mutex",
        "source_location",
        "span",
        "spanstream",
        "sstream",
        "stack",
        "stacktrace",
        "stddef.h",
        "stdexcept",
        "stdfloat",
        "stdint.h",
        "stop_token",
        "streambuf",
        "string",
        "string.h",
        "string_view",
        "strstream",
        "syncstream",
        "system_error",
        "text_encoding",
        "thread",
        "tuple",
        "type_traits",
        "typeindex",
        "typeinfo",
        "unordered_map",
        "unordered_set",
        "utility",
        "valarray",
        "variant",
        "vector",
        "version",
    }
)

# OS/platform headers forbidden in production headers (.h/.hh/.hpp/.hxx/.inl);
# compared case-insensitively so <Windows.h> and <windows.h> are both caught.
_FORBIDDEN_HEADER_OS_HEADERS = frozenset(
    {
        "aclapi.h",
        "combaseapi.h",
        "direct.h",
        "dirent.h",
        "dlfcn.h",
        "fcntl.h",
        "io.h",
        "netdb.h",
        "objbase.h",
        "poll.h",
        "process.h",
        "pthread.h",
        "sddl.h",
        "shellapi.h",
        "shlobj.h",
        "spawn.h",
        "termios.h",
        "unistd.h",
        "winbase.h",
        "windows.h",
        "winnt.h",
        "winsock2.h",
        "ws2tcpip.h",
    }
)
_FORBIDDEN_HEADER_OS_PREFIXES = ("sys/", "linux/", "netinet/", "arpa/")
_FORBIDDEN_PRODUCTION_RTTI_RE = re.compile(r"\b(dynamic_cast|typeid)\b")


def _strip_cpp_comments_and_strings(text: str, *, preserve_directive_quotes: bool = False) -> str:
    """Replace C/C++ comments and string/char literals with spaces while preserving line numbers.

    When preserve_directive_quotes is True, single-line header-name quotes immediately following
    ``#include`` or ``[export] import`` on a line are retained verbatim so directive scanners can
    still catch quoted includes and quoted header-unit imports while ignoring comments and raw
    or ordinary string literals.
    """
    out: list[str] = []
    line_start_idx = 0
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""

        if ch == "/" and nxt == "/":
            i += 2
            while i < n and text[i] != "\n":
                i += 1
            continue

        if ch == "/" and nxt == "*":
            out.append("  ")
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    out.append("  ")
                    i += 2
                    break
                if text[i] == "\n":
                    out.append("\n")
                    line_start_idx = len(out)
                else:
                    out.append(" ")
                i += 1
            continue

        raw_start = None
        if ch == "R" and nxt == '"':
            raw_start = i + 2
        elif ch in ("u", "U", "L"):
            if text[i : i + 3] in ('uR"', 'UR"', 'LR"'):
                raw_start = i + 3
            elif text[i : i + 4] == 'u8R"':
                raw_start = i + 4
        if raw_start is not None:
            paren = text.find("(", raw_start)
            if paren != -1 and "\n" not in text[raw_start:paren] and paren - raw_start <= 16:
                delim = text[raw_start:paren]
                end_seq = f'){delim}"'
                end_idx = text.find(end_seq, paren + 1)
                if end_idx != -1:
                    end_pos = end_idx + len(end_seq)
                    for c in text[i:end_pos]:
                        if c == "\n":
                            out.append("\n")
                            line_start_idx = len(out)
                        else:
                            out.append(" ")
                    i = end_pos
                    continue

        if ch == '"':
            keep_quotes = preserve_directive_quotes and bool(
                _DIRECTIVE_QUOTED_PREFIX_RE.match("".join(out[line_start_idx:]))
            )
            out.append('"' if keep_quotes else " ")
            i += 1
            while i < n:
                c = text[i]
                if not keep_quotes and c == "\\" and i + 1 < n:
                    if text[i + 1] == "\n":
                        out.append("\n")
                        line_start_idx = len(out)
                    else:
                        out.append(" ")
                    i += 2
                    continue
                if c == "\n":
                    out.append("\n")
                    line_start_idx = len(out)
                    i += 1
                    if keep_quotes:
                        break
                    continue
                out.append(c if keep_quotes else " ")
                i += 1
                if c == '"':
                    break
            continue

        if ch == "'":
            prev = text[i - 1] if i > 0 else ""
            if prev.isalnum() or prev == "_":
                out.append(ch)
                i += 1
                continue
            out.append(" ")
            i += 1
            while i < n:
                c = text[i]
                if c == "\\" and i + 1 < n:
                    out.append(" ")
                    i += 2
                    continue
                if c == "\n":
                    out.append("\n")
                    line_start_idx = len(out)
                else:
                    out.append(" ")
                i += 1
                if c == "'":
                    break
            continue

        out.append(ch)
        if ch == "\n":
            line_start_idx = len(out)
        i += 1
    return "".join(out)


def _strip_cpp_comments_for_directives(text: str) -> str:
    return _strip_cpp_comments_and_strings(text, preserve_directive_quotes=True)


def audit_production_includes(engine_source: Path) -> list[str]:
    """Audit production C/C++ files under engrave/, muse/, and src/."""
    root = engine_source.resolve()
    files: list[Path] = []
    for top in ("engrave", "muse", "src"):
        base = root / top
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix.lower() not in _PRODUCTION_SOURCE_EXTENSIONS:
                continue
            rel_parts = path.relative_to(root).parts
            if "tests" in rel_parts or "thirdparty" in rel_parts:
                continue
            files.append(path)

    errors: list[str] = []
    if (root / "bazel/pch").exists():
        errors.append("bazel/pch/: legacy PCH directory must remain retired in the pure-module build")
    for source in files:
        rel_path = source.relative_to(root).as_posix()
        suffix = source.suffix.lower()
        is_interface = suffix in _PRODUCTION_INTERFACE_EXTENSIONS
        text = source.read_text(encoding="utf-8", errors="replace")
        directive_text = _strip_cpp_comments_for_directives(text) if ("include" in text or "import" in text) else text
        for lineno, line in enumerate(directive_text.splitlines(), 1):
            match = _PRODUCTION_INCLUDE_DIRECTIVE.match(line)
            if not match:
                continue
            target = match.group(1) or match.group(2)
            if target in _FORBIDDEN_PRODUCTION_STD_HEADERS:
                errors.append(f"{rel_path}:{lineno}: forbidden std/C header {target!r}")
                continue
            lower_target = target.casefold()
            if is_interface and (
                lower_target in _FORBIDDEN_HEADER_OS_HEADERS or lower_target.startswith(_FORBIDDEN_HEADER_OS_PREFIXES)
            ):
                kind = "module interface" if suffix in _PRODUCTION_MODULE_INTERFACE_EXTENSIONS else "header"
                errors.append(f"{rel_path}:{lineno}: OS/platform header {target!r} must not be included from a {kind}")
        if "dynamic_cast" in text or "typeid" in text:
            stripped = _strip_cpp_comments_and_strings(text)
            for rtti_match in _FORBIDDEN_PRODUCTION_RTTI_RE.finditer(stripped):
                lineno = stripped.count("\n", 0, rtti_match.start()) + 1
                errors.append(f"{rel_path}:{lineno}: forbidden RTTI construct {rtti_match.group(0)!r} (-fno-rtti)")
        if "import" in text:
            for imp_match in _FORBIDDEN_PRODUCTION_IMPORT_RE.finditer(directive_text):
                lineno = directive_text.count("\n", 0, imp_match.start()) + 1
                errors.append(
                    f"{rel_path}:{lineno}: forbidden module import {imp_match.group(0).strip()!r} (no std/header-unit imports)"
                )
    return errors


def main():
    validate_dependencies()
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--engine-source", type=Path, default=REPO_ROOT)
    for name in ("assets", "output"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument(
        "--build-dir",
        type=Path,
        help="Build output directory (default: <engine-source>/build/gate-<profile>)",
    )
    p.add_argument(
        "--repo-cache",
        type=Path,
        help="Bazel repository cache directory (default: <engine-source>/build/.bazel_repo_cache)",
    )
    p.add_argument(
        "--disk-cache",
        type=Path,
        help="Bazel action disk cache directory (default: <engine-source>/build/.bazel_disk_cache)",
    )
    p.add_argument(
        "--profile",
        choices=PROFILES,
        default="release",
        help="Bazel build profile (default: release)",
    )
    p.add_argument(
        "--pixi-manifest",
        type=Path,
        help="pixi.toml whose default environment provides test font fixtures (default: the engine source's)",
    )
    p.add_argument("-j", "--jobs", type=int, default=8, help="Compile jobs (default: 8)")
    p.add_argument(
        "-J",
        "--test-jobs",
        type=int,
        default=min(8, os.cpu_count() or 4),
        help="Concurrent test workers (default: min(8, CPU count))",
    )
    p.add_argument(
        "--skip-build",
        action="store_true",
        help="use the engine_tests binaries already built in --build-dir, such as an embedding project's build",
    )
    p.add_argument("--soundfont", type=Path, help="SoundFont for audio-enabled modes")
    mode = p.add_mutually_exclusive_group()
    mode.add_argument(
        "--no-audio",
        action="store_true",
        help="Run the gate without a SoundFont, audio tests, or audio goldens",
    )
    mode.add_argument(
        "--quick",
        action="store_true",
        help="Skip the engine-audio corpus check for faster per-step verification; use full gate at milestones",
    )
    p.add_argument(
        "--goldens-only",
        action="store_true",
        help="Run only the asset manifest check and golden comparison",
    )
    a = p.parse_args()
    if not a.no_audio and a.soundfont is None:
        p.error("--soundfont is required unless --no-audio is set")
    for key, value in vars(a).items():
        if isinstance(value, Path):
            setattr(a, key, value.resolve())
    a.build_dir = (a.build_dir or a.engine_source / "build" / ("gate-" + a.profile)).resolve()
    a.repo_cache = (a.repo_cache or a.engine_source / "build/.bazel_repo_cache").resolve()
    a.disk_cache = (a.disk_cache or a.engine_source / "build/.bazel_disk_cache").resolve()
    a.jobs = max(1, a.jobs)
    a.test_jobs = max(1, a.test_jobs)
    if (a.output / "actual").exists() or (a.output / "raw").exists():
        raise RuntimeError("Use a fresh output directory; retained captures must never mask missing outputs")
    a.output.mkdir(parents=True, exist_ok=True)
    platform = "windows" if sys.platform == "win32" else "linux"
    suffix = ".exe" if platform == "windows" else ""
    manifest = a.pixi_manifest or a.engine_source / "pixi.toml"
    env_prefix = pixi_env(manifest.parent)
    native = env_prefix
    if platform == "windows":
        native = native / "Library"
    os.environ["PIXI_PROJECT_MANIFEST"] = str(manifest)
    for name in ("CONDA_PREFIX", "PIXI_ENVIRONMENT_NAME"):
        os.environ.pop(name, None)
    if a.no_audio:
        os.environ.pop("MUSIC_MCP_SOUNDFONT", None)
    # Allow locating bazelisk installed in the Pixi environment when not on PATH.
    if (native / "bin").is_dir():
        os.environ["PATH"] = str(native / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["PYTHONPATH"] = os.pathsep.join(
        (str(REPO_ROOT / "tests"), str(REPO_ROOT / "tools"), os.environ.get("PYTHONPATH", ""))
    )
    # Engine test binaries resolve their fixtures at run time (no checkout path is compiled in).
    os.environ["ENGRAVE_TEST_SOURCE_ROOT"] = str(a.engine_source)
    lock = threading.Lock()
    records = []
    start = time.monotonic()

    def log_record(record, quiet=False):
        with lock:
            records.append(record)
            (a.output / "timings.json").write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")
            if not quiet:
                print(f"{record['name']}: {record['exit']} ({record['seconds']}s)", flush=True)

    def run(name, command, cwd=None, env=None, quiet=False):
        command = list(map(str, command))
        t = time.monotonic()
        log_path = a.output / (name + ".log")
        with log_path.open("wb") as log:
            r = subprocess.run(
                command,
                cwd=cwd or REPO_ROOT,
                stdout=log,
                stderr=subprocess.STDOUT,
                timeout=1800,
                env={**os.environ, **env} if env else None,
            )
        record = dict(
            name=name,
            command=command,
            seconds=round(time.monotonic() - t, 3),
            exit=r.returncode,
        )
        log_record(record, quiet)
        if r.returncode:
            if a.goldens_only:
                with lock:
                    print(log_path.read_text(encoding="utf-8", errors="replace")[-12000:], file=sys.stderr, flush=True)
            raise RuntimeError(f"{name}: see {log_path}")
        return record

    def run_check(name, check):
        t = time.monotonic()
        try:
            check()
        except Exception as exc:
            (a.output / (name + ".log")).write_text(str(exc) + "\n", encoding="utf-8")
            log_record(dict(name=name, command=[], seconds=round(time.monotonic() - t, 3), exit=1))
            raise
        log_record(dict(name=name, command=[], seconds=round(time.monotonic() - t, 3), exit=0))

    # Runtime assets gate every capture; a broken manifest must fail before the
    # engine compiles, not after the full build.
    run(
        "asset-manifest",
        [
            sys.executable,
            "-B",
            a.engine_source / "tools/install_assets.py",
            "--verify",
            a.assets,
        ],
    )
    rev = subprocess.check_output(["git", "-C", str(a.engine_source), "rev-parse", "HEAD"], text=True).strip()[:7]
    if not a.goldens_only:
        run("repo-rules", [sys.executable, "-B", a.engine_source / "tools/check_repo_rules.py"])
        # BUILD module deps are generated from import declarations; a stale file fails here, before the build.
        run(
            "module-deps",
            [
                sys.executable,
                "-B",
                a.engine_source / "tools/gen_module_deps.py",
                "--check",
                "--package-root",
                a.engine_source,
                "--bazel",
                _find_bazel(env_prefix),
                f"--query-arg=--repository_cache={a.repo_cache}",
                "--query-arg=--repo_contents_cache=",
                f"--query-arg=--repo_env=ENGRAVE_GIT_REVISION={rev}",
            ],
            cwd=a.engine_source,
        )
    if not a.skip_build:
        if not a.goldens_only and manifest.is_file() and not (env_prefix / "fonts/Ubuntu-M.ttf").is_file():
            run("pixi-install", ["pixi", "install", "--locked", "--manifest-path", manifest])
        bazel = _find_bazel(env_prefix)
        a.repo_cache.mkdir(parents=True, exist_ok=True)
        a.disk_cache.mkdir(parents=True, exist_ok=True)
        a.build_dir.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=a.build_dir, prefix=".bep-", suffix=".json", delete=False) as tf:
            bep_path = Path(tf.name)
        try:
            run(
                "build",
                [
                    bazel,
                    "build",
                    f"--config={a.profile}",
                    f"--repository_cache={a.repo_cache}",
                    "--repo_contents_cache=",
                    f"--disk_cache={a.disk_cache}",
                    f"--repo_env=ENGRAVE_GIT_REVISION={rev}",
                    f"--symlink_prefix={a.build_dir / '.bazel-symlinks'}/",
                    f"--jobs={a.jobs}",
                    "--//bazel:playback_harness=false",
                    "--output_groups=+runtime_dynamic_libraries",
                    f"--build_event_json_file={bep_path}",
                    *([f"//:{name}" for name in GOLDEN_BINARIES] if a.goldens_only else ["//:engine_tests"]),
                ],
                cwd=a.engine_source,
            )
            _stage_bep_outputs(bep_path, a.build_dir, GOLDEN_BINARIES if a.goldens_only else ENGINE_TEST_BINARIES)
        finally:
            bep_path.unlink(missing_ok=True)
    sources = sorted((REPO_ROOT / "tests/data/inputs/golden").glob("*")) + [
        REPO_ROOT / "tests/data/inputs/evening.musicxml"
    ]
    sources += [
        a.engine_source / "src/importexport/mnx/tests/data" / name
        for name in (
            "engine/two-notes.mnx",
            "project_examples/tupletSimple.mnx",
            "project_examples/percussionKit.mnx",
            "project_examples/graceArps.mnx",
        )
    ]
    sources = [s for s in sources if s.suffix in {".mscx", ".mscz", ".musicxml", ".mxl", ".mid", ".gp", ".mnx"}]
    if not sources:
        raise RuntimeError("incomplete supported corpus")

    if a.goldens_only:
        return _compare_goldens(a, sources, platform, suffix, run, start)

    forbidden_tokens = re.compile(
        r"\bmuse::|\bmu::|\bkors\b|\bnlohmann\b|\bglz::|\bloia::Json\w*\b|\bQt\b|\bQ[A-Z]\w*\b|\bstd::"
    )
    include_directive = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)
    import_directive = re.compile(r'^\s*(?:export\s+)?import\s+("[^"]+"|<[^>]+>|[^;\s]+)\s*;', re.MULTILINE)
    allowed_engrave_imports = frozenset(
        {
            "loia.compare",
            "loia.containers.seq",
            "loia.core",
            "loia.mem",
            "loia.text",
        }
    )
    allowed_fs_imports = frozenset({"loia.core", "loia.sys", "loia.text"})
    allowed_testing_imports = frozenset({"loia.core"})

    def check_headers():
        legacy_include_root = a.engine_source / "engrave/include"
        if legacy_include_root.is_dir():
            stale_headers = sorted(legacy_include_root.rglob("*.h"))
            if stale_headers:
                raise RuntimeError(
                    f"legacy public headers still present under {legacy_include_root}: {stale_headers[0]}"
                )

        public_root = a.engine_source / "engrave/modules"
        modules = sorted(public_root.rglob("*.cppm")) if public_root.is_dir() else []
        if not modules:
            raise RuntimeError(f"no public module interfaces found under {public_root}")
        for mod_file in modules:
            text = mod_file.read_text(encoding="utf-8")
            stripped = _strip_cpp_comments_and_strings(text)
            directive_text = _strip_cpp_comments_for_directives(text)
            token_match = forbidden_tokens.search(stripped)
            if token_match:
                raise RuntimeError(f"public module leak in {mod_file}: forbidden token {token_match.group(0)!r}")
            for inc_match in include_directive.finditer(directive_text):
                raise RuntimeError(f"public module leak in {mod_file}: forbidden #include {inc_match.group(0).strip()}")
            rel_name = mod_file.relative_to(public_root).as_posix()
            if rel_name == "fs.cppm":
                allowed = allowed_fs_imports
            elif rel_name == "testing_write470.cppm":
                allowed = allowed_testing_imports
            else:
                allowed = allowed_engrave_imports
            for imp_match in import_directive.finditer(directive_text):
                target = imp_match.group(1)
                if target.startswith(":") and rel_name not in {"fs.cppm", "testing_write470.cppm"}:
                    continue
                if target not in allowed:
                    raise RuntimeError(f"public module leak in {mod_file}: forbidden import {target!r}")
        production_errors = audit_production_includes(a.engine_source)
        if production_errors:
            raise RuntimeError("production include hygiene violations:\n" + "\n".join(production_errors))

    run_check("header_scan", check_headers)
    asset = "--assets=" + str(a.assets)
    golden_corpus = "--golden-corpus=" + str(REPO_ROOT / "tests/data/inputs/golden")
    inputs_corpus = "--inputs-corpus=" + str(REPO_ROOT / "tests/data/inputs")
    output_args = [
        asset,
        "--corpus=" + str(REPO_ROOT / "tests/data/inputs/golden"),
    ]
    if a.no_audio:
        output_args.extend(
            [
                "--exclude=Audio/*",
                "--exclude=AudioInternal/*",
                "--exclude=RuntimeAssets/SoundFontReplacementChangesTheNextRenderAndIsAtomic",
            ]
        )
    else:
        run(
            "sine",
            [
                sys.executable,
                REPO_ROOT / "tests/engrave_testing/make_sine_soundfont.py",
                a.output / "sine.sf2",
            ],
        )
        output_args += [
            "--corpus=" + str(REPO_ROOT / "tests/data/inputs/audio"),
            "--soundfont=" + str(a.soundfont),
            "--soundfont=" + str(a.output / "sine.sf2"),
        ]
    output_args.append("--native-fonts=" + str(env_prefix / "fonts"))
    core_args = [
        asset,
        golden_corpus,
        inputs_corpus,
        "--mnx-out=" + str(a.output / "mnx-export"),
    ]
    if platform == "windows":
        font = Path("C:/Windows/Fonts/arial.ttf")
    else:
        font_candidates = (
            native / "fonts/DejaVuSans.ttf",
            Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
            Path("/usr/share/fonts/TTF/DejaVuSans.ttf"),
            Path("/usr/share/fonts/dejavu/DejaVuSans.ttf"),
        )
        font = next((path for path in font_candidates if path.is_file()), font_candidates[1])
    tasks = []
    if not (a.quick or a.no_audio):
        tasks.append(
            dict(
                name="engine-audio",
                command=[
                    sys.executable,
                    REPO_ROOT / "tests/integration/test_engine_audio.py",
                    "--engine-only",
                    "--bin-dir",
                    a.build_dir,
                    "--resources",
                    a.assets,
                    "--soundfont",
                    a.soundfont,
                    "--engine-source",
                    a.engine_source,
                    "--output",
                    a.output / "engine-audio",
                ],
            )
        )
    core_shard_names: set[str] = set()
    for binary, arguments, max_shards in (
        ("engrave_core_tests", core_args, 8),
        ("engrave_output_test", output_args, 8),
    ):
        shards = min(max_shards, a.test_jobs)
        for shard in range(shards):
            name = f"{binary}-shard{shard}"
            if binary == "engrave_core_tests":
                core_shard_names.add(name)
            cwd = a.output / name
            # Some tests use predictable filenames in the OS temp directory.
            scratch = cwd / "tmp"
            scratch.mkdir(parents=True, exist_ok=True)
            tasks.append(
                dict(
                    name=name,
                    command=[a.build_dir / (binary + suffix), *arguments],
                    cwd=cwd,
                    env={
                        "TEST_TOTAL_SHARDS": str(shards),
                        "TEST_SHARD_INDEX": str(shard),
                        "TMPDIR": str(scratch),
                        "TMP": str(scratch),
                        "TEMP": str(scratch),
                    },
                )
            )
    tasks.append(
        dict(
            name="playback",
            command=[
                sys.executable,
                REPO_ROOT / "tests/integration/test_upstream_gtest.py",
                "--bin-dir",
                a.build_dir,
                "--assets",
                a.assets,
                "--engraving-data",
                a.engine_source / "src/engraving/tests",
                "--output",
                a.output / "gtest",
                # Keep one internal worker so playback occupies a single slot in the shared pool.
                "--jobs",
                "1",
            ],
        )
    )
    tasks.append(
        dict(
            name="write470-excerpts",
            command=[
                sys.executable,
                REPO_ROOT / "engrave/tests/test_write470_excerpts.py",
                "--probe",
                a.build_dir / ("write470_probe" + suffix),
                "--assets",
                a.assets,
                "--out",
                a.output / "write470-excerpts",
            ],
        )
    )
    tasks.append(
        dict(
            name="excerpts",
            command=[
                sys.executable,
                REPO_ROOT / "tests/integration/test_excerpts.py",
                "--binary",
                a.build_dir / ("excerpts_test" + suffix),
                "--assets",
                a.assets,
                "--output",
                a.output / "excerpts",
            ],
        )
    )
    tasks.append(
        dict(
            name="archives",
            command=[
                sys.executable,
                REPO_ROOT / "tests/integration/test_archives.py",
                "--binary",
                a.build_dir / ("archive_test" + suffix),
                "--output",
                a.output / "archives",
            ],
        )
    )
    tasks.append(
        dict(
            name="assets",
            command=[
                sys.executable,
                REPO_ROOT / "tests/integration/test_assets.py",
                "--binary",
                a.build_dir / ("assets_test" + suffix),
                "--assets",
                a.assets,
                "--font",
                font,
                *([] if a.no_audio else ["--soundfont", a.soundfont]),
                "--output",
                a.output / "assets",
            ],
        )
    )
    tasks.append(
        dict(
            name="asset-installer",
            command=[sys.executable, "-B", a.engine_source / "tools/test_install_assets.py"],
            cwd=a.engine_source / "tools",
        )
    )
    tasks.append(
        dict(
            name="pid-support-generator",
            command=[sys.executable, "-B", a.engine_source / "tools/test_gen_pid_support.py"],
            cwd=a.engine_source / "tools",
        )
    )
    tasks.append(
        dict(
            name="module-deps-generator",
            command=[sys.executable, "-B", a.engine_source / "tools/test_gen_module_deps.py"],
            cwd=a.engine_source / "tools",
        )
    )
    tasks.append(
        dict(
            name="repo-rules-checker",
            command=[sys.executable, "-B", a.engine_source / "tools/test_check_repo_rules.py"],
            cwd=a.engine_source / "tools",
        )
    )
    tasks.append(
        dict(
            name="embedder",
            command=[a.build_dir / ("example_embedder" + suffix), a.assets, *sources],
        )
    )
    # Weak cxxabi_shim allocator overloads must pair 1:1 with a partial operator new/delete override.
    # Under ASan/TSan the override and count checks compile out and only alignment is checked.
    tasks.append(
        dict(
            name="cxxabi-partial-override",
            command=[a.build_dir / ("cxxabi_partial_override_test" + suffix)],
        )
    )
    tasks.append(
        dict(
            name="gate-staging",
            command=[sys.executable, "-B", REPO_ROOT / "tests/test_gate.py"],
            cwd=REPO_ROOT / "tests",
        )
    )
    # Schema validation reads the import suite's export; it starts only after
    # all engrave_core_tests shards have completed.
    mnx_schema_task = dict(
        name="mnx_schema",
        command=[
            sys.executable,
            REPO_ROOT / "tests/engrave_testing/check_mnx_schema.py",
            a.output / "mnx-export",
            a.engine_source / "src/importexport/mnx/model/mnx-schema.json",
        ],
    )
    return _compare_goldens(
        a,
        sources,
        platform,
        suffix,
        run,
        start,
        tasks=tasks,
        core_shard_names=core_shard_names,
        mnx_schema_task=mnx_schema_task,
    )


def _compare_goldens(
    a,
    sources,
    platform,
    suffix,
    run,
    start,
    *,
    tasks=(),
    core_shard_names=frozenset(),
    mnx_schema_task=None,
):
    golden_root = REPO_ROOT / "tests/data/golden" / platform
    inventory = golden_inventory(golden_root, no_audio=a.no_audio)
    allow = g.load_allow(REPO_ROOT / "tests/data/golden/allow.json", context="engine-gate-archive")
    if a.no_audio:
        allow = [entry for entry in allow if entry["output"] != "audio.json"]
    counts = dict(identical=0, allowed=0, different=0, **{"missing-golden": 0})
    matched_allow = set()
    soundfonts = [] if a.no_audio else [a.soundfont]
    probe = a.build_dir / ("engrave_output_probe" + suffix)
    semantic_dump = a.build_dir / ("semantic_dump" + suffix)

    def run_task(task):
        try:
            record = run(task["name"], task["command"], task.get("cwd"), task.get("env"), quiet=True)
            return task["name"], record, None
        except Exception as exc:
            return task["name"], None, exc

    def capture_worker(source: Path):
        raw = a.output / "raw" / source.name
        out = a.output / "actual" / source.name
        raw.mkdir(parents=True, exist_ok=True)
        out.mkdir(parents=True, exist_ok=True)
        command = probe_command(probe, a.assets, soundfonts, "capture", source, raw)
        if a.no_audio:
            command.append("--no-audio")
        produced = [
            run(
                source.name + "-capture",
                command,
                quiet=True,
            )
        ]
        with zipfile.ZipFile(raw / "score.mscz") as archive:
            master = next(n for n in archive.namelist() if n.endswith(".mscx") and "/" not in n)
            (raw / "score.mscx").write_bytes(archive.read(master))
        dump = subprocess.check_output(
            [
                str(semantic_dump),
                str(a.assets),
                str(raw / "score.mscz"),
            ],
            timeout=120,
        )
        g.write_json(out / "semantic.json", json.loads(dump))
        # PyMuPDF initializes as single-threaded; PDF normalization runs on the
        # main thread as captures complete.
        names = ["semantic.json", *describe_render(raw, out, include_pdf=False)]
        if not a.no_audio:
            names.extend(describe_audio_file(raw / "score.wav", out))
        for name, value in [
            ("score.mscx", g.normalize_mscx(g.read_text(raw / "score.mscx"))),
            (
                "score.musicxml",
                g.normalize_musicxml(g.read_text(raw / "score.musicxml")),
            ),
        ]:
            g.write_text(out / name, value)
            names.append(name)
        for name, value in [
            ("mscz.json", g.describe_mscz(raw / "score.mscz")),
            ("mxl.json", g.describe_mxl(raw / "score.mxl")),
            ("midi.json", g.describe_midi((raw / "score.mid").read_bytes())),
        ]:
            g.write_json(out / name, value)
            names.append(name)
        expected_svg = {p.name for p in (golden_root / source.name).glob("page-*.svg")}
        if {n for n in names if n.endswith(".svg")} != expected_svg:
            raise RuntimeError(f"{source.name}: SVG page coverage changed")
        return source, raw, out, produced, names

    def print_produced(item) -> None:
        _source, _raw, _out, produced, _names = item
        for record in produced:
            print(f"{record['name']}: {record['exit']} ({record['seconds']}s)", flush=True)

    def finalize_capture(item, extra_pdf_names) -> None:
        source, _raw, out, _produced, names = item
        names = [*names, *extra_pdf_names]
        validate_actual(source.name, out, names, inventory)
        compare(
            golden_root,
            source.name,
            out,
            names,
            allow,
            platform,
            counts,
            matched_allow,
            inventory=inventory,
        )

    task_order = [task["name"] for task in tasks]
    if mnx_schema_task is not None:
        task_order.append(mnx_schema_task["name"])
    task_outcomes: dict[str, tuple[dict | None, Exception | None]] = {}
    captured: dict[Path, tuple] = {}
    pdf_names: dict[Path, list[str]] = {}
    capture_errors: dict[Path, Exception] = {}
    pdf_errors: dict[Path, Exception] = {}
    remaining_core_shards = set(core_shard_names)
    core_shards_ok = True
    mnx_submitted = False

    with ThreadPoolExecutor(max_workers=a.test_jobs) as pool:
        future_kind: dict = {}
        pending = set()
        for task in tasks:
            fut = pool.submit(run_task, task)
            future_kind[fut] = ("task", task["name"])
            pending.add(fut)
        if mnx_schema_task is not None and not remaining_core_shards:
            fut = pool.submit(run_task, mnx_schema_task)
            future_kind[fut] = ("task", mnx_schema_task["name"])
            pending.add(fut)
            mnx_submitted = True
        for source in sources:
            fut = pool.submit(capture_worker, source)
            future_kind[fut] = ("capture", source)
            pending.add(fut)

        while pending:
            done, pending = wait(pending, return_when=FIRST_COMPLETED)
            done_tasks = []
            done_captures = []
            for fut in done:
                kind, payload = future_kind.pop(fut)
                if kind == "task":
                    done_tasks.append((fut, payload))
                else:
                    done_captures.append((fut, payload))
            for fut, _name in done_tasks:
                name, record, error = fut.result()
                task_outcomes[name] = (record, error)
                if name in remaining_core_shards:
                    remaining_core_shards.remove(name)
                    if error is not None:
                        core_shards_ok = False
                    if (
                        not remaining_core_shards
                        and core_shards_ok
                        and mnx_schema_task is not None
                        and not mnx_submitted
                    ):
                        mnx_fut = pool.submit(run_task, mnx_schema_task)
                        future_kind[mnx_fut] = ("task", mnx_schema_task["name"])
                        pending.add(mnx_fut)
                        mnx_submitted = True
            for fut, source in done_captures:
                try:
                    item = fut.result()
                except Exception as exc:
                    capture_errors[source] = exc
                else:
                    captured[source] = item
                    try:
                        pdf_names[source] = describe_render_pdf(item[1], item[2])
                    except Exception as exc:
                        pdf_errors[source] = exc

    # Report buffered task results in submission order, never completion order.
    for name in task_order:
        if name in task_outcomes:
            record, _error = task_outcomes[name]
            if record is not None:
                print(f"{name}: {record['exit']} ({record['seconds']}s)", flush=True)
    for name in task_order:
        if name in task_outcomes:
            _record, error = task_outcomes[name]
            if error is not None:
                raise error

    for source in sources:
        if source in captured:
            print_produced(captured[source])
    for source in sources:
        if source in capture_errors:
            raise capture_errors[source]
    for source in sources:
        if source in pdf_errors:
            raise pdf_errors[source]
        finalize_capture(captured[source], pdf_names[source])
    if {p.name for p in (a.output / "actual").iterdir()} != set(inventory):
        raise RuntimeError("gate fixture inventory mismatch")
    # Entries are only expected to match on the platforms they pin.
    validate_allow_usage(allow, matched_allow, platform)
    if a.quick:
        print("quick mode: skipped engine-audio corpus check (required at milestones)", flush=True)
    inputs = [
        REPO_ROOT / "tests/data/golden/inputs.json",
        *soundfonts,
        REPO_ROOT / "tests/data/golden/allow.json",
        *sources,
    ]
    provenance = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}
    report = dict(
        provenance=provenance,
        counts=counts,
        quick=a.quick,
        seconds=round(time.monotonic() - start, 3),
        engine=subprocess.check_output(["git", "-C", str(a.engine_source), "rev-parse", "HEAD"], text=True).strip(),
    )
    if a.no_audio:
        report["no_audio"] = True
        print(f"{len(inventory)} fixtures: {counts}", flush=True)
    if a.goldens_only:
        report["goldens_only"] = True
    (a.output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if any(counts[k] for k in ("different", "missing-golden")):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
