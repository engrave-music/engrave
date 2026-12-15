// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.mscx:write_internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import :xml;
import :write;

extern "C++" {
namespace engrave::score::write {
struct MeasureWrite {
    static void write_measure(const Measure *measure, XmlWriter &xml, WriteContext &ctx, staff_idx_t staff, bool write_system_elements,
                              bool force_time_sig);

private:
    static loia::Vec<Segment *> segments_to_write(const Measure *measure);
};
} // namespace engrave::score::write
} // extern "C++"

namespace engrave::score::write {
struct StaffWrite {
    static void write_staff(const Staff *staff, XmlWriter &xml, WriteContext &ctx, MeasureBase *measure_start, MeasureBase *measure_end,
                            staff_idx_t staff_start, staff_idx_t staff_idx);
};
} // namespace engrave::score::write
