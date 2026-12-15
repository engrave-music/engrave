"""Unit tests for tools/audit_dead_symbols.py."""

import io
import json
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

import audit_dead_symbols as audit


def write(root: Path, rel: str, text: str) -> Path:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


WIDGET_MODULE = """export module engrave.engraving.widget;
export namespace mu {
struct Widget {
    Widget();
    ~Widget();
    int used() const;
    int unused() const;
    int called_by_tests() const;
    int called_by_host() const;
    void recursive_only(int depth);
    bool operator==(const Widget &) const;
    virtual void draw() const;
    void paint() const override;
    template <class T>
    T convert(const T &value) const;
};
}
"""

WIDGET_SOURCE = """module engrave.engraving.widget;
namespace mu {
Widget::Widget() {}
Widget::~Widget() {}

// Widget::unused() is mentioned only in comments and "Widget::unused()" strings.
int Widget::used() const { return 1; }

int Widget::unused() const {
    return 2;
}

int Widget::called_by_tests() const { return 3; }
int Widget::called_by_host() const { return 4; }
void Widget::recursive_only(int depth) {
    if (depth > 0) {
        recursive_only(depth - 1);
    }
}
bool Widget::operator==(const Widget &) const { return true; }
void Widget::draw() const {}
void Widget::paint() const {}
template <class T>
T Widget::convert(const T &value) const { return value; }
int caller(const Widget &w) { return w.used() + w.convert(1); }
}
"""


class EngineTree:
    def __init__(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name) / "engine"
        self.host = Path(self._tmp.name) / "host"
        write(self.root, "engrave/score/modules/widget.cppm", WIDGET_MODULE)
        write(self.root, "engrave/score/dom/widget.cpp", WIDGET_SOURCE)
        write(self.root, "engrave/tests/widget_test.cpp", "void t(const mu::Widget &w) { w.called_by_tests(); }\n")
        write(self.host, "engrave_mcp/host.cpp", "int h(const mu::Widget &w) { return w.called_by_host(); }\n")

    def __enter__(self) -> "EngineTree":
        return self

    def __exit__(self, *exc: object) -> None:
        self._tmp.cleanup()

    def candidates(self, *, extra: bool = True, **kwargs) -> dict[str, audit.Candidate]:
        inventory = audit.build_inventory(self.root, [self.host] if extra else [])
        return {c.qualified: c for c in audit.candidates(inventory, **kwargs)}


class InventoryTest(unittest.TestCase):
    # Symbols are qualified as their definitions spell them, without the enclosing namespace.
    def test_reports_only_unreferenced_methods(self) -> None:
        with EngineTree() as tree:
            found = tree.candidates()
            # Self-recursion names the method only inside its own definition, so it is not a use
            # the lexical count can tell apart; it shows up as one reference.
            self.assertEqual(sorted(found), ["Widget::unused"])
            unused = found["Widget::unused"]
            self.assertEqual((unused.path, unused.line), ("engrave/score/dom/widget.cpp", 9))
            self.assertEqual(unused.references, 0)
            self.assertEqual((unused.engine_refs, unused.test_refs, unused.extra_refs), (2, 0, 0))

    def test_extra_root_and_tests_count_as_references(self) -> None:
        with EngineTree() as tree:
            self.assertIn("Widget::called_by_host", tree.candidates(extra=False))
            self.assertNotIn("Widget::called_by_tests", tree.candidates(extra=False))

    def test_max_refs_widens_to_near_dead_methods(self) -> None:
        with EngineTree() as tree:
            found = tree.candidates(max_refs=1)
            self.assertIn("Widget::recursive_only", found)
            self.assertEqual(found["Widget::recursive_only"].references, 1)
            self.assertIn("Widget::used", found)

    def test_skips_special_virtual_public_and_test_definitions(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/api/modules/api.cppm",
                "export module engrave;\nexport namespace engrave {\nstruct Engine {\n    int never_called() const;\n};\n}\n",
            )
            write(
                tree.root,
                "engrave/api/api/engine.cpp",
                "namespace engrave {\nint Engine::never_called() const { return 0; }\n}\n",
            )
            write(tree.root, "engrave/tests/helper.cpp", "int Helper::only_in_tests() const { return 0; }\n")
            found = tree.candidates(max_refs=5)
            for name in ("Widget", "~Widget", "operator==", "draw", "paint", "never_called", "only_in_tests"):
                self.assertNotIn(f"Widget::{name}", found)
            self.assertNotIn("Engine::never_called", found)
            self.assertNotIn("Helper::only_in_tests", found)

    def test_declarations_and_calls_are_told_apart(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/score/dom/statements.cpp",
                "void run(mu::Widget &w) {\n    if (x) unused_call(1);\n    else unused_call(2);\n}\n",
            )
            write(tree.root, "engrave/score/dom/calls.cpp", "int Calls::unused_call(int v) { return v; }\n")
            # Two call statements, one definition: still referenced.
            self.assertNotIn("Calls::unused_call", tree.candidates())

    def test_path_filter_and_template_qualifiers(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/other/thing.cpp", "template <>\nint Box<int>::lonely() const {\n    return 0;\n}\n")
            self.assertEqual(sorted(tree.candidates(paths=["engrave/other"])), ["Box<int>::lonely"])
            self.assertEqual(sorted(tree.candidates(paths=["engrave/score/dom/widget.cpp"])), ["Widget::unused"])

    def test_vendored_and_hidden_trees_are_skipped(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/score/thirdparty/lib.cpp", "int Lib::orphan() { return 0; }\n")
            write(tree.root, "engrave/.cache/gen.cpp", "int Gen::orphan() { return 0; }\n")
            found = tree.candidates()
            self.assertNotIn("Lib::orphan", found)
            self.assertNotIn("Gen::orphan", found)

    def test_extra_root_containing_the_engine_is_not_double_counted(self) -> None:
        with EngineTree() as tree:
            inventory = audit.build_inventory(tree.root, [tree.root.parent])
            found = {c.qualified: c for c in audit.candidates(inventory)}
            self.assertIn("Widget::unused", found)
            self.assertEqual(found["Widget::unused"].extra_refs, 0)


class MainTest(unittest.TestCase):
    def test_json_and_table_output(self) -> None:
        with EngineTree() as tree:
            out = io.StringIO()
            with redirect_stdout(out):
                self.assertEqual(
                    audit.main(["--engine-root", str(tree.root), "--extra-root", str(tree.host), "--json"]), 0
                )
            rows = json.loads(out.getvalue())
            self.assertEqual([row["qualified"] for row in rows], ["Widget::unused"])
            out = io.StringIO()
            err = io.StringIO()
            with redirect_stdout(out), redirect_stderr(err):
                self.assertEqual(audit.main(["--engine-root", str(tree.root)]), 0)
            self.assertIn("Widget::unused", out.getvalue())
            self.assertIn("engrave/score/dom/widget.cpp:9", out.getvalue())
            self.assertIn("candidate(s)", err.getvalue())


if __name__ == "__main__":
    unittest.main()
