#ifndef MU_IMPORTEXPORT_GPSCORE_H
#define MU_IMPORTEXPORT_GPSCORE_H

#include <loia/string.h>

namespace mu::iex::guitarpro {
struct GPScore {

    void set_title(const loia::String &title) { title_value = title; }

    loia::String title() const { return title_value; }

    void set_sub_title(const loia::String &input_sub_title) { sub_title_value = input_sub_title; }

    loia::String sub_title() const { return sub_title_value; }

    void set_artist(const loia::String &artist) { artist_value = artist; }

    loia::String artist() const { return artist_value; }

    void set_album(const loia::String &album) { album_value = album; }

    loia::String album() const { return album_value; }

    void set_poet(const loia::String &poet) { poet_value = poet; }

    loia::String poet() const { return poet_value; }

    void set_composer(const loia::String &composer) { composer_value = composer; }

    loia::String composer() const { return composer_value; }

    void set_multi_voice(bool input_multi_voice) { multi_voice_value = input_multi_voice; }

    bool multi_voice() const { return multi_voice_value; }

private:
    loia::String title_value;
    loia::String sub_title_value;
    loia::String artist_value;
    loia::String album_value;
    loia::String poet_value;
    loia::String composer_value;
    bool multi_voice_value = false;
};
} // namespace mu::iex::guitarpro

#endif // MU_IMPORTEXPORT_GPSCORE_H
