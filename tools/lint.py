#!/usr/bin/env python3
"""Check the compiled owned engine translation units with clang-tidy.

The compilation database comes from the enclosing git checkout: the host
checkout when the engine is its submodule (`scripts/lint.py --engine`), or a
standalone fork checkout with compile_commands.json at its root or under
build/<profile>/. C++23 module units go through a scoped clice run configured in
clice.local.toml under .clice, so no engine-level clice.toml is needed. Other
translation units are checked by a clang-tidy process each, on as many threads
as there are jobs, because clang-tidy parses one file at a time.
"""

from __future__ import annotations

import argparse
import contextlib
import json
import os
import re
import secrets
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from style_files import ENGINE_ROOT, engine_files

MODULE_INTERFACE_EXTENSIONS = {".cppm", ".ixx", ".ccm"}
BACKENDS = ("auto", "clice", "clang-tidy")

# Flags that only name the object/BMI file's place. Two database entries for one
# file that differ in these compile the same source the same way.
SEPARATE_OUTPUT_FLAGS = {
    "-o",
    "-MF",
    "-MT",
    "-MQ",
    "-Fd",
    "/Fo",
    "/Fd",
    "--output",
    "-fmodule-output",
    "-fmodule-file",
    "-fprebuilt-module-path",
}
ATTACHED_OUTPUT_PREFIXES = (
    "/Fo",
    "/Fd",
    "-MF",
    "-MT",
    "-MQ",
    "-Fd",
    "-fmodule-output=",
    "-fmodule-file=",
    "-fprebuilt-module-path=",
)

_SCOPED_LINT_STALE_RE = re.compile(
    rb"(\n)?# BEGIN ENGRAVE_SCOPED_LINT [^\r\n]*?( \[SEP\])?\r?\n[\s\S]*?# END ENGRAVE_SCOPED_LINT [^\r\n]*\r?\n?"
)
_CPP_MODULE_DIRECTIVE_RE = re.compile(
    r"^\s*(?:export\s+)?(?:module\s*(?:;|[A-Za-z_][\w.:]*\s*;)"
    r'|import\s+(?:[A-Za-z_][\w.:]*|:[A-Za-z_][\w.]*|<[^>]+>|"[^"]+")\s*;)',
    re.MULTILINE,
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Check compiled owned engine translation units with clang-tidy.")
    parser.add_argument(
        "paths",
        nargs="*",
        type=Path,
        default=[Path(".")],
        help="files or directories to check (defaults to the whole engine)",
    )
    parser.add_argument("--engine-root", type=Path, default=ENGINE_ROOT, help="engine checkout")
    parser.add_argument("--engine", action="store_true", help="accepted for compatibility; always the engine")
    parser.add_argument(
        "--backend",
        choices=BACKENDS,
        default="auto",
        help="C++ linter backend ('auto' uses clice for C++23 module units and clang-tidy otherwise)",
    )
    parser.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=max(1, os.cpu_count() or 1),
        help="clang-tidy processes to run at once (default: CPU count)",
    )
    return parser.parse_args()


def find_compile_commands(repo_root: Path) -> Path:
    """Return the freshest compilation database, generating one only if none exists."""
    candidates = [
        repo_root / "build/release/compile_commands.json",
        repo_root / "build/dist/compile_commands.json",
        repo_root / "build/debug/compile_commands.json",
        repo_root / "build/releasedbg/compile_commands.json",
        repo_root / "build/asan/compile_commands.json",
        repo_root / "build/tsan/compile_commands.json",
        repo_root / "compile_commands.json",
    ]
    existing = [path for path in candidates if path.is_file()]
    if existing:
        return max(existing, key=lambda path: path.stat().st_mtime_ns)
    bbuild = repo_root / "scripts/bbuild.py"
    if bbuild.is_file():
        print("compile_commands.json not found; generating via scripts/bbuild.py compdb...", flush=True)
        try:
            subprocess.check_call([sys.executable, str(bbuild), "compdb"], cwd=repo_root)
        except (OSError, subprocess.CalledProcessError) as error:
            raise ValueError(f"cannot generate compile_commands.json: {error}") from error
        generated = repo_root / "build/release/compile_commands.json"
        if generated.is_file():
            return generated
    raise ValueError(
        "compile_commands.json not found; run `pixi run compdb` (or `python scripts/bbuild.py compdb`) in the host checkout"
    )


def compile_database(repo_root: Path) -> tuple[Path, list[dict]]:
    database_path = find_compile_commands(repo_root)
    return database_path, json.loads(database_path.read_text(encoding="utf-8"))


def entry_path(entry: dict) -> Path:
    path = Path(entry["file"])
    if not path.is_absolute():
        path = Path(entry["directory"]) / path
    return path.resolve()


