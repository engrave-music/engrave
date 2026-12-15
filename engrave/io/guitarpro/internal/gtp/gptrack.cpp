module engrave.iex.guitarpro;

namespace engrave::io::guitarpro {
void GPTrack::add_sound(Sound sound) {
    loia::String key = sound.path + ";" + sound.name + ";" + sound.role;

    sounds_value.emplace(key, sound);
}
} // namespace engrave::io::guitarpro
