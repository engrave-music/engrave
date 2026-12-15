"""Shared compiler flags, staged binary groups, and Windows PE manifest embedding."""

load("@rules_cc//cc:defs.bzl", "cc_library")
load("@rules_cc//cc:find_cc_toolchain.bzl", "find_cc_toolchain", "use_cc_toolchain")

ENGINE_PLATFORM_DEFINES = [
    "PUGIXML_NO_EXCEPTIONS",
] + select({
    "@platforms//os:windows": [
        "WIN32",
        "WIN32_LEAN_AND_MEAN",
        "NOGDI",
        "NOMINMAX",
        "_USE_MATH_DEFINES",
        "_UNICODE",
        "UNICODE",
    ],
    "//conditions:default": [],
}) + select({
    "//bazel:playback_harness_enabled": ["ENGRAVE_PLAYBACK_HARNESS"],
    "//conditions:default": [],
})

PURE_IFACE_COPTS = [
    "-nostdinc",
    "-nostdinc++",
]

ENGINE_COPTS = [
    "-fno-exceptions",
    "-fno-rtti",
    "-Wno-deprecated-declarations",
    "-Wno-unused-parameter",
    "-Wno-unused-variable",
    "-Wno-unused-but-set-variable",
    "-Wno-missing-field-initializers",
    "-Wno-sign-compare",
    "-Wno-reorder-ctor",
    "-Wno-overloaded-virtual",
    "-Wno-switch",
] + select({
    "//bazel:windows_pdb": [
        "-gcodeview",
        "-gno-codeview-command-line",
    ],
    "//conditions:default": [],
}) + select({
    "@platforms//os:windows": [],
    "//conditions:default": [
        "-fPIC",
    ],
})

ENGINE_LINKOPTS = select({
    "@platforms//os:windows": ["-Wl,--stack,16777216"],
    "//conditions:default": [
        "-pthread",
        "-ldl",
        "-lm",
    ],
}) + select({
    "//bazel:opt_gc": ["-Wl,--icf=safe"],
    "//conditions:default": [],
}) + select({
    "//bazel:windows_pdb": [
        "-Wl,--pdb=",
        "-Wl,--Xlink=/pdbaltpath:%_PDB%",
        "-Wl,--Xlink=/pdbsourcepath:.",
    ],
    "//conditions:default": [],
})

def staged_binary_group(name, srcs, testonly = False):
    # Bazel filegroups do not forward their sources' named output groups.
    runtime = name + "_runtime"
    native.filegroup(
        name = runtime,
        srcs = srcs,
        output_group = "runtime_dynamic_libraries",
        testonly = testonly,
        visibility = ["//visibility:private"],
    )
    pdb = name + "_pdb"
    native.filegroup(
        name = pdb,
        srcs = srcs,
        output_group = "pdb_file",
        testonly = testonly,
        visibility = ["//visibility:private"],
    )
    native.filegroup(
        name = name,
        srcs = srcs + [":" + runtime, ":" + pdb],
        testonly = testonly,
    )

def _win_manifest_res_impl(ctx):
    cc_toolchain = find_cc_toolchain(ctx)
    objcopy = cc_toolchain.objcopy_executable
    windows_host = objcopy.endswith(".exe")
    llvm_rc = "%s/llvm-rc%s" % (objcopy.rpartition("/")[0], ".exe" if windows_host else "")
    rc_file = ctx.actions.declare_file(ctx.label.name + ".rc")
    res_file = ctx.actions.declare_file(ctx.label.name + ".res")
    manifest_path = ctx.file.manifest.path.replace("\\", "/")
    ctx.actions.write(rc_file, '1 24 "%s"\n' % manifest_path)
    ctx.actions.run(
        executable = llvm_rc,
        arguments = ["/no-preprocess", "/FO", res_file.path, rc_file.path],
        inputs = depset(
            direct = [rc_file, ctx.file.manifest],
            transitive = [cc_toolchain.all_files],
        ),
        outputs = [res_file],
        mnemonic = "WinManifestRes",
        progress_message = "Compiling Windows manifest %{label}",
    )
    return [DefaultInfo(files = depset([res_file]))]

_win_manifest_res = rule(
    implementation = _win_manifest_res_impl,
    attrs = {
        "manifest": attr.label(allow_single_file = True, mandatory = True),
    },
    fragments = ["cpp"],
    toolchains = use_cc_toolchain(),
)

def win_manifest_library(name, manifest, visibility = None):
    res_name = name + "_res"
    _win_manifest_res(
        name = res_name,
        manifest = manifest,
        target_compatible_with = ["@platforms//os:windows"],
    )
    cc_library(
        name = name,
        additional_linker_inputs = [":" + res_name],
        linkopts = ["-Wl,$(execpath :%s)" % res_name],
        target_compatible_with = ["@platforms//os:windows"],
        visibility = visibility,
    )

def win_manifest_deps(manifest_label):
    return select({
        "@platforms//os:windows": [manifest_label],
        "//conditions:default": [],
    })

WIN_MANIFEST_DEPS = win_manifest_deps(Label("//engrave/tests:test_utf8_manifest"))