def entry_directory(entry: dict) -> str:
    directory = entry.get("directory")
    if not directory:
        return ""
    return str(Path(directory).resolve()).replace("\\", "/")


def normalized_arguments(entry: dict) -> tuple[str, ...]:
    """The compile command with the flags that only name output files removed."""
    arguments = entry.get("arguments")
    if arguments is None:
        arguments = shlex.split(entry.get("command", ""), posix=False)
    source = str(entry["file"]).replace("\\", "/")
    normalized = []
    skip = False
    for argument in arguments:
        if skip:
            skip = False
            continue
        cooked = argument.replace("\\", "/")
        if cooked in SEPARATE_OUTPUT_FLAGS:
            skip = True
            continue
        if cooked.startswith(ATTACHED_OUTPUT_PREFIXES):
            continue
        if cooked == source:
            continue
        normalized.append(cooked)
    return tuple(normalized)


def worker_count(jobs: int) -> int:
    """Processes to run at once; a non-positive count means the CPU count."""
    return jobs if jobs > 0 else max(1, os.cpu_count() or 1)


def _find_clice() -> Path | None:
    configured = os.environ.get("CLICE_BIN")
    if configured:
        binary = Path(configured).expanduser()
        if binary.is_file():
            return binary
    on_path = shutil.which("clice")
    return Path(on_path) if on_path else None


def _is_within(path: Path, root: Path) -> bool:
    try:
        path.resolve().relative_to(root.resolve())
    except ValueError:
        return False
    return True


def _is_module_interface_entry(entry: dict) -> bool:
    if entry_path(entry).suffix.lower() in MODULE_INTERFACE_EXTENSIONS:
        return True
    arguments = entry.get("arguments")
    args = list(arguments) if arguments is not None else shlex.split(entry.get("command", ""), posix=False)
    for idx, tok in enumerate(args):
        if tok == "-x" and idx + 1 < len(args) and args[idx + 1] == "c++-module":
            return True
    return False


def _strip_cpp_comments_and_strings(text: str) -> str:
    """Replace C++ comments and string/char literals with spaces while preserving newlines."""
    out: list[str] = []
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
                out.append("\n" if text[i] == "\n" else " ")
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
                        out.append("\n" if c == "\n" else " ")
                    i = end_pos
                    continue

        if ch == '"':
            out.append(" ")
            i += 1
            while i < n:
                c = text[i]
                if c == "\\" and i + 1 < n:
                    out.append("\n" if text[i + 1] == "\n" else " ")
                    i += 2
                    continue
                out.append("\n" if c == "\n" else " ")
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
                out.append("\n" if c == "\n" else " ")
                i += 1
                if c == "'":
                    break
            continue

        out.append(ch)
        i += 1
    return "".join(out)


def _source_uses_modules(path: Path) -> bool:
    if path.suffix.lower() in MODULE_INTERFACE_EXTENSIONS:
        return True
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    return bool(_CPP_MODULE_DIRECTIVE_RE.search(_strip_cpp_comments_and_strings(text)))


def _suppression_pattern(path: Path, workspace: Path) -> str:
    resolved = path.resolve()
    ws = workspace.resolve()
    if _is_within(resolved, ws):
        return resolved.relative_to(ws).as_posix()
    try:
        return os.path.relpath(resolved, ws).replace("\\", "/")
    except ValueError:
        return resolved.as_posix()


def _strip_scoped_blocks(raw: bytes) -> bytes:
    def _replace(match: re.Match[bytes]) -> bytes:
        leading_nl, sep_flag = match.group(1), match.group(2)
        if leading_nl and not sep_flag:
            return leading_nl
        return b""

    return _SCOPED_LINT_STALE_RE.sub(_replace, raw)


def _atomic_write_bytes(target: Path, data: bytes) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(dir=target.parent, prefix=".clice-local-", suffix=".tmp")
    tmp_path = Path(tmp_name)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(tmp_path, target)
    except BaseException:
        tmp_path.unlink(missing_ok=True)
        raise


@contextlib.contextmanager
def _exclusive_file_lock(lock_path: Path) -> Iterator[None]:
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    handle = lock_path.open("a+b")
    fd = handle.fileno()
    try:
        if os.name == "nt":
            import msvcrt

            handle.seek(0, os.SEEK_END)
            if handle.tell() == 0:
                handle.write(b"0")
                handle.flush()
            while True:
                handle.seek(0)
                try:
                    msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
                    break
                except OSError:
                    time.sleep(0.02)
        else:
            import fcntl

            fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        try:
            if os.name == "nt":
                import msvcrt

                handle.seek(0)
                msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
            else:
                import fcntl

                fcntl.flock(fd, fcntl.LOCK_UN)
        except OSError:
            pass
        handle.close()


