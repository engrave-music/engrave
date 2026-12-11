"""Unit tests for tests/gate.py's BEP binary staging."""

import json
import os
import tempfile
import unittest
from pathlib import Path

from gate import _stage_bep_outputs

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


if __name__ == "__main__":
    unittest.main()
