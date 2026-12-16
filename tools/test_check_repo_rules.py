"""Unit tests for tools/check_repo_rules.py."""

import tempfile
import unittest
from pathlib import Path

import check_repo_rules as rules

ENGINE_ROOT = Path(__file__).resolve().parents[1]

CLEAN_PUBLIC_ROOT = "export module engrave;\nexport import :fs_types;\nimport loia.core;\nexport import engrave.fs;\n"
CLEAN_PUBLIC_FS = "export module engrave.fs;\nimport loia.sys;\nimport loia.text;\n"


def write(root: Path, rel: str, text: str) -> Path:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


class EngineTree:
    """A throwaway engine tree that satisfies every rule until a test adds a violation."""

    def __init__(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        write(self.root, "engrave/api/modules/engrave.cppm", CLEAN_PUBLIC_ROOT)
        write(self.root, "engrave/api/modules/fs.cppm", CLEAN_PUBLIC_FS)
        write(self.root, "tests/integration/test_ok.py", "from engrave_testing import paths\n")
        write(self.root, "README.md", "[style](docs/style.md)\n")
        write(self.root, "docs/style.md", "# Style\n")
        write(self.root, "MODULE.bazel", 'bazel_dep(name = "loia", version = "0.21.0")\n')

    def __enter__(self) -> "EngineTree":
        return self

    def __exit__(self, *exc: object) -> None:
        self._tmp.cleanup()

    def audit(self, **kwargs: bool) -> list[str]:
        return rules.audit_repo(self.root, **kwargs)


class ErrorMessageTest(unittest.TestCase):
    def test_api_error_literals(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/api/modules/ops.cppm", "using NoteOps =\n    loia::Tuple<SetPitch>;")
            write(
                tree.root,
                "engrave/api/op.cpp",
                """
                invalid("SetPitch"); fail(code, "foo::bar"); rejected(format("tick {}", n));
                fail(code, "save_with_warnings"); // invalid("tick")
                log("tick"); invalid(format("use pitch", score::pitch()));
            """,
            )
            self.assertEqual(len([e for e in tree.audit() if "API error message" in e]), 4)


class LiveRepositoryTest(unittest.TestCase):
    def test_engine_checkout_is_clean(self) -> None:
        self.assertEqual(rules.audit_repo(ENGINE_ROOT), [])


class StripTest(unittest.TestCase):
    def test_comments_and_literals_are_blanked_with_line_numbers_kept(self) -> None:
        text = (
            "// virtual\n"
            "/* dynamic_cast\n typeid */ int a;\n"
            'const char *s = "class Foo (void)x std::vector";\n'
            'const char *r = R"x(class Bar;\n virtual)x";\n'
            "int n = 1'000'000; char c = '\"';\n"
            "int after;\n"
        )
        stripped = rules.strip_cpp_comments_and_strings(text)
        self.assertEqual(stripped.count("\n"), text.count("\n"))
        for word in ("virtual", "dynamic_cast", "typeid", "class", "(void)", "std::vector"):
            self.assertNotIn(word, stripped)
        self.assertIn("1'000'000", stripped)
        self.assertEqual(stripped.splitlines()[-1], "int after;")

    def test_directive_quotes_survive_only_after_include_or_import(self) -> None:
        text = '#include "a.h"\nimport "b.h";\nconst char *s = "c.h";\n'
        stripped = rules.strip_cpp_comments_for_directives(text)
        self.assertIn('"a.h"', stripped)
        self.assertIn('"b.h"', stripped)
        self.assertNotIn("c.h", stripped)


class OwnedSourceTest(unittest.TestCase):
    def test_owned_scope(self) -> None:
        self.assertTrue(rules.is_owned_source("engrave/score/dom/line.cpp"))
        self.assertTrue(rules.is_owned_source("engrave/base/global/modules/io.cppm"))
        self.assertTrue(rules.is_owned_source("engrave/api/api/audio.cpp"))
        self.assertFalse(rules.is_owned_source("engrave/io/mnx/thirdparty/music_theory/x.hpp"))
        self.assertTrue(rules.is_owned_source("engrave/tests/api_test.cpp"))
        self.assertTrue(rules.is_owned_source("engrave/tests/score/x_test.cpp"))
        self.assertTrue(rules.is_owned_source("engrave/score/test/x.cpp"))
        self.assertFalse(rules.is_owned_source("tools/x.cpp"))
        self.assertFalse(rules.is_owned_source("engrave/score/dom/notes.txt"))


class CppRulesTest(unittest.TestCase):
    def test_source_layout_boundary(self) -> None:
        with EngineTree() as tree:
            for path in ("io/mscx/write", "score/editing"):
                write(
                    tree.root,
                    f"engrave/{path}/bad.cpp",
                    "a.ldata(); b->mm_rest (); ensure_layout(); is_mm_rest(); // ldata()",
                )
            self.assertEqual(sum("computed layout read" in error for error in tree.audit()), 6)

    def test_clean_tree_passes(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/score/modules/good.cppm",
                "module;\n#include <loia/macros/try.h>\nexport module engrave.score.good;\nimport loia;\n"
                "enum struct Mode : unsigned char { A, B };\n"
                "template <class T, typename U>\nstruct Boxed { T t; U u; };\n"
                "inline auto pick() { return [&]<class T>(const T &v) { return v; }; }\n"
                "namespace mu::engraving { inline void use([[maybe_unused]] int x) { loia::ignore = x; } }\n"
                "// class Foo virtual dynamic_cast typeid (void)x std::vector import std;\n"
                'inline const char *note = "namespace { class X; std::string s; }";\n',
            )
            write(tree.root, "engrave/score/dom/good.cpp", "module engrave.score.good;\nnamespace { int helper; }\n")
            self.assertEqual(tree.audit(), [])

    def test_violations(self) -> None:
        cases = {
            "pragma_once.cppm": "module;\n#pragma once\nexport module x;\n",
            "pragma_once.ixx": "#pragma once\nexport module x;\n",
            "anon_ns.cppm": "export module x;\nnamespace {\nint hidden;\n}\n",
            "anon_ns.ccm": "export module x;\nnamespace{ int hidden; }\n",
            "import_std.cpp": "import std;\n",
            "import_std_compat.cppm": "export module x;\nimport std.compat;\n",
            "export_import_std.cppm": "export module x;\nexport import std;\n",
            "header_unit.cpp": "import <vector>;\n",
            "quoted_header_unit.cppm": 'export module x;\nexport import "dir/bar.h";\n',
            "dynamic_cast.cpp": "void f(A *p) { auto *q = dynamic_cast<B *>(p); }\n",
            "typeid.cpp": "void f() { auto &t = typeid(int); }\n",
            "std_vector.cpp": "std::vector<int> v;\n",
            "std_string_view.cppm": "export module x;\nvoid f(std::string_view s);\n",
            "std_unique_ptr.cpp": "std::unique_ptr<int> p;\n",
            "std_function.cpp": "std::function<void()> f;\n",
            "std_atomic.cpp": "std::atomic<int> a;\n",
            "std_pair.cpp": "std::pair<int, int> p;\n",
            "std_filesystem.cpp": "auto p = std::filesystem::path();\n",
            "void_cast.cpp": "void f(int x) { (void)x; }\n",
            "void_cast_call.cpp": "void f() { (void) g(); }\n",
            "void_cast_scope.cpp": "void f() { (void)::g(); }\n",
            "class_decl.cpp": "class Widget { public: int x; };\n",
            "class_after_template.cppm": "export module x;\ntemplate <class T>\nclass Holder {};\n",
            "enum_class.cpp": "enum class Mode : unsigned char { A, B };\n",
            "typedef_cpp.cpp": "typedef int MyInt;\n",
            "null_macro.cpp": "int *p = NULL;\n",
            "qt_type.cpp": "QString s;\n",
            "qt_real.cpp": "qreal x = 1.0;\n",
            "qt_abs.cpp": "auto y = qAbs(-1);\n",
            "qt_floor.cpp": "auto y = qFloor(1.5);\n",
            "qt_round.cpp": "auto y = qRound(1.5);\n",
            "qt_fuzzy.cpp": "bool eq = qFuzzyCompare(1.0, 1.0);\n",
            "legacy_uint.cpp": "uint n = 0;\n",
            "legacy_uchar.cpp": "uchar b = 0;\n",
            "legacy_ulong.cpp": "ulong n = 0;\n",
            "legacy_ushort.cpp": "ushort n = 0;\n",
            "muse_debug_assert.cpp": "void f() { MUSE_DEBUG_ASSERT(true); }\n",
            "muse_not_supported.cpp": "void f() { MUSE_NOT_SUPPORTED; }\n",
            "muse_define.h": "#define MUSE_CUSTOM_MACRO 1\n",
            "layout_call.cpp": "void f() { LAYOUT_CALL(); }\n",
            "ld_independent.cpp": "void f() { LD_INDEPENDENT; }\n",
            "ld_condition.cpp": "void f() { LD_CONDITION(true); }\n",
            "virtual.cpp": "struct Base { virtual ~Base(); };\n",
            "boost.cpp": "#include <boost/container/flat_map.hpp>\n",
            "boost_quoted.cpp": '#include "boost/optional.hpp"\n',
            "std_header_angle.cpp": "#include <vector>\n",
            "std_header_quoted.cpp": '#include "stdint.h"\n',
            "std_c_header.cppm": "module;\n#include <cstdint>\nexport module x;\n",
            "os_header_h.h": "#include <Windows.h>\n",
            "os_header_cppm.cppm": "module;\n#include <sys/stat.h>\nexport module x;\n",
        }
        for filename, content in cases.items():
            with self.subTest(filename=filename), EngineTree() as tree:
                write(tree.root, f"engrave/score/dom/{filename}", content)
                errors = tree.audit()
                self.assertEqual(len(errors), 1, errors)
                self.assertTrue(errors[0].startswith(f"engrave/score/dom/{filename}:"), errors)

    def test_retired_rollback_mechanisms(self) -> None:
        retired = (
            "can_use_edit_journal",
            "PitchJournal",
            "EditJournal",
            "prepare_rhythm_neutral_commit",
            "is_rhythm_neutral_style",
            "ScoreCheckpoint",
            "DomPoolSnapshotTraits",
            "CheckpointCopyTag",
            "CheckpointAccess",
            "ScopedCheckpointCopy",
            "is_checkpoint_copy_active",
            "clear_dom_links_for_rollback",
        )
        with EngineTree() as tree:
            for name in retired:
                write(tree.root, f"engrave/score/{name}.cpp", f"{name}();\n")
            errors = tree.audit()
            self.assertEqual(len(errors), len(retired), errors)
            self.assertTrue(all("retired rollback mechanism" in error for error in errors))

    def test_declaration_rules_include_tests_but_skip_thirdparty(self) -> None:
        bad = "class Widget { mutable int x; virtual void f(); };\nstd::vector<int> v;\nvoid g(int x) { (void)x; }\n"
        with EngineTree() as tree:
            write(tree.root, "engrave/io/mnx/thirdparty/lib/lib.hpp", bad)
            write(tree.root, "engrave/tests/api_test.cpp", bad)
            write(tree.root, "engrave/tests/score/x_test.cpp", bad)
            errors = tree.audit()
            self.assertEqual(len(errors), 4, errors)
            for path in ("engrave/tests/api_test.cpp", "engrave/tests/score/x_test.cpp"):
                self.assertTrue(any(e.startswith(path) and "class Widget" in e for e in errors))
                self.assertTrue(any(e.startswith(path) and "mutable" in e for e in errors))

    def test_engine_forbids_heap_new_but_allows_pool_placement_tests_and_cxxabi_shim(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/score/dom/item.cpp", "return mem ? ::new (mem) T(x) : new T(x);\n")
            write(tree.root, "engrave/render/layout.cpp", "auto p = ::new /* split */\n T[3];\n")
            write(tree.root, "engrave/io/import.cpp", "auto p = new Node;\n")
            write(tree.root, "engrave/api/api/ops.cpp", "auto p = new State;\n")
            write(tree.root, "engrave/base/util.cpp", "auto p = new int(1);\n")
            write(tree.root, "engrave/score/modules/factory.cppm", '::new (mem) T(src); // new T\n"new T";\n')
            write(
                tree.root, "engrave/base/runtime/cxxabi_shim.cpp", "void *operator new(usize n) { return alloc(n); }\n"
            )
            write(tree.root, "engrave/tests/fixture.cpp", "auto p = new T;\n")
            errors = tree.audit()
            expected = (
                "score/dom/item.cpp",
                "render/layout.cpp",
                "io/import.cpp",
                "api/api/ops.cpp",
                "base/util.cpp",
            )
            self.assertEqual(len(errors), len(expected), errors)
            for path in expected:
                self.assertTrue(any(f"engrave/{path}:1: forbidden raw new" in error for error in errors), errors)

    def test_engine_forbids_const_cast_except_c_boundaries(self) -> None:
        with EngineTree() as tree:
            code = "auto p = const_cast /* split */\n    <Widget *>(source);\n"
            write(tree.root, "engrave/render/score/layout.cpp", code)
            write(tree.root, "engrave/render/modules/view.cppm", 'const char *s = "const_cast"; // const_cast\n')
            write(tree.root, "engrave/score/dom/item.cpp", code)
            write(tree.root, "engrave/tests/nested/test_environment.cpp", code)
            write(tree.root, "engrave/io/zipcontainer.cpp", code)
            write(tree.root, "engrave/io/thirdparty/lib.cpp", code)
            write(tree.root, "engrave/base/global/serialization/internal/zipcontainer.cpp", code)
            write(tree.root, "engrave/tests/test_environment.cpp", code)
            errors = tree.audit()
            self.assertEqual(len(errors), 4, errors)
            for path in (
                "render/score/layout.cpp",
                "score/dom/item.cpp",
                "tests/nested/test_environment.cpp",
                "io/zipcontainer.cpp",
            ):
                self.assertIn(f"engrave/{path}:1: forbidden 'const_cast'", errors)

    def test_domain_property_writes(self) -> None:
        with EngineTree() as tree:
            paths = (
                "render/score/property.cpp",
                "score/normalization/reset.cpp",
                "score/editing/nested/mutationsession.cpp",
                "api/api/ops/notes.cpp",
            )
            for path in paths:
                write(
                    tree.root,
                    f"engrave/{path}",
                    "note.change_property(id, value);\nitem->set_property /* split */ (id, value);\n"
                    "reset_property\n(id);\nscore::mutate_property(item, id, value);\n",
                )
            errors = tree.audit()
            self.assertEqual(len(errors), 4 * len(paths), errors)
            for path in paths:
                for line, verb in ((1, "change"), (2, "set"), (3, "reset"), (5, "mutate")):
                    self.assertTrue(any(f"{path}:{line}: forbidden {verb}_property()" in e for e in errors), errors)

    def test_dynamic_property_boundaries_and_metadata(self) -> None:
        with EngineTree() as tree:
            for path in (
                "api/api/ops/property.cpp",
                "score/editing/authoredtarget.cpp",
                "score/editing/authoredcarry.cpp",
                "score/editing/mutationsession.cpp",
                "score/editing/reset.cpp",
                "score/dom/engravingobject.cpp",
                "io/mscx/read.cpp",
            ):
                write(tree.root, f"engrave/{path}", "obj.set_property(id, value); obj.reset_property(id);")
            write(
                tree.root,
                "engrave/render/score/layout.cpp",
                "item.get_property(id); item.set_property_flags(id, flags); /* set_property( */\n"
                'const char *s = "change_property("; // reset_property(id)\n',
            )
            self.assertEqual(tree.audit(), [])

    def test_render_score_boundary(self) -> None:
        with EngineTree() as tree:
            code = (
                "void layout(Score *s, engrave::score::MasterScore /* comment */ *const master);\n"
                "void visit([[maybe_unused]] MasterScore\n *, Score volatile *);\n"
                "void f() { ctx.mut_dom /* split */ ().score (); }\n"
                "void view(const Score *s, MasterScore const *m, const Score &r);\n"
                'const char *s = "mut_dom().score()"; // void ignored(Score *s);\n'
            )
            write(tree.root, "engrave/render/modules/view.cppm", code)
            write(tree.root, "engrave/score/dom/item.cpp", code)
            errors = tree.audit()
            self.assertEqual(sum("score pointer parameters" in error for error in errors), 4, errors)
            self.assertEqual(sum("mut_dom().score()" in error for error in errors), 1, errors)
            self.assertEqual(len(errors), 5, errors)

    def test_render_authored_dom_param_boundary(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/render/score/chordlayout.cpp",
                "void bad_pure(Dynamic *d, engrave::score::Hairpin *h, [[maybe_unused]] Lyrics *const l);\n"
                "void bad_catb(Measure *m, Note *n);\n"
                "void ok_const(const Dynamic *d, Hairpin const *h, const Lyrics *l, const Measure *m, const Note *n);\n"
                "void ok_control_flow() {\n"
                "    for (Dynamic *d : dynamics) {}\n"
                "    if (Hairpin *h = find_hairpin()) {}\n"
                "    while (Lyrics *l = next_lyrics()) {}\n"
                "    for (Measure *m : measures) {}\n"
                "    static_assert(loia::is_same_v<T, Dynamic *>);\n"
                "    auto sz = sizeof(Dynamic *) + alignof(Hairpin *);\n"
                "    using P = decltype((Lyrics *)nullptr);\n"
                "    auto *casted = (Dynamic *)raw;\n"
                "}\n"
                '// void ignored(Dynamic *d, Measure *m);\nconst char *s = "void f(Hairpin *h);";\n',
            )
            write(
                tree.root,
                "engrave/render/score/mmrestlayout.cpp",
                "void ok_catb_builder(Measure *m, Segment *seg, Chord *c, Note *n, Text *t, EngravingItem *e);\n"
                "void bad_pure_in_catb(Dynamic *d);\n",
            )
            write(
                tree.root,
                "engrave/score/dom/item.cpp",
                "void ok_in_score(Dynamic *d, Hairpin *h, Lyrics *l, Measure *m, Note *n);\n",
            )
            errors = tree.audit()
            self.assertEqual(sum("authored DOM type" in e for e in errors), 4, errors)
            self.assertEqual(sum("outside Category B layout-builder files" in e for e in errors), 2, errors)
            self.assertEqual(len(errors), 6, errors)
            self.assertIn(
                "engrave/render/score/chordlayout.cpp:1: render parameter must point to const Dynamic (authored DOM type)",
                errors,
            )
            self.assertIn(
                "engrave/render/score/chordlayout.cpp:2: render parameter must point to const Measure "
                "outside Category B layout-builder files",
                errors,
            )
            self.assertIn(
                "engrave/render/score/chordlayout.cpp:2: render parameter must point to const Note "
                "outside Category B layout-builder files",
                errors,
            )
            self.assertIn(
                "engrave/render/score/mmrestlayout.cpp:2: render parameter must point to const Dynamic "
                "(authored DOM type)",
                errors,
            )

    def test_score_dom_pool_const_stripping_banned(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/score/modules/bad_pool.cppm",
                "export module engrave.score.bad_pool;\n"
                "template <typename T>\n"
                "T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept;\n"
                "[[nodiscard]] inline\n"
                "EngravingObject *\n"
                "resolve_dom_object(\n"
                "    Score const *score, DomId id) noexcept;\n"
                "template Accidental *resolve_dom_leaf<Accidental>(const Score *, DomId) noexcept;\n"
                "struct DomPoolStore {\n"
                "    template <typename T>\n"
                "    T *get(DomHandle<T> h) const noexcept;\n"
                "    template <typename T>\n"
                "    [[nodiscard]] T *get_unchecked(DomHandle<T> h) const noexcept;\n"
                "    EngravingObject *get_object(DomId id) const noexcept;\n"
                "    EngravingObject *get_object_unchecked(DomId id) const noexcept;\n"
                "    template <typename T>\n"
                "    T *get_concrete(DomId id) const noexcept;\n"
                "};\n"
                "struct Score {\n"
                "    [[nodiscard]] inline\n"
                "    DomPoolStore *dom_pool() const noexcept;\n"
                "    inline DomPoolStore *layout_dom_pool() const noexcept;\n"
                "    inline LinkGroupPool *link_pool() const noexcept;\n"
                "    template <typename T>\n"
                "    T *resolve(DomHandle<T> h) const noexcept;\n"
                "    inline EngravingObject *resolve_object(DomId id) const noexcept;\n"
                "    Score *resolve_score_slot(DomId id) const noexcept;\n"
                "};\n"
                "Score *Score::resolve_score_slot(DomId id) const noexcept { return nullptr; }\n",
            )
            write(
                tree.root,
                "engrave/score/modules/good_pool.cppm",
                "export module engrave.score.good_pool;\n"
                "template <typename T>\n"
                "const T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept;\n"
                "template <typename T>\n"
                "T const *resolve_dom_leaf(const Score *score, DomId id) noexcept;\n"
                "template <typename T>\n"
                "T *resolve_dom_handle(Score *score, DomHandle<T> h) noexcept;\n"
                "template const Accidental *resolve_dom_leaf<Accidental>(const Score *, DomId) noexcept;\n"
                "struct DomPoolStore {\n"
                "    template <typename T>\n"
                "    const T *get(DomHandle<T> h) const noexcept;\n"
                "    template <typename T>\n"
                "    T *get(DomHandle<T> h) noexcept;\n"
                "    template <typename T>\n"
                "    const T *get_unchecked(DomHandle<T> h) const noexcept;\n"
                "    template <typename T>\n"
                "    T *get_unchecked(DomHandle<T> h) noexcept;\n"
                "    const EngravingObject *get_object(DomId id) const noexcept;\n"
                "    EngravingObject *get_object(DomId id) noexcept;\n"
                "};\n"
                "struct Score {\n"
                "    inline const DomPoolStore *dom_pool() const noexcept;\n"
                "    inline DomPoolStore *dom_pool() noexcept;\n"
                "    inline const DomPoolStore *layout_dom_pool() const noexcept;\n"
                "    inline const LinkGroupPool *link_pool() const noexcept;\n"
                "    inline LinkGroupPool *link_pool() noexcept;\n"
                "    template <typename T>\n"
                "    const T *resolve(DomHandle<T> h) const noexcept;\n"
                "    template <typename T>\n"
                "    T *resolve(DomHandle<T> h) noexcept;\n"
                "    const EngravingObject *resolve_object(DomId id) const noexcept;\n"
                "    EngravingObject *resolve_object(DomId id) noexcept;\n"
                "    const Score *resolve_score_slot(DomId id) const noexcept;\n"
                "    Score *resolve_score_slot(DomId id) noexcept;\n"
                "};\n"
                "struct OwnedPtr {\n"
                "    constexpr T *get() const noexcept { return ptr_; }\n"
                "};\n"
                "struct EngravingObject {\n"
                "    template <typename T>\n"
                "    T *resolve(DomHandle<T> h) const noexcept;\n"
                "};\n"
                "// T *resolve_dom_handle(const Score *s, DomHandle<T> h);\n",
            )
            errors = tree.audit()
            self.assertEqual(
                sum("resolve_dom_* taking const Score * must return a pointer to const" in e for e in errors),
                3,
                errors,
            )
            self.assertEqual(
                sum("const dom_pool()/link_pool() getter must return a pointer to const" in e for e in errors),
                3,
                errors,
            )
            self.assertEqual(
                sum("const DomPoolStore::get* lookup must return a pointer to const" in e for e in errors),
                5,
                errors,
            )
            self.assertEqual(
                sum("const Score::resolve* method must return a pointer to const" in e for e in errors),
                4,
                errors,
            )
            self.assertEqual(len(errors), 15, errors)
            self.assertTrue(all(e.startswith("engrave/score/modules/bad_pool.cppm:") for e in errors), errors)

    def test_mutable_member_and_lambda(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/score/field.cpp",
                "struct A { mutable /* field */\n int n; }; // mutable int ignored;\n"
                "auto fn = [x = 0]() mutable noexcept -> int { return ++x; };\n"
                'auto other = []() mutable {}; const char *s = "mutable int n;";\n',
            )
            errors = tree.audit()
            self.assertEqual(len(errors), 1, errors)
            self.assertIn("field.cpp:1: forbidden 'mutable' data member", errors[0])

    def test_anonymous_namespace_allowed_in_implementation_units(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/base/global/impl.cpp", "namespace {\nint local;\n}\n")
            self.assertEqual(tree.audit(), [])

    def test_os_headers_allowed_in_cpp_implementation_units_and_ignored_in_comments(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/base/global/platform.cpp",
                "module;\n#include <windows.h>\n#include <sys/stat.h>\nmodule engrave.base;\n",
            )
            write(
                tree.root,
                "engrave/base/global/safe.h",
                '// #include <vector>\n/* #include <windows.h> */\ninline const char *s = "#include <stdint.h>";\n',
            )
            self.assertEqual(tree.audit(), [])

    def test_retired_paths_rejected(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "bazel/pch/legacy.h", "")
            write(tree.root, "engrave/include/engrave.h", "")
            errors = tree.audit()
            self.assertEqual(len(errors), 2, errors)
            self.assertTrue(any("bazel/pch/" in e for e in errors), errors)
            self.assertTrue(any("engrave/include/engrave.h" in e for e in errors), errors)

    def test_virtual_rejected_in_engine_interfaces(self) -> None:
        with EngineTree() as tree:
            rel = "engrave/base/global/modules/io.cppm"
            write(tree.root, rel, "// virtual\nstruct Device { virtual ~Device(); virtual void open() = 0; };\n")
            errors = tree.audit()
            self.assertEqual(len(errors), 2, errors)
            for error in errors:
                self.assertTrue(error.startswith(f"{rel}:2:"), error)
                self.assertIn("forbidden 'virtual' keyword", error)


class AntiRegressionRulesTest(unittest.TestCase):
    def test_mnx_import_rejects_unchecked_lookups_and_panics(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/io/mnx/internal/import/mnximporter.cpp",
                "module engrave.io.mnx;\n"
                "void f(const Index &i) { auto m = i.measure_ids.at(id); }\n"
                'void g() { loia::panic("unmapped"); }\n'
                "void h(const Index &i) { auto e = i.event_of . at(&event); }\n",
            )
            write(
                tree.root,
                "engrave/io/mnx/model/mnx_model.cppm",
                "export module engrave.io.mnx.model;\ninline int f(const Map &m) { return m.at(1); }\n",
            )
            errors = tree.audit()
            self.assertEqual(
                errors,
                [
                    "engrave/io/mnx/internal/import/mnximporter.cpp:2: unchecked '.at()' on untrusted MNX input "
                    "(use a checked find_* lookup)",
                    "engrave/io/mnx/internal/import/mnximporter.cpp:4: unchecked '.at()' on untrusted MNX input "
                    "(use a checked find_* lookup)",
                    "engrave/io/mnx/internal/import/mnximporter.cpp:3: 'loia::panic' in MNX import "
                    "(report the failure from import_mnx instead)",
                    "engrave/io/mnx/model/mnx_model.cppm:2: unchecked '.at()' on untrusted MNX input "
                    "(use a checked find_* lookup)",
                ],
            )

    def test_mnx_rules_ignore_comments_strings_and_other_code(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/io/mnx/internal/import/ok.cpp",
                "// never call index.at(x) or loia::panic(...) here\n"
                'const char *m = "map.at(key) loia::panic(";\n'
                "auto *e = index.find_event(id); auto f = attach(x); auto g = format(y);\n",
            )
            write(
                tree.root,
                "engrave/io/mnx/internal/export/exporter.cpp",
                'void f() { loia::panic("x"); m.at(1); }\n',
            )
            write(tree.root, "engrave/score/dom/map.cpp", "int f(const Map &m) { return m.at(1); }\n")
            self.assertEqual(tree.audit(), [])

    def test_production_code_must_not_import_test_modules(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/api/api/a.cpp", "module engrave.api.internal;\nimport engrave.testing;\n")
            write(tree.root, "engrave/score/dom/b.cpp", "module x;\n  export import engrave.test_json;\n")
            write(tree.root, "engrave/tests/c.cpp", "import engrave.testing;\nimport engrave.test_core;\n")
            write(
                tree.root, "engrave/score/dom/d.cpp", "// import engrave.testing;\nimport engrave.testingfoo_ok_not;\n"
            )
            self.assertEqual(
                tree.audit(),
                [
                    "engrave/api/api/a.cpp:2: production code must not import test-only module 'engrave.testing'",
                    "engrave/score/dom/b.cpp:2: production code must not import test-only module 'engrave.test_json'",
                ],
            )

    def test_b470_literals_confined_to_write470table_and_public_codes(self) -> None:
        with EngineTree() as tree:
            write(
                tree.root,
                "engrave/io/mscx/write/write470table.cpp",
                'const char *ok = "B470_PAGE_LOCK_DROPPED";\n',
            )
            write(
                tree.root,
                "engrave/api/modules/export_warning.cppm",
                'export module engrave:export_warning;\nexport constexpr char k[] = "B470_PAGE_LOCK_DROPPED";\n',
            )
            write(
                tree.root,
                "engrave/io/mscx/write/write470plan.cpp",
                "// B470_COMMENT_OK is ignored in comments\n"
                'const char *bad = "B470_SHARED_PART_DROPPED";\n'
                'const char *raw_bad = R"(B470_INVALID_TIE)";\n',
            )
            write(tree.root, "engrave/tests/export470_test.cpp", 'const char *t = "B470_INVALID_TIE";\n')
            self.assertEqual(
                tree.audit(),
                [
                    "engrave/io/mscx/write/write470plan.cpp:2: forbidden 'B470_' diagnostic literal outside "
                    "write470table.cpp (route through engrave::score::write::feature_470)",
                    "engrave/io/mscx/write/write470plan.cpp:3: forbidden 'B470_' diagnostic literal outside "
                    "write470table.cpp (route through engrave::score::write::feature_470)",
                ],
            )


class PublicModuleTest(unittest.TestCase):
    def audit(self, name: str, text: str) -> list[str]:
        with EngineTree() as tree:
            write(tree.root, f"engrave/api/modules/{name}", text)
            return rules.audit_public_modules(tree.root / "engrave/api/modules", tree.root)

    def test_clean_public_units(self) -> None:
        self.assertEqual(self.audit("engrave.cppm", CLEAN_PUBLIC_ROOT), [])
        self.assertEqual(
            self.audit(
                "value.cppm",
                "export module engrave:value;\nimport :error;\nimport loia.containers.seq;\nimport loia.compare;\n"
                "import loia.mem;\n// import loia.json;\n",
            ),
            [],
        )

    def test_rejected_imports(self) -> None:
        for module in (
            "loia.json",
            "loia.json.meta",
            "loia.reflect",
            "loia.dyn",
            "loia",
            "loia.containers.hash",
            "engrave.base",
            "engrave.draw",
            "engrave.mpe",
            "engrave.audio",
            "engrave.score.dom",
            "engrave.render",
            "engrave.io.musicxml",
            "engrave.api.internal",
            "engrave.api.internal.audio",
            "engrave.unknown",
            "glaze",
        ):
            with self.subTest(module=module):
                errors = self.audit("query.cppm", f"export module engrave:query;\nexport import {module};\n")
                self.assertEqual(len(errors), 1, errors)
                self.assertIn(module, errors[0])

    def test_loia_sys_only_in_fs(self) -> None:
        self.assertEqual(self.audit("fs.cppm", CLEAN_PUBLIC_FS), [])
        errors = self.audit("audio.cppm", "export module engrave:audio;\nimport loia.sys;\n")
        self.assertEqual(len(errors), 1)
        self.assertIn("loia.sys", errors[0])

    def test_no_includes(self) -> None:
        for directive in ("#include <loia/macros/try.h>", '#include "engrave_api.h"', "#  include <cstdint>"):
            with self.subTest(directive=directive):
                errors = self.audit("error.cppm", f"module;\n{directive}\nexport module engrave:error;\n")
                self.assertEqual(len(errors), 1, errors)
                self.assertIn("#include", errors[0])

    def test_forbidden_tokens_in_public_modules(self) -> None:
        for token in (
            "engrave::base",
            "engrave::score",
            "engrave::render",
            "engrave::io",
            "engrave::runtime",
            "kors",
            "nlohmann",
            "glz::",
            "loia::JsonValue",
            "Qt",
            "QString",
            "std::",
        ):
            with self.subTest(token=token):
                errors = self.audit(
                    "leak.cppm",
                    f"export module engrave:leak;\n// {token} in comment is ok\n"
                    f'export const char *kDoc = "{token}";\n'
                    f"export struct Leak {{ {token}x field; }};\n"
                    if token.endswith("::")
                    else f"export module engrave:leak;\n// {token} in comment is ok\n"
                    f'export const char *kDoc = "{token}";\n'
                    f"export void f({token} *p);\n",
                )
                self.assertEqual(len(errors), 1, errors)
                self.assertIn("forbidden token", errors[0])

    def test_empty_public_modules_dir_rejected(self) -> None:
        with EngineTree() as tree:
            for unit in (tree.root / "engrave/api/modules").glob("*.cppm"):
                unit.unlink()
            errors = rules.audit_public_modules(tree.root / "engrave/api/modules", tree.root)
            self.assertEqual(len(errors), 1, errors)
            self.assertIn("no public module interfaces found", errors[0])


class BazelBoostTest(unittest.TestCase):
    def test_boost_dependencies_rejected(self) -> None:
        with EngineTree() as tree:
            module = write(tree.root, "MODULE.bazel", 'bazel_dep(name = "boost.container", version = "1.87")\n')
            build = write(tree.root, "BUILD.bazel", 'cc_library(name = "x", deps = ["@boost.container"])\n')
            errors = rules.audit_bazel_boost(tree.root, [module, build])
            self.assertEqual(len(errors), 2, errors)

    def test_loia_dependency_accepted(self) -> None:
        with EngineTree() as tree:
            module = write(tree.root, "MODULE.bazel", 'bazel_dep(name = "loia", version = "0.21.0")\n')
            self.assertEqual(rules.audit_bazel_boost(tree.root, [module]), [])


class PythonBoundaryTest(unittest.TestCase):
    def test_integration_boundaries(self) -> None:
        with EngineTree() as tree:
            integration = tree.root / "tests/integration"
            self.assertEqual(rules.audit_python_test_boundaries(integration, tree.root), [])
            write(tree.root, "tests/integration/__init__.py", "")
            write(
                tree.root,
                "tests/integration/test_bad.py",
                "import test_ok\nfrom test_other import helper\nfrom . import test_sibling\n",
            )
            errors = rules.audit_python_test_boundaries(integration, tree.root)
            self.assertEqual(len(errors), 4, errors)


class MarkdownTest(unittest.TestCase):
    def test_links(self) -> None:
        with EngineTree() as tree:
            doc = write(
                tree.root,
                "docs/guide.md",
                "[ok](style.md#naming) [up](../README.md) [web](https://example.com) [anchor](#x)\n"
                "```\n[fenced](missing.md)\n```\n`[inline](missing.md)`\n",
            )
            self.assertEqual(rules.audit_markdown_links(tree.root, [doc]), [])
            write(tree.root, "docs/guide.md", "[broken](missing.md)\n[outside](../../elsewhere.md)\n")
            errors = rules.audit_markdown_links(tree.root, [doc])
            self.assertEqual(len(errors), 2, errors)

    def test_broken_link_fails_repo_audit(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "README.md", "[gone](docs/gone.md)\n")
            self.assertEqual(len(tree.audit()), 1)

    def test_doc_source_paths(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "engrave/score/dom/line.cpp", "")
            write(tree.root, "tools/gen.py", "")
            doc = write(
                tree.root,
                "docs/guide.md",
                "See `engrave/score/dom/line.cpp`, `../tools/gen.py`, `engrave.score.dom`, `loia/macros/try.h`\n"
                "and `tools/*.py`, `a/b c.cpp`, `README.md`.\n"
                "```\n`engrave/fenced/missing.cpp`\n```\n",
            )
            errors = rules.audit_doc_source_paths(tree.root, [doc])
            self.assertEqual(errors, ["docs/guide.md:1: documented path 'loia/macros/try.h' does not exist"])

            write(tree.root, "docs/guide.md", "Moved: `engrave/score/dom/gone.cppm` and `bazel/deps.bzl`.\n")
            self.assertEqual(len(rules.audit_doc_source_paths(tree.root, [doc])), 2)

    def test_doc_source_paths_default_and_opt_in(self) -> None:
        with EngineTree() as tree:
            write(tree.root, "docs/style.md", "`engrave/score/dom/gone.cpp`\n")
            write(tree.root, "tests/data/README.md", "`engrave/score/dom/other.cpp`\n")
            # Top-level markdown and docs/*.md are checked by default; nested READMEs remain opt-in.
            self.assertEqual(
                tree.audit(),
                ["docs/style.md:1: documented path 'engrave/score/dom/gone.cpp' does not exist"],
            )
            self.assertEqual(len(tree.audit(doc_paths=True)), 2)


class MainTest(unittest.TestCase):
    def test_exit_codes(self) -> None:
        with EngineTree() as tree:
            self.assertEqual(rules.main(["--engine-root", str(tree.root)]), 0)
            write(tree.root, "engrave/score/dom/bad.cpp", "class Bad {};\n")
            self.assertEqual(rules.main(["--engine-root", str(tree.root)]), 1)


if __name__ == "__main__":
    unittest.main()
