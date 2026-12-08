#ifndef MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H
#define MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H

#include <loia/hash_map.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace mu::iex::guitarpro {
struct GPDrum {
    loia::i32 pitch = -1;
    loia::i32 element = -1;
    loia::i32 variation = -1;
    loia::String name_value;

    GPDrum() {}

    GPDrum(loia::i32 pitch, loia::i32 element, loia::i32 variation, const loia::String &name = loia::String("drmkt"))
        : pitch(pitch), element(element), variation(variation), name_value(name) {}
};

struct GPDrumSetResolver {

    GPDrumSetResolver() = default;
    ~GPDrumSetResolver() = default;

    void init_gp_drum();

    loia::i32 pitch(loia::i32 element, loia::i32 variation, const loia::String &name) const;

private:

    void add_drum(const GPDrum &drum);

    loia::HashMap<loia::String, loia::Vec<GPDrum>> drum_value;
};
} // namespace mu::iex::guitarpro
#endif // MU_IMPORTEXPORT_GPDRUMSETRESOLVER_H
