export module engrave.testing;

import loia.core;

export namespace engrave::testing {

// Diagnostic seam only: query on the capture callback's owner thread. Does not
// call client code or change conversion. Zero outside the indicated phase.
struct Write470Progress {
    enum struct Stage { NONE, CONVERTING, SERIALIZING };
    Stage stage = Stage::NONE;
    loia::u64 units = 0;
    loia::u64 working_bytes = 0;
};

Write470Progress write470_progress() noexcept;

} // namespace engrave::testing
