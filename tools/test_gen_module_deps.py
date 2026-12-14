import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

import gen_module_deps as gen


class _Select:
    """A configurable attribute: `base + select(branches) + ...` as a --noproto:flatten_selects selectorList."""

    def __init__(self, base, *selects):
        self.base = base
        self.selects = selects

    def attribute(self, name, value_key, convert):
        elements = []
        if self.base is not None:
            entry = {"label": "//conditions:default", value_key: convert(self.base)}
            elements.append({"entries": [entry], "hasDefaultValue": True})
        for branches in self.selects:
            entries = []
            for label, value in branches.items():
                entry = {"label": label}
                if value:
                    entry[value_key] = convert(value)
                entries.append(entry)
            elements.append({"entries": entries, "hasDefaultValue": "//conditions:default" in branches})
        return {
            "name": name,
            "type": "SELECTOR_LIST",
            "selectorList": {"elements": elements},
            "explicitlySpecified": True,
        }


def _src_entries(value):
    return [{"key": k, "value": v} for k, v in value.items()]


def _rule(name, kind="cc_module_library", *, pkg="", repo="", **attrs):
    prefix = f"{repo}//{pkg}:"
    attribute = []
    for key, value in attrs.items():
        if isinstance(value, _Select):
            value_key, convert = (
                ("stringListDictValue", _src_entries) if key == "src_imports" else ("stringListValue", list)
            )
            attribute.append(value.attribute(key, value_key, convert))
        elif key in ("interface", "module_name"):
            value = prefix + value if key == "interface" else value
            attribute.append({"name": key, "stringValue": value, "explicitlySpecified": True})
        elif key in ("partitions", "internal_partitions"):
            entries = [{"key": prefix + k, "value": v} for k, v in value.items()]
            attribute.append({"name": key, "labelKeyedStringDictValue": entries, "explicitlySpecified": True})
        elif key == "src_imports":
            entries = [{"key": k, "value": v} for k, v in value.items()]
            attribute.append({"name": key, "stringListDictValue": entries, "explicitlySpecified": True})
        else:
            attribute.append({"name": key, "stringListValue": value, "explicitlySpecified": True})
    return json.dumps({"type": "RULE", "rule": {"name": prefix + name, "ruleClass": kind, "attribute": attribute}})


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

    def test_attributed_imports_are_dependencies(self):
        unit = self.scan(
            "export module m [[deprecated]];\n"
            "import loia.core [[maybe_unused]];\n"
            "export import :p [[a]] [[b(1)]] ;\n"
            "import x.y : z [[c]];\n"
        )
        self.assertEqual(unit.declared, "m")
        self.assertEqual([i.module for i in unit.imports], ["loia.core", ":p", "x.y:z"])

    def test_malformed_import_declarations_fail_instead_of_dropping_the_edge(self):
        for text in (
            "import loia.core\n",
            "import loia.core extra;\n",
            "import a; import b;\n",
            "export import loia.core [[maybe_unused]\n;\n",
            "import :;\n",
        ):
            with self.subTest(text=text), self.assertRaisesRegex(gen.GenError, "malformed import declaration"):
                self.scan("module;\nexport module m;\n" + text)

    def test_import_as_an_ordinary_identifier_is_not_a_directive(self):
        unit = self.scan("module m;\nimporter x;\nimport::f();\nimport(x);\nauto v = import;\n")
        self.assertEqual(unit.imports, [])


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

    def wiring_errors(self, target):
        _, result, targets, config = self.run_gen()
        return [e for e in gen.check_wiring(targets, result, config) if e.startswith(f":{target}:")]

    def test_wiring_keeps_select_branches_apart(self):
        # b imports c only under HARNESS: the generated deps are [":a"] + select({harness: [":c"]}).
        self.rules["b"]["deps"] = _Select(["//:a"], {"//bazel:harness": ["//:c"], "//conditions:default": []})
        self.assertEqual(self.wiring_errors("b"), [])

        self.rules["b"]["deps"] = ["//:a", "//:c"]
        self.assertEqual(
            self.wiring_errors("b"),
            [
                ":b: deps lists :c unconditionally, but the generated values list it under select "
                "//bazel:harness; use the generated values",
                ":b: deps lacks generated module providers [':c'] under select //bazel:harness",
            ],
        )

        self.rules["b"]["deps"] = _Select(None, {"//bazel:harness": ["//:a", "//:c"], "//conditions:default": []})
        self.assertEqual(
            self.wiring_errors("b"),
            [
                ":b: deps lacks generated module providers [':a']",
                ":b: deps lists :a under select //bazel:harness, but the generated values list it "
                "unconditionally; use the generated values",
            ],
        )

        self.rules["b"]["deps"] = _Select(["//:a"], {"//bazel:other": ["//:c"], "//conditions:default": []})
        errors = self.wiring_errors("b")
        self.assertIn(":b: deps lacks generated module providers [':c'] under select //bazel:harness", errors)
        self.assertIn(
            ":b: deps lists :c under select //bazel:other, but the generated values list it under select "
            "//bazel:harness; use the generated values",
            errors,
        )

    def test_unconditional_playback_iface_on_audio_internal_iface_is_rejected(self):
        """Regression: comparing the union of all select() branches let this miswiring pass with 0 errors."""
        (self.root / "engraving_playback.cppm").write_text(
            "export module engrave.engraving.playback;\n", encoding="utf-8"
        )
        (self.root / "audio_internal.cppm").write_text(
            "export module engrave.audio.internal;\nimport ext;\n"
            "#ifdef HARNESS\nimport engrave.engraving.playback;\n#endif\n",
            encoding="utf-8",
        )
        self.rules["engraving_playback_iface"] = dict(
            interface="engraving_playback.cppm", module_name="engrave.engraving.playback"
        )
        audio = dict(interface="audio_internal.cppm", module_name="engrave.audio.internal")
        self.rules["engrave_audio_internal_iface"] = audio
        # BUILD: deps = MODULE_DEPS.get("engrave_audio_internal_iface", []) + [":engraving_playback_iface"]
        audio["deps"] = _Select(
            ["@ext//:ext", "//:engraving_playback_iface"],
            {"//bazel:harness": ["//:engraving_playback_iface"], "//conditions:default": []},
        )
        self.assertEqual(
            self.wiring_errors("engrave_audio_internal_iface"),
            [
                ":engrave_audio_internal_iface: deps lists :engraving_playback_iface unconditionally, but the "
                "generated values list it under select //bazel:harness; use the generated values"
            ],
        )
        audio["deps"] = _Select(
            ["@ext//:ext"], {"//bazel:harness": ["//:engraving_playback_iface"], "//conditions:default": []}
        )
        self.assertEqual(self.wiring_errors("engrave_audio_internal_iface"), [])

    def test_src_imports_select_is_compared_per_branch(self):
        (self.root / "main.cpp").write_text("import b;\n#ifdef HARNESS\nimport c;\n#endif\n", encoding="utf-8")
        branches = {"//bazel:harness": {"main.cpp": ["b", "c"]}, "//conditions:default": {"main.cpp": ["b"]}}
        self.rules["main"]["src_imports"] = _Select(None, branches)
        self.rules["main"]["implementation_deps"] = _Select(
            ["//:b"], {"//bazel:harness": ["//:c"], "//conditions:default": []}
        )
        self.assertEqual(self.wiring_errors("main"), [])
        branches["//bazel:harness"] = {"main.cpp": ["b"]}
        self.assertEqual(self.wiring_errors("main"), [":main: src_imports differs from SRC_IMPORTS['main']"])
        self.rules["main"]["src_imports"] = {"main.cpp": ["b", "c"]}
        self.assertEqual(self.wiring_errors("main"), [":main: src_imports differs from SRC_IMPORTS['main']"])


