#!/usr/bin/env python3
"""Enforce the mechanically checkable engine rules from AGENTS.md and docs/code-style-guide.md.

Owned engine code is `engrave/` minus `thirdparty/`. The class, mutable
member and const_cast rules also apply to tests. Comments and string literals
are blanked before matching C++ patterns.

    python tools/check_repo_rules.py               C++, public module, Python test, and link rules
    python tools/check_repo_rules.py --doc-paths   also require backticked source paths in docs to exist

Standard library only, so it runs before any environment is installed.
"""

from __future__ import annotations

import argparse
import ast
import os
import re
import subprocess
import sys
from collections.abc import Iterable
from pathlib import Path

ENGINE_ROOT = Path(__file__).resolve().parents[1]

OWNED_DIRS = ("engrave",)
TEST_DIR_NAMES = frozenset({"tests", "test"})
CPP_SOURCE_EXTENSIONS = frozenset(
    {".h", ".hh", ".hpp", ".hxx", ".inl", ".c", ".cc", ".cpp", ".cxx", ".m", ".mm", ".cppm", ".ixx", ".ccm"}
)
CPP_HEADER_EXTENSIONS = frozenset({".h", ".hh", ".hpp", ".hxx", ".inl"})
CPP_MODULE_INTERFACE_EXTENSIONS = frozenset({".cppm", ".ixx", ".ccm"})
CPP_INTERFACE_EXTENSIONS = CPP_HEADER_EXTENSIONS | CPP_MODULE_INTERFACE_EXTENSIONS

PUBLIC_MODULES_DIR = "engrave/api/modules"
PUBLIC_LOIA_IMPORTS = frozenset({"loia.core", "loia.text", "loia.mem", "loia.containers.seq", "loia.compare"})
# loia.sys carries the path and filesystem types engrave.fs re-exports; no other public unit needs it.
PUBLIC_LOIA_IMPORTS_BY_FILE = {"fs.cppm": frozenset({"loia.sys"})}
PUBLIC_FORBIDDEN_IMPORT_PREFIXES = (
    "loia.json",
    "loia.reflect",
    "loia.dyn",
    "engrave.base",
    "engrave.draw",
    "engrave.mpe",
    "engrave.audio",
    "engrave.score.",
    "engrave.render",
    "engrave.io.",
    "engrave.api.internal",
)

BANNED_STD_IDENTIFIERS = (
    "array",
    "atomic",
    "condition_variable",
    "deque",
    "expected",
    "filesystem",
    "format",
    "forward_list",
    "from_chars",
    "function",
    "jthread",
    "list",
    "map",
    "multimap",
    "multiset",
    "mutex",
    "optional",
    "pair",
    "recursive_mutex",
    "set",
    "shared_mutex",
    "shared_ptr",
    "span",
    "string",
    "string_view",
    "thread",
    "to_chars",
    "tuple",
    "u16string",
    "unique_ptr",
    "unordered_map",
    "unordered_set",
    "variant",
    "vector",
    "weak_ptr",
    "wstring",
)

# Single-source 4.70 disposition table: B470_ diagnostic code literals live in write470table.cpp
# (plus the public API constant declarations in export_warning.cppm, verified against the table in tests).
B470_LITERAL_ALLOWLIST = frozenset(
    {
        "engrave/io/mscx/write/write470table.cpp",
        "engrave/api/modules/export_warning.cppm",
    }
)

# MNX import reads untrusted documents: lookups go through ValidatedMnxIndex/ImportBindings
# checked finders (pointer/Optional results), never a throwing `.at()` or a `loia::panic`.
MNX_CHECKED_LOOKUP_DIRS = ("engrave/io/mnx/internal/import/", "engrave/io/mnx/model/")
MNX_NO_PANIC_DIRS = ("engrave/io/mnx/internal/import/",)
# Test-support modules retired from or confined to the test tree; production code never imports them.
_TEST_ONLY_IMPORT_RE = re.compile(
    r"^[ \t]*(?:export\s+)?import\s+(engrave\.test(?:ing|_\w+)\b[\w.:]*)\s*;", re.MULTILINE
)
_AT_CALL_RE = re.compile(r"\.\s*at\s*\(")
_PANIC_RE = re.compile(r"\bloia\s*::\s*panic\s*\(")

# Repo-relative paths in docs are checked only with these suffixes; other backticked text with
# a slash is usually a module name, a URL fragment, or a glob.
DOC_SOURCE_PATH_SUFFIXES = (".h", ".hpp", ".cpp", ".cppm", ".py", ".json", ".bzl", ".toml")

# C++ STL headers, <c*> C-wrapper headers, and banned C integer/limit headers
# (replaced by @loia headers in engine production code).
FORBIDDEN_STD_HEADERS = frozenset(
    {
        "algorithm",
        "any",
        "array",
        "assert.h",
        "atomic",
        "barrier",
        "bit",
        "bitset",
        "cassert",
        "ccomplex",
        "cctype",
        "cerrno",
        "cfenv",
        "cfloat",
        "charconv",
        "chrono",
        "cinttypes",
        "ciso646",
        "climits",
        "clocale",
        "cmath",
        "codecvt",
        "compare",
        "complex",
        "concepts",
        "condition_variable",
        "coroutine",
        "csetjmp",
        "csignal",
        "cstdalign",
        "cstdarg",
        "cstdbool",
        "cstddef",
        "cstdint",
        "cstdio",
        "cstdlib",
        "cstring",
        "ctgmath",
        "ctime",
        "cuchar",
        "cwchar",
        "cwctype",
        "deque",
        "errno.h",
        "exception",
        "execution",
        "expected",
        "filesystem",
        "flat_map",
        "flat_set",
        "float.h",
        "format",
        "forward_list",
        "fstream",
        "functional",
        "future",
        "generator",
        "hazard_pointer",
        "initializer_list",
        "inplace_vector",
        "inttypes.h",
        "iomanip",
        "ios",
        "iosfwd",
        "iostream",
        "istream",
        "iterator",
        "latch",
        "limits",
        "limits.h",
        "linalg",
        "list",
        "locale",
        "map",
        "math.h",
        "mdspan",
        "memory",
        "memory_resource",
        "mutex",
        "new",
        "numbers",
        "numeric",
        "optional",
        "ostream",
        "print",
        "queue",
        "random",
        "ranges",
        "ratio",
        "rcu",
        "regex",
        "scoped_allocator",
        "semaphore",
        "set",
        "shared_mutex",
        "source_location",
        "span",
        "spanstream",
        "sstream",
        "stack",
        "stacktrace",
        "stddef.h",
        "stdexcept",
        "stdfloat",
        "stdint.h",
        "stop_token",
        "streambuf",
        "string",
        "string.h",
        "string_view",
        "strstream",
        "syncstream",
        "system_error",
        "text_encoding",
        "thread",
        "tuple",
        "type_traits",
        "typeindex",
        "typeinfo",
        "unordered_map",
        "unordered_set",
        "utility",
        "valarray",
        "variant",
        "vector",
        "version",
    }
)

