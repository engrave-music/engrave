#pragma once

#include <loia/box.h>
#include <loia/str_view.h>

#include <engrave/error.h>

namespace muse::io {
struct NativeFileSystem;
} // namespace muse::io

namespace muse::draw {
} // namespace muse::draw

namespace muse::mpe {
struct ArticulationProfilesRepository;
} // namespace muse::mpe

namespace mu::engraving {
struct EngravingServices;
} // namespace mu::engraving

namespace mu::iex::musicxml {
struct MusicXmlConfiguration;
} // namespace mu::iex::musicxml

namespace music {
struct RuntimeFontsDatabase;
struct RuntimeAssets;
struct EngineAudio;

// The engine's services, owned in a fixed initialisation order and destroyed in
// the reverse order (see notes/cleanup/c5/DESIGN.md in the superproject). One
// context per process, created and destroyed on the owner thread; every
// document of the engine must be destroyed first.
struct EngineContext {
    struct PrivateTag {
        explicit PrivateTag() = default;
    };

    // assets is the UTF-8 path of the resource directory; cache_root the UTF-8
    // parent of the runtime cache directory (empty: the system temporary
    // directory). Returns INVALID_ARGUMENT when the resources are missing,
    // before any process state changes; ENGINE_FAILURE for a second context
    // in the process or a failed initialisation. Failed initialisation tears
    // down the partial context so another attempt can proceed.
    static engrave::Result<loia::Box<EngineContext>> create(loia::StrView assets, loia::StrView cache_root = {});
    explicit EngineContext(PrivateTag);
    ~EngineContext();

    EngineContext(const EngineContext &) = delete;
    EngineContext &operator=(const EngineContext &) = delete;

    muse::io::NativeFileSystem &file_system() const;
    RuntimeAssets &assets() const;
    EngineAudio &audio() const;
    music::RuntimeFontsDatabase &fonts_database() const;
    // The services every score of this engine is built with. Tests may replace
    // a service before they create scores.
    mu::engraving::EngravingServices &engraving() const;
    const muse::mpe::ArticulationProfilesRepository &articulation_profiles() const;
    const mu::iex::musicxml::MusicXmlConfiguration &music_xml() const;

private:
    mutable EngineAudio *audio_ = nullptr;
    mutable void (*audio_deleter_)(EngineAudio *) = nullptr;
    struct Impl;
    mutable loia::Box<Impl> impl_;
};
} // namespace music