class QueryTests(unittest.TestCase):
    def test_select_branches_and_host_spelled_condition_labels(self):
        deps = _Select(
            ["@engrave//:a", "@loia//:loia"], {"@engrave//bazel:harness": ["@engrave//:c"], "//conditions:default": []}
        )
        srcs = _Select(["@engrave//:t.cpp"], {"@platforms//os:windows": ["@engrave//:w.cpp"]})
        rule = {
            "name": "@engrave//:t",
            "ruleClass": "cc_module_library",
            "attribute": [
                deps.attribute("deps", "stringListValue", list),
                srcs.attribute("srcs", "stringListValue", list),
            ],
        }
        targets = gen.parse_query([json.dumps({"type": "RULE", "rule": rule})], "@engrave//")
        self.assertEqual(targets["t"].deps, {None: {":a", "@loia//:loia"}, "//bazel:harness": {":c"}})
        self.assertEqual(targets["t"].srcs, ["t.cpp", "w.cpp"], "target facts take every branch")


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

    def test_generator_change_invalidates_cached_unit_scans(self):
        self.run_gen()
        scans = []
        real_scan = gen.scan_text
        real_digest = gen.generator_digest

        def counting_scan(text, rel):
            scans.append(rel)
            return real_scan(text, rel)

        gen.scan_text = counting_scan
        try:
            self.run_gen()
            self.assertEqual(scans, [], "unchanged sources and generator reuse the cached scans")
            gen.generator_digest = lambda: "edited scanner"
            self.run_gen()
            self.assertEqual(sorted(scans), ["a.cppm", "main.cpp"], "a scanner edit rescans every unit")
            self.assertEqual(self.queries, 2, "and reruns the query")
        finally:
            gen.scan_text = real_scan
            gen.generator_digest = real_digest

    def test_changed_import_line_is_rescanned_without_a_query(self):
        self.assertEqual(self.run_gen().src_imports["main"], {None: {"main.cpp": ["a"]}})
        (self.root / "main.cpp").write_text("", encoding="utf-8")
        self.assertEqual(self.run_gen().src_imports["main"], {None: {"main.cpp": []}})
        self.assertEqual(self.queries, 1)


class MultiPackageTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        files = {
            "engrave/base/core.cppm": "export module engrave.base.core;\nimport ext;\n",
            "engrave/base/util.cppm": "export module engrave.base.util;\nimport engrave.base.core;\nimport ext.core;\n",
            "engrave/base/extra.cppm": "export module engrave.base.extra;\n",
            "engrave/base/util.cpp": "module engrave.base.util;\nimport engrave.base.core;\n",
            "engrave/audio/iface.cppm": (
                "export module engrave.audio;\n"
                "import engrave.base.core;\n"
                "import engrave.audio.mix;\n"
                "#ifdef HARNESS\n"
                "import engrave.base.extra;\n"
                "#endif\n"
            ),
            "engrave/audio/mix.cppm": "export module engrave.audio.mix;\nimport engrave.base.util;\n",
            "engrave/audio/synth.cpp": "import engrave.audio;\nimport engrave.base.util;\n",
        }
        for rel, text in files.items():
            path = self.root / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        (self.root / "bazel").mkdir(parents=True, exist_ok=True)
        self.config_data = {
            "packages": ["engrave/base", "engrave/audio"],
            "externals": {"ext": "@ext", "ext.core": "@ext//:core"},
            "config_macros": {"HARNESS": "//bazel:harness"},
            "reexports": {
                "//engrave/audio:facade": ["//engrave/base:iface"],
                "//engrave/base:base_facade": [":iface"],
            },
        }
        self._write_config()
        # Deliberately reuse the short target name "iface" in both packages to verify per-package isolation.
        self.rules = [
            (
                "engrave/base",
                "iface",
                dict(interface="core.cppm", module_name="engrave.base.core", deps=["@ext//:ext"]),
            ),
            (
                "engrave/base",
                "util",
                dict(
                    interface="util.cppm",
                    module_name="engrave.base.util",
                    srcs=["//engrave/base:util.cpp"],
                    deps=["//engrave/base:iface", "@ext//:core"],
                    src_imports={"util.cpp": ["engrave.base.core", "engrave.base.util"]},
                ),
            ),
            ("engrave/base", "extra", dict(interface="extra.cppm", module_name="engrave.base.extra")),
            ("engrave/base", "base_facade", dict(deps=["//engrave/base:iface"])),
            (
                "engrave/audio",
                "mix",
                dict(
                    interface="mix.cppm",
                    module_name="engrave.audio.mix",
                    deps=["//engrave/base:util"],
                ),
            ),
            (
                "engrave/audio",
                "iface",
                dict(
                    interface="iface.cppm",
                    module_name="engrave.audio",
                    deps=_Select(
                        ["//engrave/audio:mix", "//engrave/base:iface"],
                        {"//bazel:harness": ["//engrave/base:extra"], "//conditions:default": []},
                    ),
                ),
            ),
            (
                "engrave/audio",
                "synth",
                dict(
                    kind="cc_module_binary",
                    srcs=["//engrave/audio:synth.cpp"],
                    implementation_deps=["//engrave/audio:iface", "//engrave/base:util"],
                    src_imports={"synth.cpp": ["engrave.audio", "engrave.base.util"]},
                ),
            ),
            ("engrave/audio", "facade", dict(deps=["//engrave/base:iface"])),
        ]

    def tearDown(self):
        self.tmp.cleanup()

    def _write_config(self):
        (self.root / "bazel/module_deps.json").write_text(json.dumps(self.config_data), encoding="utf-8")

    def _write_query(self, rules=None, *, repo=""):
        query = self.root / "query.jsonl"
        lines = [_rule(name, pkg=pkg, repo=repo, **attrs) for pkg, name, attrs in (rules or self.rules)]
        query.write_text("\n".join(lines), encoding="utf-8")
        return query

    def run_gen_packages(self, rules=None, *, package="//", repo=""):
        query = self._write_query(rules, repo=repo)
        args = gen.argparse.Namespace(
            package_root=self.root,
            config=gen.DEFAULT_CONFIG,
            output=gen.DEFAULT_OUTPUT,
            query_file=query,
            workspace=None,
            bazel=None,
            package=package,
            startup_arg=[],
            query_arg=[],
            regenerate_hint=None,
        )
        return gen.generate_packages(args)

    def test_cross_package_and_same_package_deps_and_reexports(self):
        generated, cfg = self.run_gen_packages()
        self.assertEqual(list(generated.keys()), ["engrave/base", "engrave/audio"])
        base = generated["engrave/base"]
        audio = generated["engrave/audio"]
        self.assertEqual(base.output_rel, "engrave/base/module_deps.bzl")
        self.assertEqual(audio.output_rel, "engrave/audio/module_deps.bzl")

        # Same-package deps shorten to :target; cross-package deps use //pkg:target.
        self.assertEqual(base.result.deps["iface"], {None: {"@ext"}})
        self.assertEqual(base.result.deps["util"], {None: {":iface", "@ext//:core"}})
        self.assertEqual(base.result.impl_deps["util"], {None: set()})
        self.assertEqual(
            base.result.src_imports["util"], {None: {"util.cpp": ["engrave.base.core", "engrave.base.util"]}}
        )
        self.assertEqual(base.result.deps["base_facade"], {None: {":iface"}})

        self.assertEqual(audio.result.deps["mix"], {None: {"//engrave/base:util"}})
        self.assertEqual(
            audio.result.deps["iface"],
            {None: {":mix", "//engrave/base:iface"}, "//bazel:harness": {"//engrave/base:extra"}},
        )
        self.assertEqual(audio.result.impl_deps["synth"], {None: {":iface", "//engrave/base:util"}})
        self.assertEqual(
            audio.result.src_imports["synth"], {None: {"synth.cpp": ["engrave.audio", "engrave.base.util"]}}
        )
        self.assertEqual(audio.result.deps["facade"], {None: {"//engrave/base:iface"}})

        # Rendered .bzl sorts same-package :target before cross-package //pkg:target before @ext.
        self.assertIn('    "iface": [\n        ":mix",\n        "//engrave/base:iface",\n    ] + select(', audio.text)

        targets_by_pkg = {pkg: out.targets for pkg, out in generated.items()}
        results_by_pkg = {pkg: out.result for pkg, out in generated.items()}
        self.assertEqual(gen.check_wiring_packages(targets_by_pkg, results_by_pkg, cfg), [])

    def test_host_repo_prefixed_multi_package_query(self):
        host_rules = [
            (
                "engrave/base",
                "iface",
                dict(interface="core.cppm", module_name="engrave.base.core", deps=["@ext//:ext"]),
            ),
            (
                "engrave/base",
                "util",
                dict(
                    interface="util.cppm",
                    module_name="engrave.base.util",
                    srcs=["@engrave//engrave/base:util.cpp"],
                    deps=["@engrave//engrave/base:iface", "@ext//:core"],
                    src_imports={"util.cpp": ["engrave.base.core", "engrave.base.util"]},
                ),
            ),
            ("engrave/base", "extra", dict(interface="extra.cppm", module_name="engrave.base.extra")),
            ("engrave/base", "base_facade", dict(deps=["@engrave//engrave/base:iface"])),
            (
                "engrave/audio",
                "mix",
                dict(interface="mix.cppm", module_name="engrave.audio.mix", deps=["@engrave//engrave/base:util"]),
            ),
            (
                "engrave/audio",
                "iface",
                dict(
                    interface="iface.cppm",
                    module_name="engrave.audio",
                    deps=_Select(
                        ["@engrave//engrave/audio:mix", "@engrave//engrave/base:iface"],
                        {"@engrave//bazel:harness": ["@engrave//engrave/base:extra"], "//conditions:default": []},
                    ),
                ),
            ),
            (
                "engrave/audio",
                "synth",
                dict(
                    kind="cc_module_binary",
                    srcs=["@engrave//engrave/audio:synth.cpp"],
                    implementation_deps=["@engrave//engrave/audio:iface", "@engrave//engrave/base:util"],
                    src_imports={"synth.cpp": ["engrave.audio", "engrave.base.util"]},
                ),
            ),
            ("engrave/audio", "facade", dict(deps=["@engrave//engrave/base:iface"])),
        ]
        generated, cfg = self.run_gen_packages(host_rules, package="@engrave//", repo="@engrave")
        targets_by_pkg = {pkg: out.targets for pkg, out in generated.items()}
        results_by_pkg = {pkg: out.result for pkg, out in generated.items()}
        self.assertEqual(gen.check_wiring_packages(targets_by_pkg, results_by_pkg, cfg), [])

    def test_wiring_rejects_hand_written_cross_package_provider(self):
        rules = list(self.rules)
        # Add //engrave/base:extra by hand to //engrave/audio:mix deps.
        rules[4] = (
            "engrave/audio",
            "mix",
            dict(
                interface="mix.cppm",
                module_name="engrave.audio.mix",
                deps=["//engrave/base:util", "//engrave/base:extra"],
            ),
        )
        generated, cfg = self.run_gen_packages(rules)
        targets_by_pkg = {pkg: out.targets for pkg, out in generated.items()}
        results_by_pkg = {pkg: out.result for pkg, out in generated.items()}
        errors = gen.check_wiring_packages(targets_by_pkg, results_by_pkg, cfg)
        self.assertEqual(
            errors,
            [
                "//engrave/audio:mix: deps lists module providers by hand ['//engrave/base:extra']; "
                "use the generated values"
            ],
        )

    def test_reexports_unknown_cross_package_target_fails(self):
        self.config_data["reexports"]["//engrave/audio:missing"] = ["//engrave/base:iface"]
        self._write_config()
        with self.assertRaisesRegex(gen.GenError, "//engrave/audio:missing"):
            self.run_gen_packages()

    def test_main_writes_and_checks_per_package_files_and_detects_staleness(self):
        query = self._write_query()
        (self.root / "engrave/base/BUILD.bazel").write_text('x = MODULE_DEPS.get("iface", [])\n', encoding="utf-8")
        (self.root / "engrave/audio/BUILD.bazel").write_text('y = MODULE_DEPS.get("synth", [])\n', encoding="utf-8")

        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            rc = gen.main(["--package-root", str(self.root), "--query-file", str(query)])
        self.assertEqual(rc, 0, stderr.getvalue())
        self.assertTrue((self.root / "engrave/base/module_deps.bzl").is_file())
        self.assertTrue((self.root / "engrave/audio/module_deps.bzl").is_file())
        self.assertFalse((self.root / "bazel/module_deps.bzl").exists())

        # Fresh --check passes.
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            rc = gen.main(["--package-root", str(self.root), "--query-file", str(query), "--check"])
        self.assertEqual(rc, 0, stderr.getvalue())

        # Corrupt one package's module_deps.bzl -> --check fails with diff and stale message.
        audio_bzl = self.root / "engrave/audio/module_deps.bzl"
        saved = audio_bzl.read_text(encoding="utf-8")
        audio_bzl.write_text(saved.replace('"//engrave/base:util"', '"//engrave/base:stale"'), encoding="utf-8")
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            rc = gen.main(["--package-root", str(self.root), "--query-file", str(query), "--check"])
        self.assertEqual(rc, 1)
        self.assertIn("engrave/audio/module_deps.bzl (checked in)", stdout.getvalue())
        self.assertIn("is stale; rerun without --check", stderr.getvalue())
        audio_bzl.write_text(saved, encoding="utf-8")

        # Typo in subpackage BUILD.bazel key -> --check reports exact subpackage BUILD path.
        (self.root / "engrave/audio/BUILD.bazel").write_text('y = MODULE_DEPS.get("snth", [])\n', encoding="utf-8")
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            rc = gen.main(["--package-root", str(self.root), "--query-file", str(query), "--check"])
        self.assertEqual(rc, 1)
        self.assertIn('engrave/audio/BUILD.bazel:1: MODULE_DEPS key "snth" names no module target', stderr.getvalue())

    def test_mixed_root_and_subpackage_layout(self):
        (self.root / "root.cppm").write_text(
            "export module engrave.root;\nimport engrave.base.core;\n", encoding="utf-8"
        )
        self.config_data = {
            "packages": ["", "engrave/base"],
            "externals": {"ext": "@ext"},
        }
        self._write_config()
        rules = [
            ("", "root_lib", dict(interface="root.cppm", module_name="engrave.root", deps=["//engrave/base:iface"])),
            (
                "engrave/base",
                "iface",
                dict(interface="core.cppm", module_name="engrave.base.core", deps=["@ext//:ext"]),
            ),
        ]
        generated, cfg = self.run_gen_packages(rules)
        self.assertEqual(generated[""].output_rel, "bazel/module_deps.bzl")
        self.assertEqual(generated["engrave/base"].output_rel, "engrave/base/module_deps.bzl")
        self.assertEqual(generated[""].result.deps["root_lib"], {None: {"//engrave/base:iface"}})
        self.assertEqual(
            gen.check_wiring_packages(
                {pkg: out.targets for pkg, out in generated.items()},
                {pkg: out.result for pkg, out in generated.items()},
                cfg,
            ),
            [],
        )

    def test_invalid_packages_config_rejected(self):
        for bad in ([], ["//engrave/base"], ["engrave:base"], ["../other"], ["a", "a"], [123]):
            with self.subTest(packages=bad):
                self.config_data["packages"] = bad
                self._write_config()
                with self.assertRaises(gen.GenError):
                    gen.load_config(self.root / "bazel/module_deps.json")

    def test_multi_package_cache_ignores_generated_outputs_and_queries_union(self):
        (self.root / "engrave/base/BUILD.bazel").write_text("# base\n", encoding="utf-8")
        (self.root / "engrave/audio/BUILD.bazel").write_text("# audio\n", encoding="utf-8")
        seen_scopes = []
        real_run_query = gen.run_query

        def fake_query(_bazel, _workspace, packages, _startup, _query_args):
            seen_scopes.append(packages)
            return [_rule(name, pkg=pkg, **attrs) for pkg, name, attrs in self.rules]

        gen.run_query = fake_query
        try:
            with tempfile.TemporaryDirectory() as cache_tmp:
                cache_dir = Path(cache_tmp)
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
                    cache_dir=cache_dir,
                )
                gen.generate_packages(args)
                self.assertEqual(seen_scopes, [["//engrave/base", "//engrave/audio"]])
                # Writing generated per-package module_deps.bzl files must not invalidate the query cache.
                (self.root / "engrave/base/module_deps.bzl").write_text("# generated\n", encoding="utf-8")
                (self.root / "engrave/audio/module_deps.bzl").write_text("# generated\n", encoding="utf-8")
                gen.generate_packages(args)
                self.assertEqual(len(seen_scopes), 1)
                # Editing a subpackage BUILD.bazel invalidates the query cache.
                (self.root / "engrave/audio/BUILD.bazel").write_text("# audio 2\n", encoding="utf-8")
                gen.generate_packages(args)
                self.assertEqual(len(seen_scopes), 2)
        finally:
            gen.run_query = real_run_query


if __name__ == "__main__":
    unittest.main()
