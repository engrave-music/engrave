"""Unit tests for tests/gate.py: BEP staging, CLI modes, dirty detection, and fail-fast."""

import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

from gate import (
    _CancelledError,
    _parse_args,
    _ProcessRunner,
    _run_task_batch,
    _stage_bep_outputs,
    _tools_or_gate_dirty,
)

EXE = ".exe" if os.name == "nt" else ""
LIB = ".dll" if os.name == "nt" else ".so"


class StageBepOutputsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.bazel_out = self.root / "bazel-out"
        self.bazel_out.mkdir()
        self.out = self.root / "staged"
        self.bep = self.root / "bep.json"

    def tearDown(self):
        self.tmp.cleanup()

    def output(self, name, data=b"binary", executable=True):
        path = self.bazel_out / name
        path.write_bytes(data)
        if executable:
            path.chmod(0o755)
        return path

    def write_bep(self, default, runtime=(), extra_ids=()):
        """One completed target whose default and runtime output groups name one file set each."""
        events = [
            {"id": {"namedSet": {"id": "0"}}, "namedSetOfFiles": {"files": [{"uri": p.as_uri()} for p in default]}},
            {"id": {"namedSet": {"id": "1"}}, "namedSetOfFiles": {"files": [{"uri": p.as_uri()} for p in runtime]}},
            {
                "completed": {
                    "outputGroup": [
                        {"name": "default", "fileSets": [{"id": "0"}, *({"id": i} for i in extra_ids)]},
                        {"name": "runtime_dynamic_libraries", "fileSets": [{"id": "1"}]},
                    ]
                }
            },
        ]
        self.bep.write_text("\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8")

    def test_stages_binaries_and_runtime_libraries_only(self):
        tool = self.output("tool" + EXE)
        lib = self.output("libdep" + LIB)
        other = self.output("tool.pdb" if os.name == "nt" else "tool.a", executable=False)
        self.write_bep([tool, other], [lib])
        staged = _stage_bep_outputs(self.bep, self.out, ["tool"])
        self.assertEqual(sorted(p.name for p in staged), sorted([tool.name, lib.name]))
        self.assertEqual((self.out / tool.name).read_bytes(), b"binary")
        self.assertFalse((self.out / other.name).exists())

    def test_identical_content_is_kept_and_changed_content_is_recopied(self):
        tool = self.output("tool" + EXE, b"version-1")
        self.write_bep([tool])
        _stage_bep_outputs(self.bep, self.out)
        dst = self.out / tool.name

        # Same bytes, different mtime: kept as is.
        os.utime(dst, ns=(1_000_000_000, 1_000_000_000))
        _stage_bep_outputs(self.bep, self.out)
        self.assertEqual(dst.stat().st_mtime_ns, 1_000_000_000)

        # Same size and mtime, different bytes: size+mtime would have kept the stale binary.
        tool.write_bytes(b"version-2")
        stat = tool.stat()
        os.utime(dst, ns=(stat.st_atime_ns, stat.st_mtime_ns))
        self.assertEqual(dst.stat().st_size, stat.st_size)
        _stage_bep_outputs(self.bep, self.out)
        self.assertEqual(dst.read_bytes(), b"version-2")

    def test_missing_output_fails(self):
        tool = self.output("tool" + EXE)
        gone = self.bazel_out / ("gone" + EXE)
        self.write_bep([tool, gone])
        with self.assertRaisesRegex(RuntimeError, "missing on disk"):
            _stage_bep_outputs(self.bep, self.out)

    def test_nothing_to_stage_fails(self):
        self.write_bep([self.output("tool.pdb" if os.name == "nt" else "tool.a", executable=False)])
        with self.assertRaisesRegex(RuntimeError, "no executables or runtime libraries"):
            _stage_bep_outputs(self.bep, self.out)

    def test_no_reported_outputs_fails(self):
        self.bep.write_text(json.dumps({"started": {}}) + "\n", encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "no output file sets"):
            _stage_bep_outputs(self.bep, self.out)

    def test_undefined_file_set_fails(self):
        self.write_bep([self.output("tool" + EXE)], extra_ids=["7"])
        with self.assertRaisesRegex(RuntimeError, r"\['7'\] are referenced but never defined"):
            _stage_bep_outputs(self.bep, self.out)

    def test_expected_binary_absent_fails(self):
        self.write_bep([self.output("tool" + EXE)])
        with self.assertRaisesRegex(RuntimeError, r"expected binaries were not staged: \['other'\]"):
            _stage_bep_outputs(self.bep, self.out, ["tool", "other"])


