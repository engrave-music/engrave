#include "gptrack.h"

namespace mu::iex::guitarpro {
void GPTrack::add_sound(Sound sound) {
    muse::String key = sound.path + ";" + sound.name + ";" + sound.role;

    sounds_value.emplace(key, sound);
}
} // namespace mu::iex::guitarpro
