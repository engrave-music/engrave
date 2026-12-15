"""Build metadata for engrave."""

def _parse_cmake_var(text, name, default):
    needle = "set(" + name
    for line in text.splitlines():
        s = line.strip()
        if s.startswith(needle) and '"' in s:
            parts = s.split('"')
            if len(parts) >= 2:
                return parts[1]
    return default

def _engrave_config_impl(rctx):
    # The checkout path is only used to ask git for the revision; nothing generated here embeds it,
    # so build outputs stay independent of where (or in which worktree) the engine is checked out.
    source_root = str(rctx.path(rctx.attr.version_cmake).dirname).replace("\\", "/")
    version_text = rctx.read(rctx.attr.version_cmake)
    major = _parse_cmake_var(version_text, "ENGRAVE_APP_VERSION_MAJOR", "5")
    minor = _parse_cmake_var(version_text, "ENGRAVE_APP_VERSION_MINOR", "0")
    patch = _parse_cmake_var(version_text, "ENGRAVE_APP_VERSION_PATCH", "0")
    human = _parse_cmake_var(version_text, "ENGRAVE_APP_NAME_HUMAN_READABLE", "Engrave")
    machine = _parse_cmake_var(version_text, "ENGRAVE_APP_NAME_MACHINE_READABLE", "Engrave")
    label = _parse_cmake_var(version_text, "ENGRAVE_APP_VERSION_LABEL", "")

    revision = rctx.os.environ.get("ENGRAVE_GIT_REVISION", "").strip()
    if not revision:
        res = rctx.execute(["git", "-C", source_root, "rev-parse", "HEAD"], quiet = True)
        if res.return_code == 0:
            sha = res.stdout.strip()
            if len(sha) >= 7:
                revision = sha[:7]

    base_lines = [
        '#define ENGRAVE_APP_BUILD_NUMBER "1"',
        '#define ENGRAVE_APP_NAME_HUMAN_READABLE "%s"' % human,
        '#define ENGRAVE_APP_NAME_MACHINE_READABLE "%s"' % machine,
        '#define ENGRAVE_APP_VERSION "%s.%s.%s"' % (major, minor, patch),
        '#define ENGRAVE_APP_VERSION_MAJOR "%s"' % major,
        '#define ENGRAVE_APP_VERSION_MINOR "%s"' % minor,
        '#define ENGRAVE_APP_VERSION_PATCH "%s"' % patch,
    ]
    if label:
        base_lines.append('#define ENGRAVE_APP_VERSION_LABEL "%s"' % label)

    revision_decl = """\
#ifdef __cplusplus
extern "C" const char *engrave_app_revision() noexcept;
#else
const char *engrave_app_revision(void);
#endif
"""

    release_header = "\n".join(sorted(base_lines)) + "\n\n" + revision_decl
    unstable_header = "\n".join(sorted(base_lines + ["#define ENGRAVE_APP_UNSTABLE 1"])) + "\n\n" + revision_decl

    rctx.file("release/engrave_version.h", release_header)
    rctx.file("unstable/engrave_version.h", unstable_header)
    rctx.file(
        "engrave_revision.cc",
        'extern "C" const char *engrave_app_revision() noexcept { return "%s"; }\n' % revision,
    )
    rctx.file(
        "BUILD.bazel",
        """\
load("@rules_cc//cc:defs.bzl", "cc_library")

cc_library(
    name = "app_revision",
    srcs = ["engrave_revision.cc"],
)

cc_library(
    name = "release_version",
    hdrs = ["release/engrave_version.h"],
    includes = ["release"],
)

cc_library(
    name = "unstable_version",
    hdrs = ["unstable/engrave_version.h"],
    includes = ["unstable"],
)

cc_library(
    name = "muse_generated",
    visibility = ["//visibility:public"],
    deps = [":app_revision"] + select({
        "@engrave//bazel:opt_mode": [":release_version"],
        "//conditions:default": [":unstable_version"],
    }),
)
""",
    )

engrave_config_repo = repository_rule(
    implementation = _engrave_config_impl,
    attrs = {
        "version_cmake": attr.label(default = Label("//:version.cmake")),
    },
    environ = ["ENGRAVE_GIT_REVISION"],
    local = True,
)

def _engrave_deps_impl(_mctx):
    engrave_config_repo(name = "engrave_config")

engrave_deps = module_extension(implementation = _engrave_deps_impl)
