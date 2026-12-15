#!/usr/bin/env python3
"""Format owned engine C++ files.

Uses `clice format` when a clice build and compilation database are available
(one process formatting on several threads with the clang-format built into
clice), and `clang-format` in parallel batches otherwise.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from style_files import ENGINE_ROOT, changed_engine_files, engine_files

CLANG_FORMAT_MODE_ARGUMENTS = {False: ["-i"], True: ["--dry-run", "--Werror"]}

BACKENDS = ("auto", "clice", "clang-format")

# Files per clang-format process. Starting a process costs about as much as
# formatting a dozen small files, and one batch per worker keeps every core
# busy once a tree is large enough to fill them.
BATCH_FILES = 16

# One command line has to fit the platform's limit; Windows stops at 32767
# characters, so leave room for the executable's own arguments.
COMMAND_LIMIT = 24_000 if sys.platform == "win32" else 100_000

# Below this many files one clice process is faster than one per worker.
CLICE_BATCH_FILES = 64


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Format owned engine C++ files (tracked and untracked non-ignored).")
    parser.add_argument(
        "paths",
        nargs="*",
        type=Path,
        help="files or directories to format (optional when --changed is set)",
    )
    parser.add_argument(
        "--changed",
        action="store_true",
        help="format only git-modified, staged, or untracked owned engine C++ files",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="report files that require formatting without modifying them",
    )
    parser.add_argument(
        "--backend",
        choices=BACKENDS,
        default="auto",
        help=(
            "C++ formatter: 'clice' when the clice binary and this checkout's clice.toml are usable, "
            "'clang-format' always (default: auto)"
        ),
    )
    parser.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=max(1, os.cpu_count() or 1),
        help="formatter processes to run at once (default: CPU count)",
    )
    parser.add_argument("--engine-root", type=Path, default=ENGINE_ROOT, help="engine checkout")
    parser.add_argument("--engine", action="store_true", help="accepted for compatibility; always the engine")
    args = parser.parse_args(argv)
    if not args.changed and not args.paths:
        parser.error("paths are required unless --changed is specified")
    return args


def is_within(path: Path, root: Path) -> bool:
    try:
        path.resolve().relative_to(root.resolve())
    except ValueError:
        return False
    return True


def clice_project_root(files: list[Path]) -> Path | None:
    """The nearest directory at or above the files that holds clice's config."""
    for directory in files[0].resolve().parents:
        if (directory / "clice.toml").is_file() or (directory / ".clice" / "config.toml").is_file():
            return directory
    return None


def find_clice() -> Path | None:
    """A standalone clice: CLICE_BIN, else PATH. clice.toml needs clice 1.0+,
    newer than the servers editor extensions bundle, so those are not searched."""
    configured = os.environ.get("CLICE_BIN")
    if configured:
        binary = Path(configured).expanduser()
        if binary.is_file():
            return binary
        print(f"format: CLICE_BIN={configured} is not a file", file=sys.stderr)
    on_path = shutil.which("clice")
    return Path(on_path) if on_path else None


