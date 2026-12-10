// SPDX-License-Identifier: GPL-3.0-only
module engrave.engraving.rw:write_internal;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import :xml;
import :write;

extern "C++" {
namespace mu::engraving::write {
struct MeasureWrite {
    static void write_measure(const Measure *measure, XmlWriter &xml, WriteContext &ctx, staff_idx_t staff, bool write_system_elements,
                              bool force_time_sig);

private:
    static loia::Vec<Segment *> segments_to_write(const Measure *measure);
};
} // namespace mu::engraving::write
} // extern "C++"

namespace mu::engraving::write {
struct StaffWrite {
    static void write_staff(const Staff *staff, XmlWriter &xml, WriteContext &ctx, MeasureBase *measure_start, MeasureBase *measure_end,
                            staff_idx_t staff_start, staff_idx_t staff_idx);
};
} // namespace mu::engraving::write
