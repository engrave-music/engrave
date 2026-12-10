#pragma once

#include <loia/string.h>

namespace mu::iex::guitarpro {
struct GPScore {

    inline void set_title(const loia::String &title) { title_value = title; }

    inline loia::String title() const { return title_value; }

    inline void set_sub_title(const loia::String &input_sub_title) { sub_title_value = input_sub_title; }

    inline loia::String sub_title() const { return sub_title_value; }

    inline void set_artist(const loia::String &artist) { artist_value = artist; }

    inline loia::String artist() const { return artist_value; }

    inline void set_album(const loia::String &album) { album_value = album; }

    inline loia::String album() const { return album_value; }

    inline void set_poet(const loia::String &poet) { poet_value = poet; }

    inline loia::String poet() const { return poet_value; }

    inline void set_composer(const loia::String &composer) { composer_value = composer; }

    inline loia::String composer() const { return composer_value; }

    inline void set_multi_voice(bool input_multi_voice) { multi_voice_value = input_multi_voice; }

    inline bool multi_voice() const { return multi_voice_value; }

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