def declared_databases(workspace: Path) -> list[Path] | None:
    """The compilation databases the active clice configuration declares.

    `None` means the configuration cannot be read here, leaving clice itself
    to decide whether it can run.
    """
    config = workspace / "clice.toml"
    if not config.is_file():
        config = workspace / ".clice" / "config.toml"
    try:
        import tomllib
    except ImportError:  # pragma: no cover - Python earlier than 3.11
        return None
    try:
        settings = tomllib.loads(config.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None

    default = settings.get("default_configuration") or ""
    rules = [rule for rule in settings.get("rules", []) if isinstance(rule, dict)]
    tags = [rule["configuration"] for rule in rules if rule.get("configuration")]
    if not default and tags:
        # clice falls back to the first declared tag.
        default = tags[0]
    entries: list[str] = []
    for rule in rules:
        tag = rule.get("configuration") or ""
        if tag and tag != default:
            continue
        entries += [entry for entry in rule.get("compile_commands", []) if isinstance(entry, str)]
    if not entries:
        entries = ["compile_commands.json"]

    resolved = []
    for entry in entries:
        path = Path(entry.replace("${workspace}", str(workspace)))
        if not path.is_absolute():
            path = workspace / path
        resolved.append(path if path.suffix.lower() == ".json" else path / "compile_commands.json")
    return resolved


def clice_database(workspace: Path) -> Path | None:
    """A compilation database clice loads for its active configuration."""
    databases = declared_databases(workspace)
    if databases is None:
        return None
    for database in databases:
        if database.is_file():
            return database
    for database in (workspace / "compile_commands.json", *workspace.glob("*/compile_commands.json")):
        if database.is_file():
            return database
    return None


def resolve_backend(requested: str, files: list[Path]) -> tuple[str, Path | None, Path | None]:
    """Pick the C++ formatter: the backend, its binary and clice's project root."""
    if requested == "clang-format":
        return "clang-format", None, None

    binary = find_clice()
    workspace = clice_project_root(files)
    if binary is None:
        if requested == "clice":
            print("format: no clice binary (CLICE_BIN or PATH); using clang-format", file=sys.stderr)
        return "clang-format", None, None
    if workspace is None:
        if requested == "clice":
            print("format: no clice.toml above the C++ files; using clang-format", file=sys.stderr)
        return "clang-format", None, None
    if requested == "auto":
        # clice format needs no database for named files, but a checkout
        # without one is not a clice project yet; clang-format needs nothing.
        if clice_database(workspace) is None:
            return "clang-format", None, None
        if not all(is_within(file, workspace) for file in files):
            return "clang-format", None, None
    return "clice", binary, workspace


def batch_files(files: list[Path], batch_size: int, prefix: list[str]) -> list[list[Path]]:
    """Split files into batches that each fit one command line."""
    limit = COMMAND_LIMIT - len(subprocess.list2cmdline(prefix)) - 2
    batches: list[list[Path]] = []
    current: list[Path] = []
    length = 0
    for file in files:
        piece = len(str(file)) + 3
        if current and (len(current) >= batch_size or length + piece > limit):
            batches.append(current)
            current = []
            length = 0
        current.append(file)
        length += piece
    if current:
        batches.append(current)
    return batches


def run_tool(command: list[str], **kwargs) -> subprocess.CompletedProcess:
    if Path(command[0]).suffix.lower() in {".bat", ".cmd"}:
        return subprocess.run(subprocess.list2cmdline(command), shell=True, **kwargs)
    return subprocess.run(command, **kwargs)


def report(outcomes: list[tuple[int, str, str]]) -> int:
    returncode = 0
    for code, stdout, stderr in outcomes:
        if stdout:
            sys.stdout.write(stdout)
        if stderr:
            sys.stderr.write(stderr)
        if returncode == 0:
            returncode = code
    sys.stdout.flush()
    sys.stderr.flush()
    return returncode


def worker_count(jobs: int) -> int:
    """Processes to run at once; a non-positive count means the CPU count."""
    return jobs if jobs > 0 else max(1, os.cpu_count() or 1)


def run_clang_format(executable: str | None, files: list[Path], check: bool, jobs: int) -> int:
    if executable is None:
        print("format: could not find clang-format", file=sys.stderr)
        return 1
    jobs = worker_count(jobs)
    prefix = [executable, *CLANG_FORMAT_MODE_ARGUMENTS[check]]
    batches = batch_files(files, BATCH_FILES, prefix)

    def format_batch(batch: list[Path]) -> tuple[int, str, str]:
        result = run_tool([*prefix, *map(str, batch)], capture_output=True, text=True, errors="replace")
        return result.returncode, result.stdout, result.stderr

    with ThreadPoolExecutor(max_workers=max(1, min(jobs, len(batches)))) as pool:
        return report(list(pool.map(format_batch, batches)))


def run_clice_format(binary: Path, workspace: Path, files: list[Path], check: bool, jobs: int) -> int:
    jobs = worker_count(jobs)
    prefix = [str(binary), "format", "--workspace", str(workspace)]
    if check:
        prefix.append("--check")
    # Spread the files over at most `jobs` processes; clice formats a batch's
    # files on its own threads, but no one process can be given more files
    # than the command line holds.
    target = max(CLICE_BATCH_FILES, -(-len(files) // max(1, jobs)))
    batches = batch_files(files, target, [*prefix, "--jobs", "1"])
    batch_jobs = max(1, jobs // len(batches))

    def format_batch(batch: list[Path]) -> tuple[int, str, str]:
        try:
            result = run_tool(
                [*prefix, "--jobs", str(batch_jobs), *map(str, batch)], capture_output=True, text=True, errors="replace"
            )
        except OSError as error:
            return 2, "", f"format: failed to launch {binary}: {error}\n"
        return result.returncode, result.stdout, result.stderr

    with ThreadPoolExecutor(max_workers=max(1, min(jobs, len(batches)))) as pool:
        return report(list(pool.map(format_batch, batches)))


def format_files(args: argparse.Namespace, files: list[Path]) -> int:
    backend, clice, workspace = resolve_backend(args.backend, files)
    label = "clice format" if backend == "clice" else "clang-format"
    action = "Checking" if args.check else "Formatting"
    print(f"{action} {len(files)} file(s) with {label}...", flush=True)

    if clice is not None and workspace is not None:
        returncode = run_clice_format(clice, workspace, files, args.check, args.jobs)
        if returncode != 2:
            return returncode
        print("format: clice format could not complete; using clang-format", file=sys.stderr)
    return run_clang_format(shutil.which("clang-format"), files, args.check, args.jobs)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        if args.changed:
            paths = changed_engine_files(args.paths or None, args.engine_root)
        else:
            paths = engine_files(args.paths, args.engine_root)
    except (ValueError, FileNotFoundError, subprocess.CalledProcessError) as error:
        print(f"format: {error}", file=sys.stderr)
        return 1

    if not paths:
        if args.changed:
            print("format: no changed owned engine C++ files")
            return 0
        print("format: no owned engine C++ files selected", file=sys.stderr)
        return 1

    return format_files(args, paths)


if __name__ == "__main__":
    sys.exit(main())
