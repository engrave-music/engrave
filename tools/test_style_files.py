"""Unit tests for tools/style_files.py and tools/format.py --changed."""

from __future__ import annotations

import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import format as fmt
import style_files


def _git(root: Path, *args: str) -> None:
    subprocess.run(["git", "-C", str(root), *args], check=True, capture_output=True)


def _write(root: Path, rel: str, content: str = "int x = 0;\n") -> Path:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")
    return path


class StyleFilesTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name).resolve()
        _git(self.root, "init", "-q")
        _write(self.root, ".gitignore", "*.ignored.cpp\nbuild/\n")
        _write(self.root, "engrave/score/clean.cpp")
        _write(self.root, "engrave/score/edited.cpp")
        _write(self.root, "engrave/score/deleted.cpp")
        _write(self.root, "engrave/score/old_name.cpp")
        _write(self.root, "engrave/io/thirdparty/vendor.cpp")
        _write(self.root, "engrave/score/readme.txt", "hello\n")
        _git(self.root, "add", ".")
        _git(self.root, "-c", "user.name=Test", "-c", "user.email=test@example.com", "commit", "-qm", "init")

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def test_engine_files_includes_untracked_non_ignored_and_skips_ignored_and_thirdparty(self) -> None:
        untracked = _write(self.root, "engrave/score/new_unit.cppm", "export module engrave.new_unit;\n")
        _write(self.root, "engrave/score/skip.ignored.cpp")
        _write(self.root, "engrave/io/thirdparty/new_vendor.cpp")
        _write(self.root, "outside/other.cpp")

        found = style_files.engine_files([self.root], self.root)
        self.assertIn(untracked, found)
        self.assertIn(self.root / "engrave/score/clean.cpp", found)
        self.assertNotIn(self.root / "engrave/score/skip.ignored.cpp", found)
        self.assertNotIn(self.root / "engrave/io/thirdparty/vendor.cpp", found)
        self.assertNotIn(self.root / "engrave/io/thirdparty/new_vendor.cpp", found)
        self.assertNotIn(self.root / "outside/other.cpp", found)
        self.assertNotIn(self.root / "engrave/score/readme.txt", found)

    def test_changed_engine_files_covers_modified_staged_renamed_and_untracked(self) -> None:
        self.assertEqual(style_files.changed_engine_files(engine_root=self.root), [])

        edited = _write(self.root, "engrave/score/edited.cpp", "int x = 1;\n")
        staged = _write(self.root, "engrave/api/staged.cppm", "export module engrave.staged;\n")
        _git(self.root, "add", "engrave/api/staged.cppm")
        _git(self.root, "mv", "engrave/score/old_name.cpp", "engrave/score/renamed_file.cpp")
        renamed = self.root / "engrave/score/renamed_file.cpp"
        (self.root / "engrave/score/deleted.cpp").unlink()
        untracked = _write(self.root, "engrave/newdir/fresh.cpp", "int y = 2;\n")
        _write(self.root, "engrave/score/skip.ignored.cpp")
        _write(self.root, "engrave/io/thirdparty/vendor.cpp", "int v = 9;\n")

        changed = style_files.changed_engine_files(engine_root=self.root)
        self.assertEqual(changed, sorted([edited, staged, renamed, untracked]))

        scoped = style_files.changed_engine_files([self.root / "engrave/api"], engine_root=self.root)
        self.assertEqual(scoped, [staged])

    def test_format_changed_flag_clean_and_dirty(self) -> None:
        with patch.object(fmt, "format_files", return_value=0) as mock_fmt:
            self.assertEqual(fmt.main(["--changed", "--check", "--engine-root", str(self.root)]), 0)
            mock_fmt.assert_not_called()

        untracked = _write(self.root, "engrave/score/new_file.cpp", "int   bad = 1;\n")
        with patch.object(fmt, "format_files", return_value=0) as mock_fmt:
            self.assertEqual(fmt.main(["--changed", "--check", "--engine-root", str(self.root)]), 0)
            mock_fmt.assert_called_once()
            _, selected = mock_fmt.call_args.args
            self.assertEqual(selected, [untracked])


if __name__ == "__main__":
    unittest.main()
