// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/arc.h>
#include <loia/box.h>
#include <loia/io.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/thread.h>
#include <loia/utility.h>

#include "draw/internal/fontsengine.h"

namespace music {
struct RuntimeCacheStore;

struct RuntimeFontsOwner {
    loia::ThreadId owner = loia::this_thread::id();
    bool installed = true;

    inline void check() const noexcept {
        if (!installed) {
            loia::panic("Runtime font services are not installed");
        }
        if (loia::this_thread::id() != owner) {
            loia::panic("Runtime font services called from a non-owner thread");
        }
    }
};

struct RuntimeFontsEngine {
    inline RuntimeFontsEngine(const RuntimeFontsOwner &owner, loia::Arc<RuntimeCacheStore> cache_store,
                              loia::Box<muse::draw::FontsEngine> engine)
        : owner_(owner), cache_store_(loia::move(cache_store)), engine_(loia::move(engine)) {}

    inline ~RuntimeFontsEngine() {
        engine_.reset();
        cache_store_.reset();
    }

    // The caller has already checked ownership and prepared the new engine.
    // Replacing the engine drops every upstream cached face, so replacements
    // and reactivations cannot keep using the old face.
    inline void set_engine(loia::Optional<loia::Box<muse::draw::FontsEngine>> engine) noexcept { engine_ = loia::move(engine); }

    inline void clear_loaded_faces() {
        owner_.check();
        if (engine_) {
            (*engine_)->clear_loaded_faces();
        }
    }

    inline double line_spacing(const muse::draw::Font &f) const { return engine()->line_spacing(f); }

    inline double x_height(const muse::draw::Font &f) const { return engine()->x_height(f); }

    inline double height(const muse::draw::Font &f) const { return engine()->height(f); }

    inline double cap_height(const muse::draw::Font &f) const { return engine()->cap_height(f); }

    inline double ascent(const muse::draw::Font &f) const { return engine()->ascent(f); }

    inline double descent(const muse::draw::Font &f) const { return engine()->descent(f); }

    inline double underline_pos(const muse::draw::Font &f) const { return engine()->underline_pos(f); }

    inline double line_width(const muse::draw::Font &f) const { return engine()->line_width(f); }

    inline double strike_out_pos(const muse::draw::Font &f) const { return engine()->strike_out_pos(f); }

    inline bool in_font(const muse::draw::Font &f, char32_t ucs4) const { return engine()->in_font(f, ucs4); }

    inline double horizontal_advance(const muse::draw::Font &f, const char32_t &ch) const { return engine()->horizontal_advance(f, ch); }

    inline double horizontal_advance(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->horizontal_advance(f, text);
    }

    inline muse::RectF bounding_rect(const muse::draw::Font &f, const char32_t &ch) const { return engine()->bounding_rect(f, ch); }

    inline muse::RectF bounding_rect(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->bounding_rect(f, text);
    }

    inline muse::RectF tight_bounding_rect(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->tight_bounding_rect(f, text);
    }

private:
    inline const muse::draw::FontsEngine *engine() const {
        owner_.check();
        if (!engine_) {
            loia::panic("Runtime font engine is not initialized");
        }
        return engine_->get();
    }

    const RuntimeFontsOwner &owner_;
    loia::Optional<loia::Arc<RuntimeCacheStore>> cache_store_;
    loia::Optional<loia::Box<muse::draw::FontsEngine>> engine_;
};
} // namespace music
