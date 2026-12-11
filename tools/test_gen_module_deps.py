import json
import tempfile
import unittest
from pathlib import Path

import gen_module_deps as gen


def _rule(name, kind="cc_module_library", **attrs):
    attribute = []
    for key, value in attrs.items():
        if key in ("interface", "module_name"):
            value = "//:" + value if key == "interface" else value
            attribute.append({"name": key, "stringValue": value, "explicitlySpecified": True})
        elif key in ("partitions", "internal_partitions"):
            entries = [{"key": "//:" + k, "value": v} for k, v in value.items()]
            attribute.append({"name": key, "labelKeyedStringDictValue": entries, "explicitlySpecified": True})
        elif key == "src_imports":
            entries = [{"key": k, "value": v} for k, v in value.items()]
            attribute.append({"name": key, "stringListDictValue": entries, "explicitlySpecified": True})
        else:
            attribute.append({"name": key, "stringListValue": value, "explicitlySpecified": True})
    return json.dumps({"type": "RULE", "rule": {"name": "//:" + name, "ruleClass": kind, "attribute": attribute}})


class ScanTests(unittest.TestCase):
    def scan(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "u.cpp")
            path.write_text(text, encoding="utf-8")
            return gen.scan_unit(path, "u.cpp")

    def test_ignores_comments_and_string_literals(self):
        unit = self.scan(
            "module;\n#include <x.h>\nexport module a.b:p;\n"
            "// import fake.line;\n/* import fake.block;\n*/\n"
            'const char* s = "import fake.str;";\n'
            'auto r = R"x(\nimport fake.raw;\n)x";\n'
            "int n = 1'000;\nimport real.one;\nexport import :q;\n"
        )
        self.assertEqual((unit.decl_primary, unit.decl_partition, unit.exported), ("a.b", "p", True))
        self.assertEqual([i.module for i in unit.imports], ["real.one", ":q"])

    def test_conditions_track_ifdef_else_and_unknown_expressions(self):
        unit = self.scan(
            "module m;\n#ifdef A\nimport a;\n#else\nimport not_a;\n#endif\n"
            "#if defined(B) && C\nimport bc;\n#endif\n#if 0\nimport never;\n#endif\n"
        )
        conds = {i.module: i.cond for i in unit.imports}
        self.assertEqual(conds["a"], (("A", True),))
        self.assertEqual(conds["not_a"], (("A", False),))
        self.assertEqual(conds["bc"][0][0], "?")
        self.assertEqual(conds["never"], (("#const", False),))


class GenerateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        files = {
            "a.cppm": "export module a;\nimport ext;\nexport import :p;\n",
            "a_p.cppm": "export module a:p;\nimport ext.core;\n",
            "a.cpp": "module a;\nimport ext.json;\n",
            "b.cppm": "export module b;\nimport a;\n#ifdef HARNESS\nimport c;\n#endif\n",
            "c.cppm": "export module c;\n",
            "main.cpp": "import b;\n#ifdef TEST_ONLY\nimport c;\n#endif\n",
        }
        for name, text in files.items():
            (self.root / name).write_text(text, encoding="utf-8")
        (self.root / "bazel").mkdir()
        (self.root / "bazel/module_deps.json").write_text(
            json.dumps(
                {
                    "externals": {"ext": "@ext", "ext.core": "@ext//:core", "ext.json": "@ext//:json"},
                    "local_macros": ["TEST_ONLY"],
                    "config_macros": {"HARNESS": "//bazel:harness"},
                }
            ),
            encoding="utf-8",
        )
        self.rules = {
            "a": dict(interface="a.cppm", module_name="a", partitions={"a_p.cppm": "a:p"}, srcs=["//:a.cpp"], deps=[]),
            "b": dict(interface="b.cppm", module_name="b"),
            "c": dict(interface="c.cppm", module_name="c"),
            "main": dict(kind="cc_module_binary", srcs=["//:main.cpp"]),
        }

    def tearDown(self):
        self.tmp.cleanup()

    def run_gen(self, rules=None):
        query = self.root / "query.jsonl"
        query.write_text("\n".join(_rule(n, **r) for n, r in (rules or self.rules).items()), encoding="utf-8")
        args = gen.argparse.Namespace(
            package_root=self.root,
            config=gen.DEFAULT_CONFIG,
            query_file=query,
            workspace=None,
            bazel=None,
            package="//",
            startup_arg=[],
            query_arg=[],
            regenerate_hint=None,
        )
        return gen.generate(args)

    def test_reexports_become_public_deps_of_a_sourceless_facade(self):
        config = json.loads((self.root / "bazel/module_deps.json").read_text(encoding="utf-8"))
        config["reexports"] = {"facade": [":a"]}
        (self.root / "bazel/module_deps.json").write_text(json.dumps(config), encoding="utf-8")
        self.rules["facade"] = dict(deps=["//:a"])
        _, result, targets, cfg = self.run_gen()
        self.assertEqual(result.deps["facade"], {None: {":a"}})
        self.assertFalse(any(":facade" in e for e in gen.check_wiring(targets, result, cfg)))
        config["reexports"] = {"facde": [":a"]}
        (self.root / "bazel/module_deps.json").write_text(json.dumps(config), encoding="utf-8")
        with self.assertRaisesRegex(gen.GenError, "facde"):
            self.run_gen()

    def test_build_keys_must_name_module_targets(self):
        _, _, targets, _ = self.run_gen()
        build = (
            'x = MODULE_DEPS.get("a", [])\n'
            'y = MODULE_IMPL_DEPS.get("mian", [])\n'
            'z = SRC_IMPORTS["main"]\n'
            'w = MODULE_DEPS.get("pre_" + n, [])\n'
        )
        self.assertEqual(
            gen.check_build_keys(build, "BUILD.bazel", targets),
            ['BUILD.bazel:2: MODULE_IMPL_DEPS key "mian" names no module target'],
        )

    def test_missing_entries_name_targets_absent_from_the_checked_in_file(self):
        text, result, _, _ = self.run_gen()
        self.assertEqual(gen.missing_entries(text, result), [])
        stale = text.replace('    "main": ', '    "old_main": ')
        self.assertEqual(gen.missing_entries(stale, result), ["main"])

    def test_interface_imports_are_public_and_source_imports_private(self):
        _, result, _, _ = self.run_gen()
        self.assertEqual(result.deps["a"], {None: {"@ext", "@ext//:core"}})
        self.assertEqual(result.impl_deps["a"], {None: {"@ext//:json"}})
        self.assertEqual(result.src_imports["a"], {None: {"a.cpp": ["a", "ext.json"]}})

    def test_config_macro_becomes_select_and_local_macro_follows_local_defines(self):
        text, result, _, _ = self.run_gen()
        self.assertEqual(result.deps["b"], {None: {":a"}, "//bazel:harness": {":c"}})
        self.assertIn('"//bazel:harness": [\n            ":c",\n        ],', text)
        self.assertEqual(result.src_imports["main"], {None: {"main.cpp": ["b"]}})
        self.rules["main"]["local_defines"] = ["TEST_ONLY=1"]
        _, result, _, _ = self.run_gen()
        self.assertEqual(result.src_imports["main"], {None: {"main.cpp": ["b", "c"]}})

    def test_unknown_module_fails(self):
        (self.root / "c.cppm").write_text("export module c;\nimport nowhere;\n", encoding="utf-8")
        with self.assertRaisesRegex(gen.GenError, "nowhere"):
            self.run_gen()

    def test_wiring_rejects_hand_written_and_missing_providers(self):
        self.rules["a"]["deps"] = ["@ext//:ext", "@ext//:core", "//:c", "@other//:lib"]
        self.rules["a"]["src_imports"] = {"a.cpp": ["a", "ext.json"]}
        self.rules["main"]["src_imports"] = {"main.cpp": ["b"]}
        _, result, targets, config = self.run_gen()
        errors = gen.check_wiring(targets, result, config)
        self.assertIn(":a: deps lists module providers by hand [':c']; use the generated values", errors)
        self.assertIn(":a: implementation_deps lacks generated module providers ['@ext//:json']", errors)
        self.assertFalse(any("@other" in e for e in errors))


class CacheTests(unittest.TestCase):
    """The query is reused while its inputs are unchanged; unit scans are reused per source content."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name, "pkg")
        (self.root / "bazel").mkdir(parents=True)
        (self.root / "BUILD.bazel").write_text("# build\n", encoding="utf-8")
        (self.root / "a.cppm").write_text("export module a;\n", encoding="utf-8")
        (self.root / "main.cpp").write_text("import a;\n", encoding="utf-8")
        self.queries = 0
        self.real_run_query = gen.run_query

        def fake_query(*_):
            self.queries += 1
            return [_rule("a", interface="a.cppm", module_name="a"), _rule("main", srcs=["//:main.cpp"])]

        gen.run_query = fake_query

    def tearDown(self):
        gen.run_query = self.real_run_query
        self.tmp.cleanup()

    def run_gen(self):
        args = gen.argparse.Namespace(
            package_root=self.root,
            config=gen.DEFAULT_CONFIG,
            output=gen.DEFAULT_OUTPUT,
            query_file=None,
            workspace=None,
            bazel="bazel",
            package="//",
            startup_arg=[],
            query_arg=[],
            regenerate_hint=None,
            cache_dir=Path(self.tmp.name, "cache"),
        )
        return gen.generate(args)[1]

    def test_query_reruns_only_when_build_inputs_or_file_names_change(self):
        self.run_gen()
        self.run_gen()
        self.assertEqual(self.queries, 1)
        (self.root / "bazel/module_deps.bzl").write_text("MODULE_DEPS = {}\n", encoding="utf-8")
        self.run_gen()
        self.assertEqual(self.queries, 1, "the generated output is not a query input")
        (self.root / "BUILD.bazel").write_text("# build 2\n", encoding="utf-8")
        self.run_gen()
        self.assertEqual(self.queries, 2)
        (self.root / "new.cpp").write_text("", encoding="utf-8")
        self.run_gen()
        self.assertEqual(self.queries, 3)

    def test_changed_import_line_is_rescanned_without_a_query(self):
        self.assertEqual(self.run_gen().src_imports["main"], {None: {"main.cpp": ["a"]}})
        (self.root / "main.cpp").write_text("", encoding="utf-8")
        self.assertEqual(self.run_gen().src_imports["main"], {None: {"main.cpp": []}})
        self.assertEqual(self.queries, 1)


if __name__ == "__main__":
    unittest.main()
