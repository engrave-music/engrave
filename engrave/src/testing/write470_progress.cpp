module engrave.testing;

import engrave;

namespace engrave::testing {
// Compatibility shim over engrave::export_progress() until engrave-mcp drops engrave.testing.
Write470Progress write470_progress() noexcept {
    const auto progress = engrave::export_progress();
    Write470Progress result;
    switch (progress.stage) {
        case ExportProgress::Stage::NONE: break;
        case ExportProgress::Stage::CONVERTING: result.stage = Write470Progress::Stage::CONVERTING; break;
        case ExportProgress::Stage::SERIALIZING: result.stage = Write470Progress::Stage::SERIALIZING; break;
    }
    result.units = progress.units;
    result.working_bytes = progress.working_bytes;
    return result;
}
} // namespace engrave::testing