# OS/platform headers forbidden in production headers and module interfaces;
# compared case-insensitively so <Windows.h> and <windows.h> are both caught.
FORBIDDEN_HEADER_OS_HEADERS = frozenset(
    {
        "aclapi.h",
        "combaseapi.h",
        "direct.h",
        "dirent.h",
        "dlfcn.h",
        "fcntl.h",
        "io.h",
        "netdb.h",
        "objbase.h",
        "poll.h",
        "process.h",
        "pthread.h",
        "sddl.h",
        "shellapi.h",
        "shlobj.h",
        "spawn.h",
        "termios.h",
        "unistd.h",
        "winbase.h",
        "windows.h",
        "winnt.h",
        "winsock2.h",
        "ws2tcpip.h",
    }
)
FORBIDDEN_HEADER_OS_PREFIXES = ("sys/", "linux/", "netinet/", "arpa/")

# C-only shim headers allowed to use `typedef` for C compatibility.
C_TYPEDEF_ALLOWLIST = frozenset(
    {
        "engrave/audio/engine/internal/synthesizers/fluidsynth/fluid_defsfont_shim.h",
    }
)

_PUBLIC_FORBIDDEN_TOKENS_RE = re.compile(
    r"\bengrave::(?:base|score|render|io|runtime)\b|\bkors\b|\bnlohmann\b|\bglz::|\bloia::Json\w*\b|\bQt\b|\bQ[A-Z]\w*\b|\bstd::"
)
_VIRTUAL_RE = re.compile(r"\bvirtual\b")
_RTTI_RE = re.compile(r"\b(dynamic_cast|typeid)\b")
_MUT_DOM_SCORE_RE = re.compile(r"\bmut_dom\s*\(\s*\)\s*(?:\.|->)\s*score\s*\(")
_MUT_SCORE_PARAM_RE = re.compile(
    r"(?<=[(,])\s*(?:\[\[[^]]*\]\]\s*)*(?:(?:struct|volatile)\s+)*(?:::)?(?:\w+\s*::\s*)*(?:Master)?Score(?:\s+volatile)?\s*\*"
)
# Purely authored DOM types must never be passed as non-const pointers into render code.
_PURE_AUTHORED_DOM_TYPES = (
    "Accidental",
    "Ambitus",
    "Arpeggio",
    "Articulation",
    "BagpipeEmbellishment",
    "BarLine",
    "Bend",
    "Box",
    "BracketItem",
    "Breath",
    "BSymbol",
    "Capo",
    "ChordBracket",
    "ChordLine",
    "ChordRest",
    "Clef",
    "DeadSlapped",
    "DurationElement",
    "Dynamic",
    "Expression",
    "FBox",
    "Fermata",
    "FiguredBass",
    "FiguredBassItem",
    "Fingering",
    "FretDiagram",
    "FSymbol",
    "Glissando",
    "GradualTempoChange",
    "GuitarBend",
    "Hairpin",
    "HammerOnPullOff",
    "HarmonicMark",
    "Harmony",
    "HarpPedalDiagram",
    "HBox",
    "Image",
    "InstrumentChange",
    "Jump",
    "KeySig",
    "LaissezVib",
    "LayoutBreak",
    "LetRing",
    "Lyrics",
    "Marker",
    "MeasureBase",
    "MeasureRepeat",
    "MMRest",
    "MMRestRange",
    "NoteHead",
    "NoteLine",
    "Ornament",
    "Ottava",
    "PalmMute",
    "Part",
    "PartialLyricsLine",
    "PartialTie",
    "Pedal",
    "PickScrape",
    "PlayCountText",
    "PlayTechAnnotation",
    "Rasgueado",
    "RehearsalMark",
    "Rest",
    "SharedPart",
    "Slur",
    "SlurTie",
    "SoundFlag",
    "Spacer",
    "Staff",
    "StaffState",
    "StaffText",
    "StaffTypeChange",
    "StaveSharingLabel",
    "Sticking",
    "StringTunings",
    "Symbol",
    "Tapping",
    "TBox",
    "TempoText",
    "TextBase",
    "TextLine",
    "TextLineBase",
    "Tie",
    "TimeSig",
    "TimeTickAnchor",
    "TremoloBar",
    "TremoloSingleChord",
    "TremoloTwoChord",
    "Trill",
    "TripletFeel",
    "Tuplet",
    "VBox",
    "Vibrato",
    "Volta",
    "WhammyBar",
)
# Category B DOM types: non-const pointer params are confined to layout-builder / boundary files.
_RENDER_MUT_CATB_DOM_TYPES = (
    "Chord",
    "EngravingItem",
    "EngravingObject",
    "Measure",
    "Note",
    "Segment",
    "SLine",
    "Spanner",
    "Text",
)
_RENDER_MUT_CATB_PARAM_ALLOWLIST = frozenset(
    {
        "engrave/render/modules/rendering_api.cppm",
        "engrave/render/modules/rendering_system.cppm",
        "engrave/render/score/headerfooterlayout.cpp",
        "engrave/render/score/mmrestlayout.cpp",
        "engrave/render/score/scorerenderer.cpp",
        "engrave/render/score/stavesharinglayout.cpp",
    }
)
_RENDER_MUT_PURE_DOM_PARAM_RE = re.compile(
    r"(?<=[(,])\s*(?:\[\[[^]]*\]\]\s*)*(?:(?:struct|volatile)\s+)*(?:::)?(?:\w+\s*::\s*)*("
    + "|".join(sorted(_PURE_AUTHORED_DOM_TYPES, key=len, reverse=True))
    + r")(?:\s+volatile)?\s*\*"
)
_RENDER_MUT_CATB_DOM_PARAM_RE = re.compile(
    r"(?<=[(,])\s*(?:\[\[[^]]*\]\]\s*)*(?:(?:struct|volatile)\s+)*(?:::)?(?:\w+\s*::\s*)*("
    + "|".join(sorted(_RENDER_MUT_CATB_DOM_TYPES, key=len, reverse=True))
    + r")(?:\s+volatile)?\s*\*"
)
_NON_PARAM_PAREN_KEYWORDS_RE = re.compile(
    r"\b(?:if|for|while|switch|return|sizeof|alignof|decltype|static_assert|catch|typeid|requires)\s*$"
)
_OPERATOR_CALL_PREFIX_RE = re.compile(r"\boperator\s*[^A-Za-z0-9_\s]+\s*$")

