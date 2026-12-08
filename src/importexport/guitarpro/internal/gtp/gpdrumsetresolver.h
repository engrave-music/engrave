#ifndef MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H
#define MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H

#include <stdint.h>

#include <loia/hash_map.h>
#include <loia/string.h>
#include <loia/vec.h>

namespace mu::iex::guitarpro {
struct GPDrum {
    int32_t pitch = -1;
    int32_t element = -1;
    int32_t variation = -1;
    loia::String name_value;

    GPDrum() {}

    GPDrum(int32_t pitch, int32_t element, int32_t variation, const loia::String &name = loia::String("drmkt"))
        : pitch(pitch), element(element), variation(variation), name_value(name) {}
};

struct GPDrumSetResolver {

    GPDrumSetResolver() = default;
    ~GPDrumSetResolver() = default;

    void init_gp_drum();

    int32_t pitch(int32_t element, int32_t variation, const loia::String &name) const;

private:

    void add_drum(const GPDrum &drum);

    loia::HashMap<loia::String, loia::Vec<GPDrum>> drum_value;
};
} // namespace mu::iex::guitarpro
#endif // MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H
