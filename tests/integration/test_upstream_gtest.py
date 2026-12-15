"""Runner for upstream engraving playback and MPE GoogleTest binaries.

Asserts the pinned test inventory (96 engraving playback tests in 10 suites,
10 MPE tests in 3 suites) and fails on any failure, unexpected skip, disabled
test, or zero-test run. Suites run serially in isolated temporary working
directories so playback timing assertions stay uncontended.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from engrave_testing.paths import REPO_ROOT

EXPECTED_SUITES = {
    "engraving_playback_tests": {"total": 96, "test_suites": 10},
    "mpe_tests": {"total": 10, "test_suites": 3},
}
ALLOWED_SKIPS: set[str] = set()
ALLOWED_DISABLED = 0


def _first_path(env_var: str, candidates: tuple[Path, ...], check) -> Path:
    if os.environ.get(env_var):
        return Path(os.environ[env_var]).resolve()
    return next((c.resolve() for c in candidates if check(c)), candidates[0].resolve())


def parse_gtest_output(text: str) -> dict:
    # Support loia::test verbose output (PASS/SKIP/FAIL lines + [loia::test] summary)
    # as well as legacy GoogleTest output if ever encountered.
    m_loia = re.search(
        r"\[loia::test\]\s+(\d+)\s+passed,\s+(\d+)\s+failed(?:,\s+(\d+)\s+skipped)?",
        text,
    )
    if m_loia:
        passed = int(m_loia.group(1))
        failed = int(m_loia.group(2))
        skipped = int(m_loia.group(3)) if m_loia.group(3) else 0
        passed_names = re.findall(r"^PASS\s+(\S+)", text, flags=re.MULTILINE)
        skipped_names = re.findall(r"^SKIP\s+(\S+)", text, flags=re.MULTILINE)
        failed_names = list(dict.fromkeys(re.findall(r"^FAIL\s+(\S+)", text, flags=re.MULTILINE)))
        all_names = passed_names + skipped_names + failed_names
        suites = {name.split("/", 1)[0] for name in all_names if "/" in name}
        return {
            "total": passed + failed + skipped,
            "suites": len(suites),
            "passed": passed,
            "failed": failed,
            "skipped": skipped,
            "disabled": 0,
            "failed_tests": failed_names,
            "skipped_tests": list(dict.fromkeys(skipped_names)),
        }

    def _num(pattern: str) -> int:
        m = re.search(pattern, text)
        return int(m.group(1)) if m else 0

    m_run = re.search(r"Running\s+(\d+)\s+tests?\s+from\s+(\d+)\s+test\s+suite", text)
    return {
        "total": int(m_run.group(1)) if m_run else 0,
        "suites": int(m_run.group(2)) if m_run else 0,
        "passed": _num(r"\[\s*PASSED\s*\]\s+(\d+)\s+tests?"),
        "failed": _num(r"\[\s*FAILED\s*\]\s+(\d+)\s+tests?, listed below:"),
        "skipped": _num(r"\[\s*SKIPPED\s*\]\s+(\d+)\s+tests?, listed below:"),
        "disabled": _num(r"YOU HAVE\s+(\d+)\s+DISABLED TESTS?"),
        "failed_tests": list(dict.fromkeys(re.findall(r"\[\s*FAILED\s*\]\s+([A-Za-z0-9_]+\.[A-Za-z0-9_]+)", text))),
        "skipped_tests": list(dict.fromkeys(re.findall(r"\[\s*SKIPPED\s*\]\s+([A-Za-z0-9_]+\.[A-Za-z0-9_]+)", text))),
    }


def check_expected_counts(suite_name: str, stats: dict, filtered: bool) -> list[str]:
    problems: list[str] = []
    expected = EXPECTED_SUITES.get(suite_name)
    total = stats.get("total", 0)
    if total <= 0:
        problems.append(f"{suite_name}: ran 0 tests")
    if stats.get("failed", 0):
        problems.append(f"{suite_name}: {stats['failed']} failed test(s)")
    if unexpected_skips := sorted(set(stats.get("skipped_tests", [])) - ALLOWED_SKIPS):
        problems.append(f"{suite_name}: unexpected skipped tests {unexpected_skips}")
    if stats.get("disabled", 0) > ALLOWED_DISABLED:
        problems.append(f"{suite_name}: {stats['disabled']} disabled test(s)")
    if expected and not filtered:
        if total != expected["total"]:
            problems.append(f"{suite_name}: ran {total} tests, expected exactly {expected['total']}")
        if stats.get("suites", 0) != expected["test_suites"]:
            problems.append(f"{suite_name}: ran {stats.get('suites', 0)} test suites, expected {expected['test_suites']}")
        if stats.get("passed", 0) != expected["total"]:
            problems.append(f"{suite_name}: passed {stats.get('passed', 0)} tests, expected {expected['total']}")
        if stats.get("skipped", 0):
            problems.append(f"{suite_name}: {stats['skipped']} skipped test(s); pinned inventory expects none")
    return problems


def run_suite(
    suite_name: str,
    binary_path: Path,
    assets_dir: Path,
    engraving_data_dir: Path,
    gtest_filter: str | None,
    output_dir: Path | None,
    timeout: int,
) -> dict:
    if not binary_path.is_file():
        return dict(
            name=suite_name, status="missing_binary", binary=str(binary_path), returncode=-1,
            error=f"Binary not found: {binary_path}", elapsed_seconds=0.0, stats={}, stdout="", stderr="",
        )
    cmd = [
        str(binary_path),
        f"--assets={assets_dir}",
        f"--engraving-data={engraving_data_dir}",
        "--verbose",
        "--color=never",
    ]
    if gtest_filter:
        cmd.append(f"--filter={gtest_filter}")
    t0 = time.perf_counter()
    with tempfile.TemporaryDirectory(prefix="gtest_") as tmp_cwd:
        try:
            proc = subprocess.run(
                cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout, cwd=tmp_cwd,
            )
            stdout, stderr, rc = proc.stdout, proc.stderr, proc.returncode
        except subprocess.TimeoutExpired as exc:
            raw_out, raw_err = exc.stdout or "", exc.stderr or ""
            stdout = raw_out.decode("utf-8", errors="replace") if isinstance(raw_out, bytes) else raw_out
            stderr = raw_err.decode("utf-8", errors="replace") if isinstance(raw_err, bytes) else raw_err
            rc = -1
    elapsed = round(time.perf_counter() - t0, 2)
    stats = parse_gtest_output(stdout)
    if output_dir:
        output_dir.mkdir(parents=True, exist_ok=True)
        (output_dir / f"{suite_name}.stdout.log").write_text(stdout, encoding="utf-8")
        (output_dir / f"{suite_name}.stderr.log").write_text(stderr, encoding="utf-8")
    problems = check_expected_counts(suite_name, stats, filtered=bool(gtest_filter))
    return dict(
        name=suite_name, status="passed" if rc == 0 and not problems else "failed", binary=str(binary_path),
        returncode=rc, elapsed_seconds=elapsed, stats=stats, expected=EXPECTED_SUITES.get(suite_name),
        count_problems=problems, stdout=stdout, stderr=stderr,
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin-dir", type=Path, default=_first_path(
        "ENGRAVE_MCP_BIN_DIR", (REPO_ROOT / "build/gate-release", REPO_ROOT / "build/release", REPO_ROOT / "build"), Path.is_dir,
    ))
    parser.add_argument("--assets", type=Path, default=_first_path(
        "ENGRAVE_MCP_RESOURCES", (REPO_ROOT / ".runtime/assets", REPO_ROOT / "../.runtime/assets"),
        lambda p: (p / "engraving/instruments/instruments.xml").is_file(),
    ))
    parser.add_argument("--engraving-data", type=Path, default=_first_path(
        "ENGRAVING_TESTS_DATA_ROOT", (REPO_ROOT / "engrave/tests/score", REPO_ROOT / "../vendor/engrave/engrave/tests/score"),
        lambda p: (p / "playback/playbackeventsrenderer_data").is_dir(),
    ))
    parser.add_argument("--suite", choices=["all", "engraving_playback", "mpe"], default="all")
    parser.add_argument("--filter", "--gtest_filter", dest="filter", default=None)
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("-j", "--jobs", type=int, default=1)
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be at least 1")

    bin_dir, assets_dir, data_dir = args.bin_dir.resolve(), args.assets.resolve(), args.engraving_data.resolve()
    ext = ".exe" if sys.platform == "win32" else ""
    suites = [
        (name, bin_dir / f"{name}{ext}")
        for key, name in (("engraving_playback", "engraving_playback_tests"), ("mpe", "mpe_tests"))
        if args.suite in ("all", key)
    ]

    results, all_passed = [], True
    for suite_name, binary_path in suites:
        print(f"Running suite '{suite_name}'...", flush=True)
        res = run_suite(suite_name, binary_path, assets_dir, data_dir, args.filter, args.output, args.timeout)
        stdout, stderr = res.pop("stdout", ""), res.pop("stderr", "")
        if args.verbose or res["status"] == "failed":
            if stdout:
                print(stdout)
            if stderr:
                print(stderr, file=sys.stderr)
            for problem in res.get("count_problems", []):
                print(f"  count check: {problem}", file=sys.stderr)
        stats, sec = res.get("stats", {}), res["elapsed_seconds"]
        if res["status"] == "passed":
            exp = res.get("expected")
            suffix = f" (exact inventory {exp['total']})" if exp else ""
            print(f"  -> PASSED: {stats.get('passed', 0)}/{stats.get('total', 0)} tests in {sec}s{suffix}")
        elif res["status"] == "missing_binary":
            print(f"  -> MISSING: {res['error']}")
            all_passed = False
        else:
            print(f"  -> FAILED: exit code {res['returncode']}, {stats.get('failed', 0)} failed (out of {stats.get('total', 0)}) in {sec}s")
            for name in stats.get("failed_tests", []):
                print(f"       * {name}")
            for problem in res.get("count_problems", []):
                print(f"       ! {problem}")
            all_passed = False
        results.append(res)

    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
        summary = {"timestamp": time.time(), "status": "passed" if all_passed else "failed", "jobs": 1, "suites": results}
        (args.output / "gtest_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")

    print(f"Result: {'ALL SUITES PASSED' if all_passed else 'SOME SUITES FAILED'}")
    if not all_passed:
        sys.exit(1)


if __name__ == "__main__":
    main()