# DOM pool / handle const-stripping bans in engrave/score/.
_DECL_BOUNDARY_RE = re.compile(
    r"(?:\A|[;{}]|(?<!:):(?!:)|(?<!-)>|(?<=\n)[ \t]*#[^\n]*\n|\A[ \t]*#[^\n]*\n)"
    r"(?:\s*(?:\[\[[^]]*\]\]|(?:export|extern|static|inline|constexpr|friend|template|struct|volatile)\b))*"
    r"\s*(?:::)?(?:\w+\s*::\s*)*$"
)
_NON_CONST_RET_TYPE_RE = re.compile(
    r"(?:\A|[;{}]|(?<!:):(?!:)|(?<!-)>|(?<=\n)[ \t]*#[^\n]*\n|\A[ \t]*#[^\n]*\n)"
    r"(?:\s*(?:\[\[[^]]*\]\]|(?:export|extern|static|inline|constexpr|friend|template|struct|volatile)\b))*"
    r"\s*(?:::)?(?:\w+\s*::\s*)*(?!const\b)[A-Za-z_]\w*(?:\s+volatile)?\s*$"
)
_CONST_SCORE_MUT_RESOLVE_RE = re.compile(
    r"\*(?:\s*(?:const|volatile)\b)*\s*"
    r"resolve_dom_(?:handle|object|score|master_score|leaf)\s*(?:<[^<>]*>)?\s*\(\s*"
    r"(?:\[\[[^]]*\]\]\s*)*(?:const\s+(?:volatile\s+)?(?:::)?(?:\w+\s*::\s*)*Score"
    r"|(?:::)?(?:\w+\s*::\s*)*Score\s+const(?:\s+volatile)?)\s*\*"
)
_CONST_MUT_POOL_GETTER_RE = re.compile(
    r"\b(?:DomPoolStore|LinkGroupPool)(?:\s+volatile)?\s*\*(?:\s*(?:const|volatile)\b)*\s*"
    r"(?:(?:::)?(?:\w+\s*::\s*)*)?(?:layout_)?(?:dom_pool|link_pool)\s*\(\s*\)\s*const\b"
)
_CONST_MUT_POOL_LOOKUP_RE = re.compile(
    r"\b(?:T|EngravingObject)(?:\s+volatile)?\s*\*(?:\s*(?:const|volatile)\b)*\s*"
    r"(?P<qual>(?:(?:::)?(?:\w+\s*::\s*)*)?DomPoolStore\s*::\s*)?"
    r"(?P<fn>get(?:_unchecked|_object|_object_unchecked|_concrete)?)\s*\([^)]*\)\s*const\b"
)
_CONST_MUT_SCORE_RESOLVE_RE = re.compile(
    r"\b(?:T|EngravingObject|Score)(?:\s+volatile)?\s*\*(?:\s*(?:const|volatile)\b)*\s*"
    r"(?P<qual>(?:(?:::)?(?:\w+\s*::\s*)*)?Score\s*::\s*)?"
    r"(?P<fn>resolve(?:_object|_score_slot)?)\s*\([^)]*\)\s*const\b"
)
_STRUCT_HEAD_RE = re.compile(r"\b(?:struct|class)\s+([A-Za-z_]\w*)\b[^{};]*$")
_CONST_CAST_ALLOWLIST = {
    "engrave/base/global/serialization/internal/zipcontainer.cpp",  # zlib input buffers
    "engrave/tests/test_environment.cpp",  # C argv
}
_DOMAIN_WRITE_DIRS = (
    "engrave/render/",
    "engrave/score/normalization/",
    "engrave/score/editing/",
    "engrave/api/api/ops/",
)
_PROPERTY_BOUNDARIES = {
    "engrave/api/api/ops/property.cpp",
    "engrave/score/editing/authoredtarget.cpp",
    "engrave/score/editing/authoredcarry.cpp",
    "engrave/score/editing/mutationsession.cpp",
    "engrave/score/editing/reset.cpp",
}
_PROPERTY_WRITE_RE = re.compile(r"\b((?:change|set|reset|mutate)_property)\s*\(")
# Pool constructors receive their placement address as mem.
_RAW_NEW_RE = re.compile(r"\bnew\b(?!\s*\(\s*mem\s*\)\s*\w)")
_RAW_NEW_ALLOWLIST = frozenset({"engrave/base/runtime/cxxabi_shim.cpp"})
_CONST_CAST_RE = re.compile(r"\bconst_cast\b")
# Lambda specifiers can be followed by a body, trailing return type, or more specifiers.
_MUTABLE_MEMBER_RE = re.compile(r"\bmutable\b(?!\s*(?:\{|->|\[\[|(?:noexcept|constexpr|consteval|requires)\b))")
_ENUM_CLASS_RE = re.compile(r"\benum\s+class\b")
_CLASS_DECL_RE = re.compile(r"(?<!\benum\s)\bclass\s+[A-Za-z_]\w*\b")
_TYPEDEF_RE = re.compile(r"\btypedef\b")
_NULL_MACRO_RE = re.compile(r"\bNULL\b")
_QT_LEGACY_RE = re.compile(r"\b(?:Q[A-Z][a-z]\w*|qreal|qAbs|qFloor|qRound|qFuzzy\w*)\b")
_LEGACY_UINT_RE = re.compile(r"\b(?:uint|uchar|ulong|ushort)\b")
_MUSE_MACRO_RE = re.compile(
    r"\bMUSE_(?:DEBUG_ASSERT|DETAIL_DEBUG_ASSERT|ASSERT_DIAGNOSTIC(?:_IMPL)?|NOT_SUPPORTED|NOT_IMPLEMENTED|SLAB_POOL_ASAN|APP_\w+)\b"
    r"|^[ \t]*#\s*define\s+MUSE_\w+\b",
    re.MULTILINE,
)
_DEAD_LAYOUT_MACRO_RE = re.compile(r"\b(?:LAYOUT_CALL\w*|LD_INDEPENDENT|LD_CONDITION)\b")
_VOID_CAST_RE = re.compile(r"\(\s*void\s*\)\s*(?:[A-Za-z_(&*!~+-]|::)")
_RETIRED_UNDO_RE = re.compile(
    r"\b(?:can_use_edit_journal|PitchJournal|EditJournal|prepare_rhythm_neutral_commit|is_rhythm_neutral_style|"
    r"ScoreCheckpoint|UndoBackend|DomPoolSnapshot|PoolSnapshot|try_journal|require_checkpoint|"
    r"DomPoolSnapshotTraits|CheckpointCopyTag|CheckpointAccess|ScopedCheckpointCopy|"
    r"is_checkpoint_copy_active|clear_dom_links_for_rollback)\b"
)
_BANNED_STD_RE = re.compile(r"\bstd::(" + "|".join(BANNED_STD_IDENTIFIERS) + r")\b")
_BANNED_MODULE_IMPORT_RE = re.compile(
    r'^[ \t]*(?:export\s+)?import\s+(?:std(?:\.compat)?\s*;|<[^>]+>\s*;|"[^"]+"\s*;)',
    re.MULTILINE,
)
_IMPORT_RE = re.compile(r"^\s*(?:export\s+)?import\s+([^;\s][^;]*?)\s*;", re.MULTILINE)
_EXPORT_MODULE_RE = re.compile(r"^\s*export\s+module\s+([A-Za-z_][\w.]*)\s*;", re.MULTILINE)
_INCLUDE_RE = re.compile(r"^[ \t]*#\s*include\b.*$", re.MULTILINE)
_INCLUDE_TARGET_RE = re.compile(r'^[ \t]*#\s*include\s*(?:<([^>]+)>|"([^"]+)")', re.MULTILINE)
_BOOST_INCLUDE_RE = re.compile(r'^[ \t]*#\s*include\s*[<"]boost/', re.MULTILINE)
_BOOST_BAZEL_RE = re.compile(r'bazel_dep\s*\(\s*name\s*=\s*"boost|"@boost[./"]')
_ANON_NAMESPACE_RE = re.compile(r"\bnamespace\s*\{")
_QUOTED_DIRECTIVE_HINT_RE = re.compile(r'(?:include|import)\s*"')
_DIRECTIVE_QUOTED_PREFIX_RE = re.compile(r"^\s*(?:#\s*include|(?:export\s+)?import)\s+$")
# Comments and literals in one left-to-right scan. A quote after an identifier character is a
# digit separator (1'000'000), not a character literal; unterminated literals stop at the line end.
_CPP_TOKEN_RE = re.compile(
    r"(?=[/\"'uULR])"  # every token starts with one of these; fail fast elsewhere
    r"(?:(?P<comment>//[^\n]*|/\*.*?(?:\*/|\Z))"
    r'|(?P<raw>(?<!\w)(?:u8|u|U|L)?R"(?P<delim>[^()\\\s"]{0,16})\(.*?\)(?P=delim)")'
    r'|(?P<string>(?:(?<!\w)(?:u8|u|U|L))?"(?:[^"\\\n]|\\.)*"?)'
    r"|(?P<char>(?:(?<!\w)(?:u8|u|U|L)|(?<!\w))'(?:[^'\\\n]|\\.)*'?))",
    re.DOTALL,
)
_PRAGMA_ONCE_RE = re.compile(r"^[ \t]*#\s*pragma\s+once\b", re.MULTILINE)
# A template head, or a template lambda's parameter list (`[&]<class T>(...)`).
_TEMPLATE_HEAD_RE = re.compile(r"\btemplate\s*<|\]\s*<(?=\s*(?:class|typename)\b)")
_MD_LINK_RE = re.compile(r"(?<!!)\[[^\]]+\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
_MD_INLINE_CODE_RE = re.compile(r"`([^`]*)`")
_DOC_PATH_RE = re.compile(r"^[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)+$")


def _blank(text: str) -> str:
    return "\n".join(" " * len(part) for part in text.split("\n"))


def strip_cpp_comments_and_strings(text: str, *, preserve_directive_quotes: bool = False) -> str:
    """Replace C++ comments and string/char literals with spaces while preserving line numbers.

    With preserve_directive_quotes, a quoted header name directly after `#include` or
    `[export] import` is kept so directive scans still see quoted includes and header units.
    """

    def replace(match: re.Match[str]) -> str:
        if (
            preserve_directive_quotes
            and match.lastgroup == "string"
            and "\n" not in match.group(0)
            and _DIRECTIVE_QUOTED_PREFIX_RE.match(text[text.rfind("\n", 0, match.start()) + 1 : match.start()])
        ):
            return match.group(0)
        return _blank(match.group(0))

    return _CPP_TOKEN_RE.sub(replace, text)


def strip_cpp_comments_for_directives(text: str) -> str:
    """Strip comments and strings but keep quoted header names after #include/import."""
    return strip_cpp_comments_and_strings(text, preserve_directive_quotes=True)


def _blank_template_param_lists(stripped: str) -> str:
    """Blank template parameter lists (keeping newlines) so `template <class T>` is not a class."""
    chars = list(stripped)
    pos = 0
    n = len(chars)
    while True:
        match = _TEMPLATE_HEAD_RE.search(stripped, pos)
        if not match:
            break
        i = match.end()
        depth = 1
        while i < n and depth > 0:
            c = stripped[i]
            if c == "<":
                depth += 1
            elif c == ">":
                depth -= 1
            if chars[i] != "\n":
                chars[i] = " "
            i += 1
        pos = i
    return "".join(chars)


def _line_number(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def _rel(path: Path, root: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def is_owned_source(rel_path: str) -> bool:
    """True for C++ under engrave/ outside thirdparty/ directories."""
    parts = rel_path.split("/")
    if len(parts) < 2 or parts[0] not in OWNED_DIRS:
        return False
    if "thirdparty" in parts[:-1]:
        return False
    return Path(rel_path).suffix.lower() in CPP_SOURCE_EXTENSIONS


# Untracked trees skipped by the filesystem fallback (build outputs, envs, scratch).
_UNTRACKED_SKIP_DIRS = frozenset({".git", ".pixi", ".worktrees", "build", "notes", "node_modules", "__pycache__"})


def repo_files(repo_root: Path) -> list[str]:
    """Repo-relative POSIX paths: tracked and untracked non-ignored files in a git checkout, else filesystem walk."""
    if (repo_root / ".git").exists():
        try:
            result = subprocess.run(
                ["git", "-C", str(repo_root), "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                capture_output=True,
                check=True,
            )
        except (OSError, subprocess.CalledProcessError):
            pass
        else:
            files = {f for f in result.stdout.decode("utf-8").split("\0") if f}
            return sorted(f for f in files if (repo_root / f).is_file())
    found: list[str] = []
    for directory, dirnames, filenames in os.walk(repo_root):
        dirnames[:] = [d for d in dirnames if d not in _UNTRACKED_SKIP_DIRS and not d.startswith("bazel-")]
        found.extend(_rel(Path(directory, name), repo_root) for name in filenames)
    return sorted(found)


def owned_sources(repo_root: Path, files: Iterable[str]) -> list[Path]:
    return [repo_root / rel for rel in files if is_owned_source(rel)]


def _at(rel: str, text: str, match: re.Match[str], message: str) -> str:
    return f"{rel}:{_line_number(text, match.start())}: {message}"


def _matches(regex: re.Pattern[str], text: str, needle: str) -> Iterable[re.Match[str]]:
    """regex.finditer(text), skipped when the literal needle every match contains is absent."""
    return regex.finditer(text) if needle in text else ()


def _is_function_param(stripped: str, match_start: int) -> bool:
    """True when a match right after `(` or `,` sits in a function/lambda parameter list."""
    paren_depth = 0
    angle_depth = 0
    i = match_start - 1
    while i >= 0:
        c = stripped[i]
        if c == ")":
            paren_depth += 1
        elif c == "(":
            if paren_depth == 0:
                prefix = stripped[max(0, i - 64) : i]
                if _NON_PARAM_PAREN_KEYWORDS_RE.search(prefix):
                    return False
                prev = prefix.rstrip()
                if not prev:
                    return False
                if prev[-1] in "=(,;?:{!&|^+-*/%~" and not _OPERATOR_CALL_PREFIX_RE.search(prefix):
                    return False
                return True
            paren_depth -= 1
        elif paren_depth == 0:
            if c == ">":
                if not (i > 0 and stripped[i - 1] == "-"):
                    angle_depth += 1
            elif c == "<":
                is_op = (i > 0 and stripped[i - 1] == "<") or (i + 1 < len(stripped) and stripped[i + 1] in "<=")
                if not is_op:
                    if angle_depth == 0:
                        return False
                    angle_depth -= 1
            elif c in "{};":
                return False
        i -= 1
    return False


def _decl_window(stripped: str, pos: int) -> str:
    """Slice ending at `pos`; prepend a sentinel when not at offset 0 so \\A only matches file start."""
    if pos <= 256:
        return stripped[:pos]
    nl = stripped.rfind("\n", 0, pos - 256)
    return stripped[:pos] if nl < 0 else "@" + stripped[nl:pos]


def _has_non_const_decl_prefix(stripped: str, pos: int) -> bool:
    return _DECL_BOUNDARY_RE.search(_decl_window(stripped, pos)) is not None


def _has_non_const_ret_prefix(stripped: str, pos: int) -> bool:
    return _NON_CONST_RET_TYPE_RE.search(_decl_window(stripped, pos)) is not None


def _enclosing_struct_name(stripped: str, pos: int) -> str | None:
    """Return the innermost enclosing struct/class name at `pos`, or None at namespace/file scope."""
    depth = 0
    i = pos - 1
    while i >= 0:
        c = stripped[i]
        if c == "}":
            depth += 1
        elif c == "{":
            if depth > 0:
                depth -= 1
            else:
                chunk_start = max(stripped.rfind(";", 0, i), stripped.rfind("{", 0, i), stripped.rfind("}", 0, i)) + 1
                header = stripped[chunk_start:i]
                match = _STRUCT_HEAD_RE.search(header)
                if match:
                    return match.group(1)
                if re.search(r"\bnamespace\b", header):
                    return None
        i -= 1
    return None


def audit_error_literals(rel: str, text: str, stripped: str, operations: set[str]) -> list[str]:
    errors = []
    for call in re.finditer(r"\b(?:invalid|rejected|fail)\s*\(", stripped):
        depth = 1
        end = call.end()
        while depth and end < len(stripped):
            depth += (stripped[end] == "(") - (stripped[end] == ")")
            end += 1
        for literal in _CPP_TOKEN_RE.finditer(text, call.end(), end):
            if literal.lastgroup not in ("string", "raw"):
                continue
            value = literal.group()
            if re.search(r"::|_with_|tick", value, re.I) or operations.intersection(re.findall(r"\w+", value)):
                errors.append(_at(rel, text, literal, "internal name or time unit in API error message"))
    return errors


def audit_cpp_sources(repo_root: Path, sources: Iterable[Path]) -> list[str]:
    """Check owned engine C++ for language, module, and container rules."""
    errors: list[str] = []
    ops = repo_root / "engrave/api/modules/ops.cppm"
    operations = {"WritePhrase", "SetAudioMix"}
    if ops.exists():
        for group in re.findall(r"using\s+\w+Ops\s*=\s*loia::Tuple<([^>]+)>", ops.read_text(encoding="utf-8")):
            operations.update(re.findall(r"\w+", group))
    for source in sources:
        rel = _rel(source, repo_root)
        text = source.read_text(encoding="utf-8")
        stripped = strip_cpp_comments_and_strings(text)

        for match in _RETIRED_UNDO_RE.finditer(text):
            errors.append(_at(rel, text, match, f"retired rollback mechanism '{match.group(0)}'"))

        if "class" in stripped:
            no_templates = _blank_template_param_lists(stripped)
            for match in _ENUM_CLASS_RE.finditer(no_templates):
                errors.append(_at(rel, no_templates, match, "use 'enum struct' instead of 'enum class'"))
            for match in _CLASS_DECL_RE.finditer(no_templates):
                errors.append(_at(rel, no_templates, match, f"use 'struct' instead of '{match.group(0)}'"))

        for match in _matches(_MUTABLE_MEMBER_RE, stripped, "mutable"):
            errors.append(_at(rel, stripped, match, "forbidden 'mutable' data member"))

        if rel.startswith(_DOMAIN_WRITE_DIRS) and rel not in _PROPERTY_BOUNDARIES:
            for match in _matches(_PROPERTY_WRITE_RE, stripped, "_property"):
                errors.append(_at(rel, stripped, match, f"forbidden {match[1]}() in domain code, use a typed mutator"))

        if rel.startswith("engrave/render/"):
            for match in _matches(_MUT_DOM_SCORE_RE, stripped, "mut_dom"):
                errors.append(_at(rel, stripped, match, "forbidden mut_dom().score() in render code"))
            for match in _matches(_MUT_SCORE_PARAM_RE, stripped, "Score"):
                errors.append(
                    _at(
                        rel, stripped, match, "render score pointer parameters must point to const Score or MasterScore"
                    )
                )
            for match in _RENDER_MUT_PURE_DOM_PARAM_RE.finditer(stripped):
                if _is_function_param(stripped, match.start()):
                    errors.append(
                        f"{rel}:{_line_number(stripped, match.start(1))}: "
                        f"render parameter must point to const {match.group(1)} (authored DOM type)"
                    )
            if rel not in _RENDER_MUT_CATB_PARAM_ALLOWLIST:
                for match in _RENDER_MUT_CATB_DOM_PARAM_RE.finditer(stripped):
                    if _is_function_param(stripped, match.start()):
                        errors.append(
                            f"{rel}:{_line_number(stripped, match.start(1))}: "
                            f"render parameter must point to const {match.group(1)} "
                            "outside Category B layout-builder files"
                        )

        if rel not in _CONST_CAST_ALLOWLIST:
            for match in _matches(_CONST_CAST_RE, stripped, "const_cast"):
                errors.append(_at(rel, stripped, match, "forbidden 'const_cast'"))

        # Tests share the declaration rules but can use test-only facilities.
        if TEST_DIR_NAMES.intersection(rel.split("/")[:-1]):
            continue

        if rel not in _RAW_NEW_ALLOWLIST:
            for match in _matches(_RAW_NEW_RE, stripped, "new"):
                errors.append(_at(rel, stripped, match, "forbidden raw new, use a DOM pool or loia::Box"))

        suffix = source.suffix.lower()
        if suffix != ".c" and rel not in C_TYPEDEF_ALLOWLIST:
            for match in _matches(_TYPEDEF_RE, stripped, "typedef"):
                errors.append(_at(rel, stripped, match, "use 'using' alias instead of 'typedef'"))

        for match in _matches(_NULL_MACRO_RE, stripped, "NULL"):
            errors.append(_at(rel, stripped, match, "use 'nullptr' instead of 'NULL'"))

        if "Q" in stripped or "q" in stripped:
            for match in _QT_LEGACY_RE.finditer(stripped):
                errors.append(_at(rel, stripped, match, f"forbidden Qt legacy identifier '{match.group(0)}'"))

        if suffix != ".c" and rel not in C_TYPEDEF_ALLOWLIST:
            for match in _LEGACY_UINT_RE.finditer(stripped):
                errors.append(
                    _at(
                        rel,
                        stripped,
                        match,
                        f"forbidden legacy primitive alias '{match.group(0)}' (use loia::u8/u16/u32/u64)",
                    )
                )

        if "MUSE_" in stripped:
            for match in _MUSE_MACRO_RE.finditer(stripped):
                errors.append(
                    _at(rel, stripped, match, f"forbidden legacy macro '{match.group(0).strip()}' (use ENGRAVE_*)")
                )

        if "LAYOUT_CALL" in stripped or "LD_" in stripped:
            for match in _DEAD_LAYOUT_MACRO_RE.finditer(stripped):
                errors.append(_at(rel, stripped, match, f"forbidden dead layout macro '{match.group(0)}'"))

        if rel.startswith("engrave/api/"):
            errors.extend(audit_error_literals(rel, text, stripped, operations))

        if rel.startswith(("engrave/io/mscx/write/", "engrave/score/editing/")):
            for match in re.finditer(r"\b(?:ldata|mm_rest|ensure_layout)\s*\(", stripped):
                errors.append(_at(rel, stripped, match, "computed layout read in source editing or native export"))

        if rel.startswith("engrave/score/"):
            for match in _matches(_CONST_SCORE_MUT_RESOLVE_RE, stripped, "resolve_dom_"):
                if _has_non_const_ret_prefix(stripped, match.start()):
                    errors.append(
                        _at(rel, stripped, match, "resolve_dom_* taking const Score * must return a pointer to const")
                    )
            if "dom_pool" in stripped or "link_pool" in stripped:
                for match in _CONST_MUT_POOL_GETTER_RE.finditer(stripped):
                    if _has_non_const_decl_prefix(stripped, match.start()):
                        errors.append(
                            _at(
                                rel,
                                stripped,
                                match,
                                "const dom_pool()/link_pool() getter must return a pointer to const",
                            )
                        )
            for match in _matches(_CONST_MUT_POOL_LOOKUP_RE, stripped, "get"):
                if not _has_non_const_decl_prefix(stripped, match.start()):
                    continue
                if (
                    not match.group("qual")
                    and match.group("fn") == "get"
                    and _enclosing_struct_name(stripped, match.start()) not in (None, "DomPoolStore")
                ):
                    continue
                errors.append(
                    _at(rel, stripped, match, "const DomPoolStore::get* lookup must return a pointer to const")
                )
            for match in _matches(_CONST_MUT_SCORE_RESOLVE_RE, stripped, "resolve"):
                if not _has_non_const_decl_prefix(stripped, match.start()):
                    continue
                if (
                    not match.group("qual")
                    and match.group("fn") == "resolve"
                    and _enclosing_struct_name(stripped, match.start()) not in (None, "Score")
                ):
                    continue
                errors.append(_at(rel, stripped, match, "const Score::resolve* method must return a pointer to const"))

        is_interface = suffix in CPP_INTERFACE_EXTENSIONS
        if suffix in CPP_MODULE_INTERFACE_EXTENSIONS:
            for match in _matches(_PRAGMA_ONCE_RE, stripped, "once"):
                errors.append(_at(rel, stripped, match, "module interface must not use #pragma once"))
            for match in _matches(_ANON_NAMESPACE_RE, stripped, "namespace"):
                errors.append(
                    _at(
                        rel,
                        stripped,
                        match,
                        "anonymous namespace in a module interface is a TU-local exposure hazard "
                        "(move it to a .cpp or name the namespace)",
                    )
                )

        for match in _matches(_VIRTUAL_RE, stripped, "virtual"):
            errors.append(
                _at(rel, stripped, match, "forbidden 'virtual' keyword (use typed pools, handles, or loia::Dyn)")
            )

        if "dynamic_cast" in stripped or "typeid" in stripped:
            for match in _RTTI_RE.finditer(stripped):
                errors.append(
                    _at(rel, stripped, match, f"forbidden '{match.group(0)}' (RTTI is disabled via -fno-rtti)")
                )

        for match in _matches(_VOID_CAST_RE, stripped, "void"):
            errors.append(
                _at(rel, stripped, match, "use 'loia::ignore = expr;' or [[maybe_unused]] instead of a '(void)' cast")
            )

        if rel.startswith(MNX_CHECKED_LOOKUP_DIRS):
            for match in _matches(_AT_CALL_RE, stripped, "at"):
                errors.append(
                    _at(rel, stripped, match, "unchecked '.at()' on untrusted MNX input (use a checked find_* lookup)")
                )
        if rel.startswith(MNX_NO_PANIC_DIRS):
            for match in _matches(_PANIC_RE, stripped, "panic"):
                errors.append(
                    _at(
                        rel, stripped, match, "'loia::panic' in MNX import (report the failure from import_mnx instead)"
                    )
                )

        for match in _matches(_BANNED_STD_RE, stripped, "std::"):
            errors.append(_at(rel, stripped, match, f"forbidden '{match.group(0)}' (use the @loia equivalent)"))

        # Quoted header names survive only in the directive-preserving strip; skip it when no
        # directive in the file could name one.
        directives = strip_cpp_comments_for_directives(text) if _QUOTED_DIRECTIVE_HINT_RE.search(text) else stripped
        for match in _matches(_INCLUDE_TARGET_RE, directives, "include"):
            target = match.group(1) or match.group(2)
            if target in FORBIDDEN_STD_HEADERS:
                errors.append(_at(rel, directives, match, f"forbidden std/C header {target!r}"))
                continue
            lower_target = target.casefold()
            if is_interface and (
                lower_target in FORBIDDEN_HEADER_OS_HEADERS or lower_target.startswith(FORBIDDEN_HEADER_OS_PREFIXES)
            ):
                kind = "module interface" if suffix in CPP_MODULE_INTERFACE_EXTENSIONS else "header"
                errors.append(
                    _at(rel, directives, match, f"OS/platform header {target!r} must not be included from a {kind}")
                )
        for match in _matches(_BANNED_MODULE_IMPORT_RE, directives, "import"):
            errors.append(
                _at(rel, directives, match, f"forbidden '{match.group(0).strip()}' (no std or header-unit imports)")
            )
        for match in _matches(_BOOST_INCLUDE_RE, directives, "boost"):
            errors.append(_at(rel, directives, match, "Boost is not a dependency"))
        for match in _matches(_TEST_ONLY_IMPORT_RE, stripped, "engrave.test"):
            errors.append(
                _at(rel, stripped, match, f"production code must not import test-only module '{match.group(1)}'")
            )

        if rel not in B470_LITERAL_ALLOWLIST and "B470_" in text:
            for match in _CPP_TOKEN_RE.finditer(text):
                if match.lastgroup in ("string", "raw") and "B470_" in match.group(0):
                    errors.append(
                        _at(
                            rel,
                            text,
                            match,
                            "forbidden 'B470_' diagnostic literal outside write470table.cpp "
                            "(route through engrave::score::write::feature_470)",
                        )
                    )

    return errors


def audit_public_modules(modules_dir: Path, repo_root: Path) -> list[str]:
    """Keep engrave/api/modules/*.cppm free of includes and of imports beyond engrave and the allowed @loia set."""
    errors: list[str] = []
    if not modules_dir.is_dir():
        return [f"{_rel(modules_dir, repo_root)}: public module directory is missing"]
    units = sorted(modules_dir.rglob("*.cppm"))
    if not units:
        return [f"{_rel(modules_dir, repo_root)}: no public module interfaces found"]
    public_names = set()
    stripped_by_unit: dict[Path, tuple[str, str]] = {}
    for unit in units:
        raw = unit.read_text(encoding="utf-8")
        stripped = strip_cpp_comments_and_strings(raw)
        stripped_by_unit[unit] = (raw, stripped)
        public_names.update(m.group(1) for m in _EXPORT_MODULE_RE.finditer(stripped))

    for unit in units:
        rel = _rel(unit, repo_root)
        raw, stripped = stripped_by_unit[unit]
        for match in _PUBLIC_FORBIDDEN_TOKENS_RE.finditer(stripped):
            errors.append(
                f"{rel}:{_line_number(stripped, match.start())}: public module interface contains forbidden token "
                f"{match.group(0)!r}"
            )
        directives = strip_cpp_comments_for_directives(raw) if _QUOTED_DIRECTIVE_HINT_RE.search(raw) else stripped
        for match in _INCLUDE_RE.finditer(directives):
            errors.append(
                f"{rel}:{_line_number(directives, match.start())}: public module interface must not "
                f"#include anything ('{match.group(0).strip()}')"
            )
        allowed_loia = PUBLIC_LOIA_IMPORTS | PUBLIC_LOIA_IMPORTS_BY_FILE.get(unit.name, frozenset())
        for match in _IMPORT_RE.finditer(directives):
            name = re.sub(r"\s+", "", match.group(1))
            lineno = _line_number(directives, match.start())
            if name.startswith(":"):
                continue
            if name.startswith(("<", '"')):
                continue  # header units fail the owned-source scan already
            forbidden = next(
                (p for p in PUBLIC_FORBIDDEN_IMPORT_PREFIXES if name == p.rstrip(".") or name.startswith(p)), None
            )
            if forbidden is not None:
                errors.append(f"{rel}:{lineno}: public module interface must not import '{name}'")
            elif name.startswith("loia"):
                if name not in allowed_loia:
                    errors.append(
                        f"{rel}:{lineno}: public module interface may import only "
                        f"{', '.join(sorted(allowed_loia))} from @loia, not '{name}'"
                    )
            elif name.split(":", 1)[0] not in public_names:
                errors.append(
                    f"{rel}:{lineno}: public module interface may import only public engrave modules "
                    f"({', '.join(sorted(public_names))}), partitions, or allowed @loia modules, not '{name}'"
                )
    return errors


def audit_bazel_boost(repo_root: Path, bazel_files: Iterable[Path]) -> list[str]:
    """Boost must not appear as a Bazel module or label."""
    errors: list[str] = []
    for path in bazel_files:
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8")
        for match in _BOOST_BAZEL_RE.finditer(text):
            errors.append(f"{_rel(path, repo_root)}:{_line_number(text, match.start())}: Boost is not a dependency")
    return errors


def audit_python_test_boundaries(integration_dir: Path, repo_root: Path) -> list[str]:
    """tests/integration has no __init__.py and never imports sibling test_* scripts."""
    errors: list[str] = []
    if not integration_dir.is_dir():
        return errors

    hint = "(move shared helpers to engrave_testing)"
    for init_file in sorted(integration_dir.rglob("__init__.py")):
        errors.append(f"{_rel(init_file, repo_root)}: integration test directories must not contain __init__.py")

    for script in sorted(integration_dir.glob("*.py")):
        rel = _rel(script, repo_root)
        tree = ast.parse(script.read_text(encoding="utf-8"), filename=str(script))
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                for alias in node.names:
                    if alias.name.split(".")[0].startswith("test_"):
                        errors.append(f"{rel}:{node.lineno}: integration test must not import '{alias.name}' {hint}")
            elif isinstance(node, ast.ImportFrom):
                mod = node.module or ""
                if mod.split(".")[0].startswith("test_"):
                    errors.append(f"{rel}:{node.lineno}: integration test must not import from '{mod}' {hint}")
                elif node.level > 0:
                    for alias in node.names:
                        if alias.name.startswith("test_"):
                            errors.append(
                                f"{rel}:{node.lineno}: integration test must not import '{alias.name}' {hint}"
                            )
    return errors


def _markdown_prose_lines(md_path: Path) -> Iterable[tuple[int, str]]:
    """Yield (line number, line) for markdown lines outside fenced code blocks."""
    in_fence = False
    fence_char = ""
    for lineno, raw_line in enumerate(md_path.read_text(encoding="utf-8").splitlines(), 1):
        stripped = raw_line.lstrip()
        if stripped.startswith(("```", "~~~")):
            marker = stripped[0]
            if not in_fence:
                in_fence = True
                fence_char = marker
            elif marker == fence_char:
                in_fence = False
            continue
        if not in_fence:
            yield lineno, raw_line


def audit_markdown_links(repo_root: Path, md_files: Iterable[Path]) -> list[str]:
    """Relative markdown links resolve to existing files inside the repository."""
    errors: list[str] = []
    root_resolved = repo_root.resolve()
    for md_path in sorted(md_files):
        if not md_path.is_file():
            continue
        rel = _rel(md_path, repo_root)
        for lineno, raw_line in _markdown_prose_lines(md_path):
            line = _MD_INLINE_CODE_RE.sub("", raw_line)
            for match in _MD_LINK_RE.finditer(line):
                target = match.group(1)
                if target.startswith(("http://", "https://", "mailto:", "#")):
                    continue
                target_path = target.split("#", 1)[0]
                if not target_path:
                    continue
                resolved = (md_path.parent / target_path).resolve()
                if not resolved.is_relative_to(root_resolved):
                    errors.append(f"{rel}:{lineno}: markdown link escapes repository '{target}'")
                elif not resolved.exists():
                    errors.append(f"{rel}:{lineno}: broken markdown link '{target}'")
    return errors


def audit_doc_source_paths(repo_root: Path, md_files: Iterable[Path]) -> list[str]:
    """Backticked repo-relative source/build paths in docs name files that exist.

    A path resolves against the repository root first and the document's directory second, so
    both `engrave/score/foo.cpp` and a sibling `../tools/x.py` written from docs/ are accepted.
    """
    errors: list[str] = []
    root_resolved = repo_root.resolve()
    for md_path in sorted(md_files):
        if not md_path.is_file():
            continue
        rel = _rel(md_path, repo_root)
        for lineno, line in _markdown_prose_lines(md_path):
            for match in _MD_INLINE_CODE_RE.finditer(line):
                token = match.group(1).strip()
                if "/" not in token or not token.endswith(DOC_SOURCE_PATH_SUFFIXES):
                    continue
                candidate = token.removeprefix("./")
                if not _DOC_PATH_RE.match(candidate) and not candidate.startswith("../"):
                    continue
                if (root_resolved / candidate).exists() or (md_path.parent / candidate).resolve().exists():
                    continue
                errors.append(f"{rel}:{lineno}: documented path '{token}' does not exist")
    return errors


def markdown_files(repo_root: Path, files: Iterable[str]) -> list[Path]:
    return [repo_root / rel for rel in files if rel.endswith(".md") and Path(rel).name != "AGENTS.local.md"]


def bazel_files(repo_root: Path, files: Iterable[str]) -> list[Path]:
    names = {"MODULE.bazel", "BUILD.bazel", "BUILD"}
    return [repo_root / rel for rel in files if Path(rel).name in names or rel.endswith(".bzl")]


def primary_doc_files(repo_root: Path, md_files: Iterable[Path]) -> list[Path]:
    """Top-level markdown and docs/*.md where backticked source paths are checked by default."""
    selected: list[Path] = []
    for p in md_files:
        rel = _rel(p, repo_root)
        if "/" not in rel or rel.startswith("docs/"):
            selected.append(p)
    return selected


def audit_retired_paths(repo_root: Path) -> list[str]:
    """Legacy PCH and header-tree directories must remain retired."""
    errors: list[str] = []
    if (repo_root / "bazel/pch").exists():
        errors.append("bazel/pch/: legacy PCH directory must remain retired in the pure-module build")
    legacy_include_root = repo_root / "engrave/include"
    if legacy_include_root.is_dir():
        for header in sorted(legacy_include_root.rglob("*.h")):
            errors.append(f"{_rel(header, repo_root)}: legacy public header must not exist under engrave/include/")
    return errors


def audit_repo(repo_root: Path, *, doc_paths: bool = False) -> list[str]:
    """Run every engine rule; top-level/docs source paths are checked by default, --doc-paths checks all markdown."""
    errors: list[str] = []
    errors.extend(audit_retired_paths(repo_root))
    errors.extend(audit_public_modules(repo_root / PUBLIC_MODULES_DIR, repo_root))
    files = repo_files(repo_root)
    errors.extend(audit_cpp_sources(repo_root, owned_sources(repo_root, files)))
    errors.extend(audit_bazel_boost(repo_root, bazel_files(repo_root, files)))
    errors.extend(audit_python_test_boundaries(repo_root / "tests/integration", repo_root))
    md_files = markdown_files(repo_root, files)
    errors.extend(audit_markdown_links(repo_root, md_files))
    errors.extend(audit_doc_source_paths(repo_root, md_files if doc_paths else primary_doc_files(repo_root, md_files)))
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine-root", type=Path, default=ENGINE_ROOT, help="engine checkout (default: this one)")
    parser.add_argument(
        "--doc-paths", action="store_true", help="also require backticked source/build paths in docs to exist"
    )
    args = parser.parse_args(argv)
    root = args.engine_root.resolve()
    errors = audit_repo(root, doc_paths=args.doc_paths)
    if errors:
        print("\n".join(errors), file=sys.stderr)
        print(f"engine repo rules: {len(errors)} violation(s)", file=sys.stderr)
        return 1
    print(f"engine repo rules: clean ({root})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
