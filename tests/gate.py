#!/usr/bin/env python3
"""Public C++ boundary gate. See README.md for coverage and invocation."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import zipfile
from collections.abc import Callable, Iterable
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


class _CancelledError(Exception):
    """Raised when a queued or running task is cancelled after a fail-fast abort."""


class _ProcessRunner:
    """Subprocess runner with thread-safe timing logs and fail-fast child termination."""

    def __init__(self, output: Path, default_cwd: Path) -> None:
        self.output = output
        self.default_cwd = default_cwd
        self.abort_event = threading.Event()
        self._lock = threading.Lock()
        self._proc_lock = threading.Lock()
        self._active_procs: set[subprocess.Popen] = set()
        self.records: list[dict] = []

    def log_record(self, record: dict, quiet: bool = False) -> None:
        with self._lock:
            self.records.append(record)
            (self.output / "timings.json").write_text(json.dumps(self.records, indent=2) + "\n", encoding="utf-8")
            if not quiet:
                print(f"{record['name']}: {record['exit']} ({record['seconds']}s)", flush=True)

    def abort(self) -> None:
        self.abort_event.set()
        with self._proc_lock:
            procs = list(self._active_procs)
        for proc in procs:
            try:
                proc.terminate()
            except OSError:
                pass
        deadline = time.monotonic() + 1.0
        for proc in procs:
            remaining = max(0.0, deadline - time.monotonic())
            try:
                proc.wait(timeout=remaining)
            except subprocess.TimeoutExpired:
                try:
                    proc.kill()
                except OSError:
                    pass
            except OSError:
                pass

    def run(
        self,
        name: str,
        command: Iterable[object],
        cwd: Path | None = None,
        env: dict[str, str] | None = None,
        quiet: bool = False,
        print_failure_tail: bool = False,
    ) -> dict:
        if self.abort_event.is_set():
            raise _CancelledError(name)
        cmd = list(map(str, command))
        t = time.monotonic()
        log_path = self.output / (name + ".log")
        with log_path.open("wb") as log:
            with self._proc_lock:
                if self.abort_event.is_set():
                    raise _CancelledError(name)
                proc = subprocess.Popen(
                    cmd,
                    cwd=cwd or self.default_cwd,
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    env={**os.environ, **env} if env else None,
                )
                self._active_procs.add(proc)
            try:
                returncode = proc.wait(timeout=1800)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
                raise
            finally:
                with self._proc_lock:
                    self._active_procs.discard(proc)
        if self.abort_event.is_set() and returncode != 0:
            raise _CancelledError(name)
        record = dict(
            name=name,
            command=cmd,
            seconds=round(time.monotonic() - t, 3),
            exit=returncode,
        )
        self.log_record(record, quiet)
        if returncode:
            if print_failure_tail:
                with self._lock:
                    print(log_path.read_text(encoding="utf-8", errors="replace")[-12000:], file=sys.stderr, flush=True)
            raise RuntimeError(f"{name}: see {log_path}")
        return record

    def check_output(self, command: Iterable[object], *, timeout: int = 120) -> bytes:
        if self.abort_event.is_set():
            raise _CancelledError("check_output")
        cmd = list(map(str, command))
        with self._proc_lock:
            if self.abort_event.is_set():
                raise _CancelledError("check_output")
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            self._active_procs.add(proc)
        try:
            stdout, stderr = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.communicate()
            raise
        finally:
            with self._proc_lock:
                self._active_procs.discard(proc)
        if self.abort_event.is_set() and proc.returncode != 0:
            raise _CancelledError("check_output")
        if proc.returncode != 0:
            raise subprocess.CalledProcessError(proc.returncode, cmd, output=stdout, stderr=stderr)
        return stdout


def _run_task_batch(
    tasks: list[dict],
    run_task: Callable[[dict], tuple[str, dict | None, Exception | None]],
    max_workers: int,
    *,
    fail_fast: bool = False,
    on_abort: Callable[[], None] | None = None,
) -> dict[str, tuple[dict | None, Exception | None]]:
    """Run independent tasks in parallel, optionally cancelling/aborting on first failure."""
    if not tasks:
        return {}
    task_order = [task["name"] for task in tasks]
    outcomes: dict[str, tuple[dict | None, Exception | None]] = {}
    first_failure: Exception | None = None
    workers = max(1, min(max_workers, len(tasks)))
    pool = ThreadPoolExecutor(max_workers=workers)
    try:
        pending = {pool.submit(run_task, task) for task in tasks}
        while pending:
            done, pending = wait(pending, return_when=FIRST_COMPLETED)
            for fut in done:
                name, record, error = fut.result()
                outcomes[name] = (record, error)
                if error is not None and not isinstance(error, _CancelledError) and first_failure is None:
                    first_failure = error
            if fail_fast and first_failure is not None:
                for fut in pending:
                    fut.cancel()
                if on_abort is not None:
                    on_abort()
                break
    finally:
        pool.shutdown(wait=True, cancel_futures=True)

    for name in task_order:
        if name in outcomes:
            record, _error = outcomes[name]
            if record is not None:
                print(f"{name}: {record['exit']} ({record['seconds']}s)", flush=True)
    if fail_fast and first_failure is not None:
        raise first_failure
    for name in task_order:
        if name in outcomes:
            _record, error = outcomes[name]
            if error is not None and not isinstance(error, _CancelledError):
                raise error
    return outcomes


def _tools_or_gate_dirty(engine_source: Path) -> bool:
    """Return True when tools/ or tests/gate.py has modified, staged, or untracked files."""
    try:
        res = subprocess.run(
            [
                "git",
                "-C",
                str(engine_source),
                "status",
                "--porcelain",
                "--",
                "tools/",
                "tests/gate.py",
                "tests/test_gate.py",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
    except (OSError, subprocess.CalledProcessError):
        return True
    return bool(res.stdout.strip())


def _parse_args(argv: list[str] | None = None) -> argparse.Namespace:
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
    p.add_argument(
        "--skip-module-deps",
        action="store_true",
        help="Skip the module-deps preflight check (when a host wrapper already checked it)",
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
        help="Skip the engine-audio corpus check and untouched tool self-tests; use full gate at milestones",
    )
    p.add_argument(
        "--unit",
        action="store_true",
        help="Fast inner-loop mode: build and run only engrave_core_tests, skipping goldens, audio, and tool self-tests",
    )
    p.add_argument(
        "--filter",
        type=str,
        default=None,
        help="GoogleTest filter forwarded to engrave_core_tests (runs in 1 shard)",
    )
    p.add_argument(
        "--fail-fast",
        action=argparse.BooleanOptionalAction,
        default=None,
        help="Stop parallel tasks/shards on first failure (default: enabled in --unit and --quick, disabled otherwise)",
    )
    p.add_argument(
        "--goldens-only",
        action="store_true",
        help="Run only the asset manifest check and golden comparison",
    )
    a = p.parse_args(argv)
    if a.unit and a.goldens_only:
        p.error("--unit cannot be combined with --goldens-only")
    if a.unit and a.quick:
        p.error("--unit cannot be combined with --quick")
    if a.filter is not None and a.goldens_only:
        p.error("--filter cannot be combined with --goldens-only")
    if not (a.no_audio or a.unit) and a.soundfont is None:
        p.error("--soundfont is required unless --no-audio or --unit is set")
    if a.fail_fast is None:
        a.fail_fast = bool(a.unit or a.quick)
    return a


def main():
    validate_dependencies()
    a = _parse_args()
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
    if a.no_audio or a.unit:
        os.environ.pop("MUSIC_MCP_SOUNDFONT", None)
    # Allow locating bazelisk installed in the Pixi environment when not on PATH.
    if (native / "bin").is_dir():
        os.environ["PATH"] = str(native / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["PYTHONPATH"] = os.pathsep.join(
        (str(REPO_ROOT / "tests"), str(REPO_ROOT / "tools"), os.environ.get("PYTHONPATH", ""))
    )
    # Engine test binaries resolve their fixtures at run time (no checkout path is compiled in).
    os.environ["ENGRAVE_TEST_SOURCE_ROOT"] = str(a.engine_source)
    start = time.monotonic()
    runner = _ProcessRunner(a.output, REPO_ROOT)

    def run(name, command, cwd=None, env=None, quiet=False):
        return runner.run(
            name,
            command,
            cwd=cwd,
            env=env,
            quiet=quiet,
            print_failure_tail=(a.goldens_only or a.unit or a.fail_fast),
        )

    def run_task(task):
        try:
            record = run(task["name"], task["command"], task.get("cwd"), task.get("env"), quiet=True)
            return task["name"], record, None
        except Exception as exc:
            return task["name"], None, exc

    rev = subprocess.check_output(["git", "-C", str(a.engine_source), "rev-parse", "HEAD"], text=True).strip()[:7]

    # Run independent preflight checks concurrently so a broken manifest, repo rule,
    # or stale module_deps fails before compilation starts.
    preflight_tasks = [
        dict(
            name="asset-manifest",
            command=[
                sys.executable,
                "-B",
                a.engine_source / "tools/install_assets.py",
                "--verify",
                a.assets,
            ],
        )
    ]
    if not a.goldens_only:
        preflight_tasks.append(
            dict(
                name="repo-rules",
                command=[
                    sys.executable,
                    "-B",
                    a.engine_source / "tools/check_repo_rules.py",
                    "--engine-root",
                    a.engine_source,
                ],
            )
        )
        if not a.skip_module_deps:
            preflight_tasks.append(
                dict(
                    name="module-deps",
                    command=[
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
            )
    _run_task_batch(
        preflight_tasks,
        run_task,
        max_workers=len(preflight_tasks),
        fail_fast=a.fail_fast,
        on_abort=runner.abort,
    )

    if not a.skip_build:
        if not a.goldens_only and manifest.is_file() and not (env_prefix / "fonts/Ubuntu-M.ttf").is_file():
            run("pixi-install", ["pixi", "install", "--locked", "--manifest-path", manifest])
        bazel = _find_bazel(env_prefix)
        a.repo_cache.mkdir(parents=True, exist_ok=True)
        a.disk_cache.mkdir(parents=True, exist_ok=True)
        a.build_dir.mkdir(parents=True, exist_ok=True)
        if a.goldens_only:
            build_targets = [f"//:{name}" for name in GOLDEN_BINARIES]
            expected_binaries = GOLDEN_BINARIES
        elif a.unit:
            build_targets = ["//engrave/tests:engrave_core_tests"]
            expected_binaries = ("engrave_core_tests",)
        else:
            build_targets = ["//:engine_tests"]
            expected_binaries = ENGINE_TEST_BINARIES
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
                    *build_targets,
                ],
                cwd=a.engine_source,
            )
            _stage_bep_outputs(bep_path, a.build_dir, expected_binaries)
        finally:
            bep_path.unlink(missing_ok=True)

    asset = "--assets=" + str(a.assets)
    golden_corpus = "--golden-corpus=" + str(REPO_ROOT / "tests/data/inputs/golden")
    inputs_corpus = "--inputs-corpus=" + str(REPO_ROOT / "tests/data/inputs")
    core_args = [
        asset,
        golden_corpus,
        inputs_corpus,
        "--mnx-out=" + str(a.output / "mnx-export"),
    ]
    if a.filter is not None:
        core_args.append(f"--filter={a.filter}")
    if a.fail_fast:
        core_args.append("--fail-fast")

    def build_core_tasks() -> tuple[list[dict], set[str]]:
        if a.filter is not None:
            name = "engrave_core_tests"
            cwd = a.output / name
            scratch = cwd / "tmp"
            scratch.mkdir(parents=True, exist_ok=True)
            return (
                [
                    dict(
                        name=name,
                        command=[a.build_dir / ("engrave_core_tests" + suffix), *core_args],
                        cwd=cwd,
                        env={"TMPDIR": str(scratch), "TMP": str(scratch), "TEMP": str(scratch)},
                    )
                ],
                {name},
            )
        shards = min(8, a.test_jobs)
        shard_tasks = []
        shard_names: set[str] = set()
        for shard in range(shards):
            name = f"engrave_core_tests-shard{shard}"
            shard_names.add(name)
            cwd = a.output / name
            scratch = cwd / "tmp"
            scratch.mkdir(parents=True, exist_ok=True)
            shard_tasks.append(
                dict(
                    name=name,
                    command=[a.build_dir / ("engrave_core_tests" + suffix), *core_args],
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
        return shard_tasks, shard_names

    if a.unit:
        core_tasks, _ = build_core_tasks()
        _run_task_batch(
            core_tasks,
            run_task,
            max_workers=a.test_jobs,
            fail_fast=a.fail_fast,
            on_abort=runner.abort,
        )
        report = dict(
            unit=True,
            filter=a.filter,
            fail_fast=a.fail_fast,
            seconds=round(time.monotonic() - start, 3),
            engine=subprocess.check_output(["git", "-C", str(a.engine_source), "rev-parse", "HEAD"], text=True).strip(),
        )
        (a.output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        return 0

    sources = sorted((REPO_ROOT / "tests/data/inputs/golden").glob("*")) + [
        REPO_ROOT / "tests/data/inputs/evening.musicxml"
    ]
    sources += [
        a.engine_source / "engrave/tests/io/mnx/data" / name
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
        return _compare_goldens(a, sources, platform, suffix, run, runner, start)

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
    core_tasks, core_shard_names = build_core_tasks()
    tasks.extend(core_tasks)
    output_shards = min(8, a.test_jobs)
    for shard in range(output_shards):
        name = f"engrave_output_test-shard{shard}"
        cwd = a.output / name
        # Some tests use predictable filenames in the OS temp directory.
        scratch = cwd / "tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        tasks.append(
            dict(
                name=name,
                command=[a.build_dir / ("engrave_output_test" + suffix), *output_args],
                cwd=cwd,
                env={
                    "TEST_TOTAL_SHARDS": str(output_shards),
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
                a.engine_source / "engrave/tests/score",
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
    run_tool_tests = (not a.quick) or _tools_or_gate_dirty(a.engine_source)
    if run_tool_tests:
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
                name="style-files",
                command=[sys.executable, "-B", a.engine_source / "tools/test_style_files.py"],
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
    if run_tool_tests:
        tasks.append(
            dict(
                name="gate-staging",
                command=[sys.executable, "-B", REPO_ROOT / "tests/test_gate.py"],
                cwd=REPO_ROOT / "tests",
            )
        )
    # Schema validation reads the import suite's export; it starts only after
    # all engrave_core_tests shards have completed.
    mnx_schema_task = (
        None
        if a.filter is not None
        else dict(
            name="mnx_schema",
            command=[
                sys.executable,
                REPO_ROOT / "tests/engrave_testing/check_mnx_schema.py",
                a.output / "mnx-export",
                a.engine_source / "engrave/io/mnx/model/mnx-schema.json",
            ],
        )
    )
    return _compare_goldens(
        a,
        sources,
        platform,
        suffix,
        run,
        runner,
        start,
        tasks=tasks,
        core_shard_names=core_shard_names,
        mnx_schema_task=mnx_schema_task,
        skipped_tool_tests=not run_tool_tests,
    )


def _compare_goldens(
    a,
    sources,
    platform,
    suffix,
    run,
    runner: _ProcessRunner,
    start,
    *,
    tasks=(),
    core_shard_names=frozenset(),
    mnx_schema_task=None,
    skipped_tool_tests: bool = False,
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
        if runner.abort_event.is_set():
            raise _CancelledError(source.name)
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
        if runner.abort_event.is_set():
            raise _CancelledError(source.name)
        with zipfile.ZipFile(raw / "score.mscz") as archive:
            master = next(n for n in archive.namelist() if n.endswith(".mscx") and "/" not in n)
            (raw / "score.mscx").write_bytes(archive.read(master))
        dump = runner.check_output(
            [
                str(semantic_dump),
                str(a.assets),
                str(raw / "score.mscz"),
            ],
            timeout=120,
        )
        if runner.abort_event.is_set():
            raise _CancelledError(source.name)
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
    first_failure: Exception | None = None
    aborted = False

    pool = ThreadPoolExecutor(max_workers=a.test_jobs)
    try:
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
                if error is not None and not isinstance(error, _CancelledError) and first_failure is None:
                    first_failure = error
                if name in remaining_core_shards:
                    remaining_core_shards.remove(name)
                    if error is not None:
                        core_shards_ok = False
                    if (
                        not remaining_core_shards
                        and core_shards_ok
                        and mnx_schema_task is not None
                        and not mnx_submitted
                        and not (a.fail_fast and first_failure is not None)
                    ):
                        mnx_fut = pool.submit(run_task, mnx_schema_task)
                        future_kind[mnx_fut] = ("task", mnx_schema_task["name"])
                        pending.add(mnx_fut)
                        mnx_submitted = True
            for fut, source in done_captures:
                try:
                    item = fut.result()
                except _CancelledError:
                    continue
                except Exception as exc:
                    capture_errors[source] = exc
                    if first_failure is None:
                        first_failure = exc
                else:
                    captured[source] = item
                    if a.fail_fast and first_failure is not None:
                        continue
                    try:
                        pdf_names[source] = describe_render_pdf(item[1], item[2])
                    except Exception as exc:
                        pdf_errors[source] = exc
                        if first_failure is None:
                            first_failure = exc
            if a.fail_fast and first_failure is not None:
                aborted = True
                for fut in pending:
                    fut.cancel()
                runner.abort()
                break
    finally:
        pool.shutdown(wait=True, cancel_futures=True)

    # Report buffered task results in submission order, never completion order.
    for name in task_order:
        if name in task_outcomes:
            record, _error = task_outcomes[name]
            if record is not None:
                print(f"{name}: {record['exit']} ({record['seconds']}s)", flush=True)
    if aborted and first_failure is not None:
        raise first_failure
    for name in task_order:
        if name in task_outcomes:
            _record, error = task_outcomes[name]
            if error is not None and not isinstance(error, _CancelledError):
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
        if skipped_tool_tests:
            print(
                "quick mode: skipped engine-audio corpus check and untouched tool self-tests (required at milestones)",
                flush=True,
            )
        else:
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
