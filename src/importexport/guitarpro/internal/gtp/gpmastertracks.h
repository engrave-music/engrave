#pragma once

#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace mu::iex::guitarpro {
struct GPMasterTracks {
    struct Automation {
        enum class Type { TEMPO, VOLUME, PAN };
        int bar{0};
        Type type{Type::TEMPO};
        float position{0};
        bool linear{false};
        double value{0};
        int tempo_unit{0};
        loia::String text;

        friend inline bool operator<(const Automation &l, const Automation &r) noexcept { return l.bar < r.bar; }
    };

    GPMasterTracks() = default;
    ~GPMasterTracks() = default;
    GPMasterTracks(const GPMasterTracks &master_track) = default;
    GPMasterTracks(GPMasterTracks &&master_track) = default;
    GPMasterTracks &operator=(const GPMasterTracks &m_t) = default;
    GPMasterTracks &operator=(GPMasterTracks &&m_t) = default;

    inline void set_tempo_map(loia::Vec<Automation> &&t_m) { tempo_map_value.swap(t_m); }

    inline const loia::Vec<Automation> &tempo_map() const { return tempo_map_value; }

    inline void set_tracks_count(loia::usize tc) { tracks_count_value = tc; }

    inline loia::usize tracks_count() { return tracks_count_value; }

private:
    loia::Vec<Automation> tempo_map_value;
    loia::usize tracks_count_value;
};
} // namespace mu::iex::guitarpro
