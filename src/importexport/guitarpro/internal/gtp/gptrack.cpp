module engrave.iex.guitarpro;

namespace mu::iex::guitarpro {
void GPTrack::add_sound(Sound sound) {
    loia::String key = sound.path + ";" + sound.name + ";" + sound.role;

    sounds_value.emplace(key, sound);
}
} // namespace mu::iex::guitarpro