class GateCliAndHelpersTests(unittest.TestCase):
    def test_parse_args_modes_and_fail_fast_defaults(self):
        base = ["--assets", "assets", "--output", "out"]

        unit = _parse_args([*base, "--unit", "--filter", "EditResult*"])
        self.assertTrue(unit.unit)
        self.assertEqual(unit.filter, "EditResult*")
        self.assertTrue(unit.fail_fast)
        self.assertIsNone(unit.soundfont)

        unit_keep_going = _parse_args([*base, "--unit", "--no-fail-fast"])
        self.assertFalse(unit_keep_going.fail_fast)

        quick = _parse_args([*base, "--quick", "--soundfont", "gm.sf3"])
        self.assertTrue(quick.quick)
        self.assertTrue(quick.fail_fast)

        full = _parse_args([*base, "--soundfont", "gm.sf3", "--skip-module-deps"])
        self.assertFalse(full.fail_fast)
        self.assertTrue(full.skip_module_deps)

        full_ff = _parse_args([*base, "--no-audio", "--fail-fast"])
        self.assertTrue(full_ff.fail_fast)

        for bad in (
            [*base, "--unit", "--goldens-only"],
            [*base, "--unit", "--quick"],
            [*base, "--goldens-only", "--filter", "Foo*"],
            base,  # missing --soundfont without --no-audio or --unit
        ):
            with self.subTest(bad=bad), self.assertRaises(SystemExit):
                _parse_args(bad)

    def test_tools_or_gate_dirty_detection(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            subprocess.run(["git", "-C", str(root), "init", "-q"], check=True, capture_output=True)
            for rel in ("tools/helper.py", "tests/gate.py", "engrave/score/foo.cpp"):
                p = root / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text("clean\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(root), "add", "."], check=True, capture_output=True)
            subprocess.run(
                ["git", "-C", str(root), "-c", "user.name=T", "-c", "user.email=t@e", "commit", "-qm", "init"],
                check=True,
                capture_output=True,
            )

            self.assertFalse(_tools_or_gate_dirty(root))

            # C++ edits under engrave/ do not mark tools/ or gate.py dirty.
            (root / "engrave/score/foo.cpp").write_text("changed\n", encoding="utf-8")
            self.assertFalse(_tools_or_gate_dirty(root))

            # Untracked file under tools/ marks dirty.
            extra = root / "tools/new_script.py"
            extra.write_text("print(1)\n", encoding="utf-8")
            self.assertTrue(_tools_or_gate_dirty(root))
            extra.unlink()
            self.assertFalse(_tools_or_gate_dirty(root))

            # Modifying tests/gate.py marks dirty.
            (root / "tests/gate.py").write_text("edited\n", encoding="utf-8")
            self.assertTrue(_tools_or_gate_dirty(root))

    def test_fail_fast_aborts_slow_sibling_subprocesses(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp).resolve()
            runner = _ProcessRunner(out, out)

            def run_task(task):
                try:
                    rec = runner.run(task["name"], task["command"], quiet=True)
                    return task["name"], rec, None
                except Exception as exc:
                    return task["name"], None, exc

            tasks = [
                dict(name="fast-fail", command=[sys.executable, "-c", "import sys; sys.exit(1)"]),
                dict(name="slow-peer", command=[sys.executable, "-c", "import time; time.sleep(30)"]),
                dict(name="queued-peer", command=[sys.executable, "-c", "import time; time.sleep(30)"]),
            ]
            t0 = time.monotonic()
            with self.assertRaisesRegex(RuntimeError, "fast-fail"):
                _run_task_batch(tasks, run_task, max_workers=2, fail_fast=True, on_abort=runner.abort)
            elapsed = time.monotonic() - t0
            self.assertLess(elapsed, 8.0, f"fail-fast waited too long ({elapsed:.2f}s)")
            self.assertTrue(runner.abort_event.is_set())

    def test_no_fail_fast_runs_all_tasks_to_completion(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp).resolve()
            runner = _ProcessRunner(out, out)
            ran = []

            def run_task(task):
                try:
                    rec = runner.run(task["name"], task["command"], quiet=True)
                    ran.append(task["name"])
                    return task["name"], rec, None
                except _CancelledError as exc:
                    return task["name"], None, exc
                except Exception as exc:
                    ran.append(task["name"])
                    return task["name"], None, exc

            tasks = [
                dict(name="fail-first", command=[sys.executable, "-c", "import sys; sys.exit(1)"]),
                dict(name="pass-second", command=[sys.executable, "-c", "import time; time.sleep(0.1)"]),
            ]
            with self.assertRaisesRegex(RuntimeError, "fail-first"):
                _run_task_batch(tasks, run_task, max_workers=2, fail_fast=False, on_abort=runner.abort)
            self.assertEqual(set(ran), {"fail-first", "pass-second"})
            self.assertFalse(runner.abort_event.is_set())


if __name__ == "__main__":
    unittest.main()