def _run_scoped_clice(binary: Path, workspace: Path, database: list[dict], entries: list[dict], jobs: int) -> int:
    ws_resolved = workspace.resolve()
    selected_paths = {entry_path(entry) for entry in entries}
    scoped_entries = list(entries)
    seen = {(entry_path(entry), entry_directory(entry), normalized_arguments(entry)) for entry in entries}
    suppressed: set[str] = set()
    for entry in database:
        if not _is_module_interface_entry(entry):
            continue
        path = entry_path(entry)
        key = (path, entry_directory(entry), normalized_arguments(entry))
        if key not in seen:
            seen.add(key)
            scoped_entries.append(entry)
        if path not in selected_paths:
            suppressed.add(_suppression_pattern(path, ws_resolved))

    run_id = f"{os.getpid()}_{secrets.token_hex(4)}"
    cfg_tag = f"__engrave_engine_lint_{run_id}"
    clice_dir = ws_resolved / ".clice"
    clice_dir_existed = clice_dir.exists()
    clice_dir.mkdir(parents=True, exist_ok=True)
    gitignore = clice_dir / ".gitignore"
    if not clice_dir_existed and not gitignore.exists():
        gitignore.write_text("*\n", encoding="utf-8")

    lock_path = clice_dir / ".engrave-lint.lock"
    local_toml = clice_dir / "clice.local.toml"

    with tempfile.TemporaryDirectory(prefix="engrave-clice-lint-") as tmp_dir:
        tmp_path = Path(tmp_dir)
        (tmp_path / "compile_commands.json").write_text(json.dumps(scoped_entries), encoding="utf-8")
        lines = [
            "[[rules]]",
            f"configuration = {json.dumps(cfg_tag)}",
            f"compile_commands = [{json.dumps(tmp_path.resolve().as_posix())}]",
        ]
        if suppressed:
            pat_list = ", ".join(json.dumps(p) for p in sorted(suppressed))
            lines.extend(
                ["", "[[rules]]", f"configuration = {json.dumps(cfg_tag)}", f"patterns = [{pat_list}]", "lint = false"]
            )
        body_bytes = ("\n".join(lines) + "\n").encode("utf-8")

        try:
            with _exclusive_file_lock(lock_path):
                had_file = local_toml.is_file()
                existing = _strip_scoped_blocks(local_toml.read_bytes()) if had_file else b""
                needs_sep = bool(existing) and not existing.endswith(b"\n")
                sep_tag = b" [SEP]" if needs_sep else b""
                prefix_sep = b"\n" if needs_sep else b""
                block = (
                    prefix_sep
                    + f"# BEGIN ENGRAVE_SCOPED_LINT {run_id}".encode("ascii")
                    + sep_tag
                    + b"\n"
                    + body_bytes
                    + f"# END ENGRAVE_SCOPED_LINT {run_id}\n".encode("ascii")
                )
                _atomic_write_bytes(local_toml, existing + block)

                prev_handlers: dict[int, object] = {}

                def _cleanup_on_signal(signum: int, _frame: object) -> None:
                    raise KeyboardInterrupt(f"interrupted by signal {signum}")

                is_main_thread = threading.current_thread() is threading.main_thread()
                if is_main_thread:
                    for sig_name in ("SIGINT", "SIGTERM"):
                        sig = getattr(signal, sig_name, None)
                        if sig is not None:
                            try:
                                prev_handlers[sig] = signal.getsignal(sig)
                                signal.signal(sig, _cleanup_on_signal)
                            except (OSError, ValueError):
                                pass

                try:
                    result = subprocess.run(
                        [
                            str(binary),
                            "lint",
                            "--workspace",
                            str(ws_resolved),
                            "--configuration",
                            cfg_tag,
                            "--jobs",
                            str(worker_count(jobs)),
                        ],
                        capture_output=True,
                        text=True,
                        errors="replace",
                    )
                finally:
                    if is_main_thread:
                        for sig, prev in prev_handlers.items():
                            try:
                                signal.signal(sig, prev)
                            except (OSError, ValueError):
                                pass
                    if local_toml.is_file():
                        cleaned = _strip_scoped_blocks(local_toml.read_bytes())
                        if cleaned or had_file:
                            _atomic_write_bytes(local_toml, cleaned)
                        else:
                            local_toml.unlink(missing_ok=True)
        except OSError as error:
            print(f"lint: failed to run {binary} ({error})", file=sys.stderr)
            return 2

    if result.stdout:
        print(result.stdout, end="", flush=True)
    if result.stderr:
        print(result.stderr, end="", file=sys.stderr, flush=True)
    return result.returncode


