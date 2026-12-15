"""Shared owned engine C++ file selection (tracked and untracked non-ignored) for style tools."""

from __future__ import annotations

import subprocess
from collections.abc import Iterable
from pathlib import Path

CPP_EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".cppm", ".ixx", ".ccm"}
ENGINE_ROOT = Path(__file__).resolve().parents[1]


def _validate_engine_root(engine_root: Path) -> Path:
    root = Path(engine_root).resolve()
    top = Path(
        subprocess.check_output(["git", "-C", str(root), "rev-parse", "--show-toplevel"], text=True).strip()
    ).resolve()
    if top != root:
        raise ValueError(f"not an initialized engine checkout: {root}")
    return root


def _resolve_selections(paths: Iterable[Path]) -> list[Path]:
    selections = [Path(path).resolve() for path in paths]
    for path in selections:
        if not path.exists():
            raise FileNotFoundError(path)
    return selections


def _is_owned_cpp_file(root: Path, relative: Path, selections: list[Path] | None) -> Path | None:
    path = root / relative
    if "thirdparty" in relative.parts or path.suffix.lower() not in CPP_EXTENSIONS or not path.is_file():
        return None
    if selections and not any(path == selection or selection in path.parents for selection in selections):
        return None
    return path


def engine_files(paths: Iterable[Path], engine_root: Path = ENGINE_ROOT) -> list[Path]:
    """Return tracked and untracked non-ignored owned engine C++ files under `paths`."""
    root = _validate_engine_root(engine_root)
    selections = _resolve_selections(paths)
    output = subprocess.check_output(
        ["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "engrave/"]
    )
    seen: set[Path] = set()
    for entry in output.split(b"\0"):
        if not entry:
            continue
        relative = Path(entry.decode("utf-8"))
        matched = _is_owned_cpp_file(root, relative, selections)
        if matched is not None:
            seen.add(matched)
    return sorted(seen)


def changed_engine_files(paths: Iterable[Path] | None = None, engine_root: Path = ENGINE_ROOT) -> list[Path]:
    """Return git-modified, staged, renamed, or untracked owned engine C++ files."""
    root = _validate_engine_root(engine_root)
    selections = _resolve_selections(paths) if paths else None
    output = subprocess.check_output(
        ["git", "-C", str(root), "status", "--porcelain=v1", "-z", "-uall", "--", "engrave/"]
    )
    entries = output.split(b"\0")
    seen: set[Path] = set()
    i = 0
    while i < len(entries):
        entry = entries[i]
        i += 1
        if not entry or len(entry) < 4:
            continue
        status = entry[:2].decode("ascii", errors="replace")
        rel_str = entry[3:].decode("utf-8")
        if status[0] in {"R", "C"} or status[1] in {"R", "C"}:
            # Porcelain v1 -z emits the original path as the next NUL-delimited field.
            i += 1
        matched = _is_owned_cpp_file(root, Path(rel_str), selections)
        if matched is not None:
            seen.add(matched)
    return sorted(seen)
