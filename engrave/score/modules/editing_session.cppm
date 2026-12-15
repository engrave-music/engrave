// SPDX-License-Identifier: GPL-3.0-only
module;
#include <loia/macros/assert.h>

export module engrave.engraving.editing:session;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;

export extern "C++" {

    namespace engrave::score {

    struct StyleValue {
        Sid id;
        PropertyValue value;
    };

    struct DetachedRoot {
        SourceHandle owner;
        loia::Variant<SourceHandle, Excerpt *> object;
    };

    void defer_root(EngravingObject &owner, decltype(DetachedRoot::object) object);

    void apply_property(EngravingObject &object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path);
    void apply_text_line_property(EngravingObject &object, const PropertyValue &value);
    void apply_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
    void apply_part_membership(Part &part, loia::usize index, bool adding);
    void apply_part_label(Part &part, Fraction tick, const loia::String &value, bool long_name);
    void apply_staff_membership(Staff &staff, staff_idx_t index, bool adding);
    void apply_staff_brackets(Staff &staff, loia::usize level, BracketType type, loia::usize span, bool adding);
    void apply_staff_tracks(Measure &measure, staff_idx_t first, staff_idx_t last, bool adding);
    bool style_value_refreshes_chords(Sid id);
    void apply_style_values(Score &score, loia::Span<const StyleValue> values);
    void apply_style_replacement(Score &score, const MStyle &style, bool overlap = false);

    void mutate_property(EngravingObject *object, Pid id, const PropertyValue &value, PropertyFlags flags = PropertyFlags::NOSTYLE,
                         bool reset_path = false);
    void mutate_style_values(Score &score, loia::Span<const StyleValue> values);
    void mutate_replace_style(Score &score, const MStyle &style, bool overlap = false);
    void mutate_bracket_property(BracketItem &item, Pid id, const PropertyValue &value, PropertyFlags flags);
    void mutate_text_line_property(EngravingObject &object, const PropertyValue &value);
    void mutate_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
    void mutate_add_element(EngravingItem *item);
    void mutate_remove_element(EngravingItem *item);
    void mutate_replace_element(EngravingItem *before, EngravingItem *after);
    void mutate_reparent_element(EngravingItem *item, EngravingItem *parent, staff_idx_t staff);
    void mutate_reparent_segment(Segment *item, Measure *parent, Fraction tick);
    void mutate_link_objects(EngravingObject *item, EngravingObject *peer);
    void mutate_unlink_object(EngravingObject *item);
    void mutate_add_mstaff(Measure *measure, staff_idx_t index);
    void mutate_remove_mstaff(Measure *measure, staff_idx_t index);
    void mutate_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding);
    void mutate_staff_brackets(Staff *staff, loia::usize level, BracketType type, loia::usize span, bool adding);
    void mutate_staff_membership(Staff *staff, staff_idx_t index, bool adding);
    void mutate_part_membership(Part *part, loia::usize index, bool adding);
    void mutate_part_label(Fraction tick, Part *part, const loia::String &value, bool long_name);
    void mutate_shared_origin(SharedPart *shared, Part *origin, bool connecting);
    void mutate_stave_sharing_state(SharedPart &part, const Fraction &tick, const AuthoredStaveSharingState *state);
    void mutate_excerpt_membership(Excerpt *excerpt, bool adding);
    void mutate_insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged = false);
    void mutate_insert_measures(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain,
                                bool move_staff_type_changes = true);
    void mutate_remove_measures(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes = true);
    void mutate_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);

    struct MutationSession {
        inline explicit MutationSession(MasterScore *master) : master_score_(master) {}

        ~MutationSession();
        void run(loia::FnRef<void()> func);
        void begin();
        void end(bool failed = false);
        void end_for_rollback();
        loia::Expected<void, loia::String> prepare_commit();
        loia::Expected<void, loia::String> commit_prepared();
        void cleanup_detached();

        inline bool is_active() const noexcept { return active_; }

        inline bool is_cleanup_deferred() const noexcept { return defer_cleanup_depth_ > 0; }

        loia::Vec<DetachedRoot> detached_roots;
        loia::Vec<MStaff> detached_mstaves;

    private:
        friend struct ScopedDeferCleanupDetached;

        MasterScore *master_score_;
        bool active_ = false;
        loia::u32 defer_cleanup_depth_ = 0;
    };

    struct ScopedDeferCleanupDetached {
        inline explicit ScopedDeferCleanupDetached(MutationSession *session) noexcept : session_(session) {
            if (session_) ++session_->defer_cleanup_depth_;
        }

        inline ~ScopedDeferCleanupDetached() noexcept {
            if (session_) {
                LOIA_DEBUG_ASSERT(session_->defer_cleanup_depth_ > 0);
                --session_->defer_cleanup_depth_;
            }
        }

        ScopedDeferCleanupDetached(const ScopedDeferCleanupDetached &) = delete;
        ScopedDeferCleanupDetached &operator=(const ScopedDeferCleanupDetached &) = delete;

    private:
        MutationSession *session_ = nullptr;
    };

    } // namespace engrave::score
} // extern "C++"

export namespace engrave::score {

void validate_element_add(EngravingItem &item);
void prepare_element_removal(EngravingItem &item);
void apply_element_add(EngravingItem &item);
void apply_element_remove(EngravingItem &item);
void apply_element_replace(EngravingItem &before, EngravingItem &after);
void apply_element_reparent(EngravingItem &item, EngravingItem &parent, track_idx_t track);
void apply_segment_reparent(Segment &segment, Measure &parent, Fraction tick);

struct EditStyle {
    static bool load_style(Score *score, engrave::base::io::IODevice &dev, bool ign = false, bool overlap = false);
};

struct EditVisibility {
    static void change_dots_visible(EngravingItem *owner, int count, bool visible);
    static void change_chord_child_visible(Chord *chord, AuthoredChildKey key, bool visible);
};

struct Reset {
    static void reset_all_positions(Score *score);
};

} // namespace engrave::score