def lint_engine(args: argparse.Namespace, repo_root: Path) -> int:
    engine_root = args.engine_root.resolve()
    files = {path.resolve() for path in engine_files(args.paths, engine_root)}
    database_path, database = compile_database(repo_root)
    entries = []
    seen_commands: dict[Path, set[tuple[str, tuple[str, ...]]]] = {}
    duplicates = 0
    variants = 0
    for entry in database:
        path = entry_path(entry)
        if path not in files:
            continue
        command = (entry_directory(entry), normalized_arguments(entry))
        commands = seen_commands.setdefault(path, set())
        if command in commands:
            duplicates += 1
            continue
        if commands:
            variants += 1
        commands.add(command)
        entries.append(entry)
    units = sorted(seen_commands)
    missing_module_interfaces = sorted(
        path for path in files if path.suffix.lower() in MODULE_INTERFACE_EXTENSIONS and path not in seen_commands
    )
    if missing_module_interfaces:
        names = ", ".join(str(path) for path in missing_module_interfaces)
        print(
            f"lint: engine module interface(s) missing from compile_commands.json ({names}); run `pixi run compdb`",
            file=sys.stderr,
        )
        return 1
    if not units:
        print("lint: no compiled engine translation units selected", file=sys.stderr)
        return 1

    modular = any(_is_module_interface_entry(entry) or _source_uses_modules(entry_path(entry)) for entry in entries)
    if args.backend == "clice" or (args.backend == "auto" and modular):
        # The scoped run supplies its own configuration through .clice/clice.local.toml, so a
        # workspace clice.toml (the host's) is optional: a standalone fork checkout needs none, and
        # must not ship one, since clice would isolate it from an enclosing host project.
        clice_bin = _find_clice()
        if clice_bin is None:
            print("lint: C++23 module engine translation units require clice (on PATH or CLICE_BIN)", file=sys.stderr)
            return 1
        print(
            f"Checking {len(units)} modular engine file(s) via scoped clice lint with {worker_count(args.jobs)} job(s)",
            flush=True,
        )
        return _run_scoped_clice(clice_bin, repo_root, database, entries, args.jobs)

    # clang-tidy parses a file once per database entry naming it, so the
    # selected entries are handed over as a database of their own.
    package = database_path.parent
    temporary = None
    if len(entries) != len(database):
        try:
            temporary = tempfile.TemporaryDirectory(prefix="engrave-lint-")
            (Path(temporary.name) / "compile_commands.json").write_text(json.dumps(entries), encoding="utf-8")
            package = Path(temporary.name)
        except OSError as error:
            print(f"lint: cannot stage the collapsed database ({error}); linting {database_path}", file=sys.stderr)
            if temporary is not None:
                temporary.cleanup()
                temporary = None

    root_pattern = re.escape(engine_root.as_posix()).replace("/", r"[\\/]")
    command = [
        "clang-tidy",
        "--quiet",
        "-p",
        str(package),
        "--config-file=" + str(engine_root / ".clang-tidy"),
        "--header-filter=^" + root_pattern + r"[\\/](engrave|src|muse)[\\/]",
        "--warnings-as-errors=readability-identifier-naming",
    ]

    def check(path: Path):
        result = subprocess.run([*command, str(path)], cwd=repo_root, capture_output=True, text=True, errors="replace")
        return path, result.returncode, result.stdout, result.stderr

    print(
        f"Checking {len(units)} engine file(s) from {len(entries)} translation unit entry/entries "
        f"({duplicates} duplicate collapsed, {variants} distinct variant(s) retained) "
        f"with {worker_count(args.jobs)} job(s)",
        flush=True,
    )
    try:
        with ThreadPoolExecutor(max_workers=worker_count(args.jobs)) as pool:
            outcomes = list(pool.map(check, units))
    finally:
        if temporary is not None:
            temporary.cleanup()

    failed = 0
    for path, code, stdout, stderr in outcomes:
        if code != 0 or stdout.strip():
            print(f"{path}: exit {code}", flush=True)
            if stdout:
                print(stdout, end="", flush=True)
            if stderr:
                print(stderr, end="", file=sys.stderr, flush=True)
        if code != 0:
            failed += 1
    print(f"Checked {len(outcomes)} engine file(s), {failed} failed.", flush=True)
    return int(failed > 0)


def main() -> int:
    args = parse_args()
    repo_root = Path(subprocess.check_output(["git", "rev-parse", "--show-toplevel"], text=True).strip())

    try:
        returncode = lint_engine(args, repo_root)
    except (ValueError, FileNotFoundError, subprocess.CalledProcessError) as error:
        print(f"lint: {error}", file=sys.stderr)
        returncode = 1

    # Repository rules are whole-tree invariants (public module imports, the virtual ratchet),
    # so they run regardless of which paths were linted.
    rules = [
        sys.executable,
        str(Path(__file__).with_name("check_repo_rules.py")),
        "--engine-root",
        str(args.engine_root),
    ]
    rules_returncode = subprocess.run(rules, check=False).returncode
    return returncode or rules_returncode


if __name__ == "__main__":
    sys.exit(main())
