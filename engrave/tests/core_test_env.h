// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/box.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/vec.h>

#include <engrave/engrave.h>

namespace engrave::test {

struct CoreTestEnv {
    loia::String program;
    loia::String assets;
    loia::String python;
    loia::String mnx_out;
    loia::Vec<loia::String> engine_args;
    loia::Vec<loia::String> golden_corpus;
    loia::Vec<loia::String> inputs_corpus;
    bool deterministic = false;
    bool update_inventory = false;
    loia::Optional<loia::Box<engrave::Engine>> engine_storage;
    engrave::Engine *engine = nullptr;
    loia::Optional<loia::Box<engrave::Document>> describe_anchor;

    void set_engine(loia::Optional<loia::Box<engrave::Engine>> replacement);
    engrave::Document &ensure_describe_anchor();
};

CoreTestEnv &core_env();

} // namespace engrave::test
