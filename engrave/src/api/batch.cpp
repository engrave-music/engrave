#include "engrave/src/api/batch.h"

#include <exception>
#include <new>

#include <loia/algo.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/state.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordrest.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tempotimeline.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/tie.h"
#include "engraving/editing/cmd.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/engravingproject.h"
#include "engraving/style/style.h"
#include "engraving/types/typesconv.h"
#include "global/types/text_ops.h"

namespace engrave {
Result<EditResult> Document::edit(const Batch &batch, loia::Optional<loia::u64> expected_revision) {
    return edit(batch, EditOptions{.expected_revision = expected_revision, .mode = EditMode::Prefix});
}

Result<EditResult> Document::edit(const Batch &batch, const EditOptions &options) {
    impl_->engine->check_thread();
    loia::Optional<Impl::RollbackSnapshot> rollback;
    loia::Optional<api::EditDeltaLog> delta_log;
    const auto attempt = [&]() -> Result<EditResult> {
        api::BatchGuard guard(*this);
        if (auto admitted = guard.admit(options.expected_revision); !admitted) return loia::Unexpected(admitted.error());
        auto steps = guard.prepare_batch(batch);
        if (!steps) return loia::Unexpected(steps.error());
        if (steps->empty() || options.mode == EditMode::Prefix) {
            if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
        } else if (options.mode == EditMode::Atomic) {
            if (impl_->revision == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
            auto &master = *impl_->project->master_score();
            if (master.source_revision() == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine failed: source revision exhausted"});
            if (guard.delta_rollback_eligible_) {
                if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
                delta_log.emplace();
                delta_log->source_revision = master.source_revision();
                delta_log->saved_revision = master.saved_revision();
                delta_log->document_revision = impl_->revision;
                guard.attach_delta_log(&*delta_log);
            } else {
                auto captured = impl_->capture_rollback_snapshot(options.cancelled);
                if (!captured) return loia::Unexpected(captured.error());
                rollback.emplace(loia::move(*captured));
            }
        }
        return guard.execute(loia::move(*steps), options.mode);
    };
    if (options.mode == EditMode::Prefix) return attempt();

    loia::Optional<Result<EditResult>> result;
    try {
        result.emplace(attempt());
    } catch (const std::exception &exception) {
        result.emplace(loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, exception.what()}));
    } catch (...) {
        result.emplace(loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine threw an unknown exception"}));
    }
    if (*result || (!rollback && !delta_log)) return loia::move(*result);

    // The guard, its closures and the registry diff must be gone before rollback
    // restores or replaces the DOM they reference.
    auto error = loia::move(result->error());
    if (delta_log) {
        try {
            delta_log->rollback(*impl_->project->master_score());
            impl_->revision = delta_log->document_revision;
            impl_->poisoned = false;
        } catch (const std::exception &rollback_error) {
            impl_->poisoned = true;
            error.poisoned = true;
            error.message += "; rollback failed: ";
            error.message += rollback_error.what();
            return loia::Unexpected(loia::move(error));
        } catch (...) {
            impl_->poisoned = true;
            error.poisoned = true;
            error.message += "; rollback failed: unknown exception";
            return loia::Unexpected(loia::move(error));
        }
    } else if (auto restored = impl_->restore_rollback_snapshot(*rollback); !restored) {
        impl_->poisoned = true;
        error.poisoned = true;
        error.message += "; rollback failed: ";
        error.message += restored.error().message;
        return loia::Unexpected(loia::move(error));
    }
    error.poisoned = false;
    error.applied_ops.clear();
    if (!error.op_index) return loia::Unexpected(loia::move(error));
    return EditResult{.rejection = BatchRejection{*error.op_index, loia::move(error)}, .revision = impl_->revision};
}

namespace api {
namespace {
using mu::engraving::EngravingObject;
using mu::engraving::MasterScore;
using mu::engraving::MScore;
using mu::engraving::MsError;
using mu::engraving::Note;
using mu::engraving::Tie;

bool engine_failed(const MasterScore &master) {
    const auto &state = master.cmd_state();
    return state.error != MsError::MS_NO_ERROR && !state.error_is_warning;
}

bool engine_warned(const MasterScore &master) {
    const auto &state = master.cmd_state();
    return state.error != MsError::MS_NO_ERROR && state.error_is_warning;
}

bool is_delta_eligible_text_type(mu::engraving::ElementType type) {
    using mu::engraving::ElementType;
    switch (type) {
        case ElementType::STAFF_TEXT:
        case ElementType::SYSTEM_TEXT:
        case ElementType::EXPRESSION:
        case ElementType::LYRICS:
        case ElementType::FINGERING:
        case ElementType::REHEARSAL_MARK:
        case ElementType::TEXT:
        case ElementType::PLAYTECH_ANNOTATION:
        case ElementType::STICKING:
        case ElementType::MEASURE_NUMBER:
        case ElementType::MMREST_RANGE:
        case ElementType::INSTRUMENT_NAME:
        case ElementType::PLAY_COUNT_TEXT:
        case ElementType::TRIPLET_FEEL:
        case ElementType::TAPPING_TEXT:
        case ElementType::STAVE_SHARING_LABEL: return true;
        default: return false;
    }
}

bool is_delta_eligible_pid(mu::engraving::Pid pid) {
    using mu::engraving::Pid;
    switch (pid) {
        case Pid::COLOR:
        case Pid::OFFSET:
        case Pid::AUTOPLACE:
        case Pid::MIN_DISTANCE:
        case Pid::Z:
        case Pid::LINE_WIDTH:
        case Pid::LINE_STYLE:
        case Pid::DASH_LINE_LEN:
        case Pid::DASH_GAP_LEN:
        case Pid::STEM_DIRECTION:
        case Pid::HEAD_TYPE:
        case Pid::MIRROR_HEAD:
        case Pid::DOT_POSITION:
        case Pid::ACCIDENTAL_BRACKET:
        case Pid::SMALL:
        case Pid::NO_STEM:
        case Pid::DIRECTION:
        case Pid::PLACEMENT:
        case Pid::SIZE_SPATIUM_DEPENDENT:
        case Pid::EXCLUDE_VERTICAL_ALIGN:
        case Pid::GHOST:
        case Pid::TUNING:
        case Pid::USER_VELOCITY:
        case Pid::VELO_TYPE:
        case Pid::PLAY:
        case Pid::FIXED:
        case Pid::FIXED_LINE:
        case Pid::HEAD_SCHEME:
        case Pid::CENT_OFFSET:
        case Pid::HIDE_GENERATED_PARENTHESES:
        case Pid::BEAM_MODE:
        case Pid::SHOW_STEM_SLASH:
        case Pid::COMBINE_VOICE:
        case Pid::ARTICULATION_ANCHOR:
        case Pid::ORNAMENT_STYLE:
        case Pid::DIAGONAL:
        case Pid::LINE_VISIBLE:
        case Pid::VISIBLE: return true;
        default: return false;
    }
}

bool is_delta_eligible_text_pid(mu::engraving::Pid pid) {
    using mu::engraving::Pid;
    switch (pid) {
        case Pid::TEXT:
        case Pid::FONT_FACE:
        case Pid::FONT_SIZE:
        case Pid::FONT_STYLE:
        case Pid::TEXT_LINE_SPACING:
        case Pid::ALIGN:
        case Pid::POSITION:
        case Pid::FRAME_TYPE:
        case Pid::FRAME_WIDTH:
        case Pid::FRAME_PADDING:
        case Pid::FRAME_ROUND:
        case Pid::FRAME_FG_COLOR:
        case Pid::FRAME_BG_COLOR:
        case Pid::CENTER_BETWEEN_STAVES:
        case Pid::COLOR:
        case Pid::OFFSET:
        case Pid::VISIBLE:
        case Pid::AUTOPLACE:
        case Pid::MIN_DISTANCE:
        case Pid::Z:
        case Pid::SIZE_SPATIUM_DEPENDENT:
        case Pid::EXCLUDE_VERTICAL_ALIGN:
        case Pid::DIRECTION:
        case Pid::PLACEMENT:
        case Pid::PLAY: return true;
        default: return false;
    }
}

bool is_excluded_type_pid_pair(mu::engraving::ElementType type, mu::engraving::Pid pid) {
    using mu::engraving::ElementType;
    using mu::engraving::Pid;
    switch (type) {
        case ElementType::CHORD:
            // Chord fans out VISIBLE (stem/hook/stem-slash/siblings), PLAY (notes/arpeggio/tremolos),
            // and COLOR (notes) onto child/sibling objects.
            return pid == Pid::VISIBLE || pid == Pid::PLAY || pid == Pid::COLOR;
        case ElementType::FRET_DIAGRAM:
            // FretDiagram fans out EXCLUDE_VERTICAL_ALIGN to its harmony and sibling annotations.
            return pid == Pid::EXCLUDE_VERTICAL_ALIGN;
        case ElementType::OTTAVA:
            // Ottava::set_property_impl(PLAY) calls staff()->update_ottava().
            return pid == Pid::PLAY;
        case ElementType::TUPLET:
            // Tuplet::set_property_impl(SIZE_SPATIUM_DEPENDENT) rescales authored_overrides PointF entries.
            return pid == Pid::SIZE_SPATIUM_DEPENDENT;
        case ElementType::PEDAL:
            // Pedal::set_property_impl(LINE_VISIBLE) mutates property_flags(END_TEXT).
            return pid == Pid::LINE_VISIBLE;
        case ElementType::LYRICS:
            // Lyrics::change_property(VISIBLE) propagates to separator(); PLACEMENT flags segment removal.
            return pid == Pid::VISIBLE || pid == Pid::PLACEMENT;
        case ElementType::EXPRESSION:
            // Expression has voice-assignment properties, so PLACEMENT rewrites DIRECTION.
            return pid == Pid::PLACEMENT;
        default: return false;
    }
}

bool has_non_local_property_side_effect(const EngravingObject &object, mu::engraving::Pid pid) {
    using mu::engraving::Pid;
    if (pid == Pid::PLACEMENT && object.is_engraving_item() &&
        mu::engraving::to_engraving_item(&object)->has_voice_assignment_properties()) {
        return true;
    }
    if (pid != Pid::VISIBLE && pid != Pid::SHOW_STEM_SLASH) return false;
    for (const EngravingObject *linked : object.link_list()) {
        if (!linked) continue;
        if (pid == Pid::VISIBLE && linked->is_engraving_item()) {
            const auto *item = mu::engraving::to_engraving_item(linked);
            if (item->left_paren() || item->right_paren()) return true;
            if (linked->is_note()) {
                const auto *note = mu::engraving::to_note(linked);
                if (note->chord() && note->chord()->find_note_parenthesis_info(note) != nullptr) return true;
            }
            if (linked->is_articulation_family() && mu::engraving::to_articulation(linked)->text() != nullptr) return true;
        } else if (pid == Pid::SHOW_STEM_SLASH && linked->is_chord()) {
            const auto *chord = mu::engraving::to_chord(linked);
            if (chord->note_type() != mu::engraving::NoteType::NORMAL &&
                (chord->beam() || (chord->has_layout_data() && chord->ldata()->rendered_beam.value_or(nullptr) != nullptr))) {
                return true;
            }
        }
    }
    return false;
}

bool is_automation_or_structural_target(const EngravingObject &object) {
    if (object.is_bracket_item()) return true;
    if (object.is_text_base() && !is_delta_eligible_text_type(object.type())) return true;
    using mu::engraving::ElementType;
    switch (object.type()) {
        case ElementType::AMBITUS:
        case ElementType::DYNAMIC:
        case ElementType::GUITAR_BEND:
        case ElementType::HAIRPIN:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::MEASURE_REPEAT:
        case ElementType::BREATH:
        case ElementType::LAYOUT_BREAK:
        case ElementType::FERMATA:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::PART:
        case ElementType::STAFF:
        case ElementType::STAFFTYPE_CHANGE:
        case ElementType::TEMPO_TEXT:
        case ElementType::TRILL:
        case ElementType::VIBRATO:
        case ElementType::VOLTA:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::MARKER:
        case ElementType::JUMP: return true;
        default: return false;
    }
}

bool is_delta_eligible_sid(mu::engraving::Sid sid) {
    using mu::engraving::Sid;
    if (sid == Sid::NOSTYLE || mu::engraving::style_value_refreshes_chords(sid)) return false;
    switch (sid) {
        case Sid::SPATIUM:
        case Sid::DEFAULTS_VERSION:
        case Sid::CREATE_MULTI_MEASURE_RESTS:
        case Sid::CONCERT_PITCH:
        case Sid::MUSICAL_SYMBOL_FONT:
        case Sid::CHORD_STYLE:
        case Sid::CHORDS_XML_FILE:
        case Sid::CHORD_STACKED_MODIFIER_MAG: return false;
        default: return true;
    }
}

loia::Optional<SegmentTrack> resolve_delta_segment_track(MasterScore &master, mu::engraving::Score *scoped_score, const Ref &ref) {
    if (const auto *relative = loia::get_if<RelativePosition>(&ref)) {
        auto &score = scoped_score ? *scoped_score : master;
        if (relative->measure.index < 0 || relative->staff < 0 || relative->voice < 0) return loia::nullopt;
        if (static_cast<loia::usize>(relative->staff) >= score.nstaves() ||
            static_cast<loia::usize>(relative->voice) >= mu::engraving::voices) {
            return loia::nullopt;
        }
        auto *measure = score.first_measure();
        for (loia::i32 i = 0; measure && i < relative->measure.index; ++i) measure = measure->next_measure();
        if (!measure) return loia::nullopt;
        const auto length = measure->ticks();
        if (relative->offset >= Fraction{length.numerator64(), length.denominator64()}) return loia::nullopt;
        const auto start = measure->tick();
        const auto onset = to_reduced_engine_fraction({start.numerator64(), start.denominator64()});
        const auto rel_off = to_reduced_engine_fraction(relative->offset);
        if (!onset || !rel_off) return loia::nullopt;
        const auto sum = *onset + *rel_off;
        const auto tick = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
        if (!tick) return loia::nullopt;
        auto *seg = measure->find_segment(mu::engraving::SegmentType::CHORD_REST, *tick);
        if (!seg) return loia::nullopt;
        return SegmentTrack{seg, mu::engraving::staff2track(relative->staff, relative->voice)};
    }
    if (const auto *address = loia::get_if<Address>(&ref)) {
        const auto *segment = loia::get_if<SegmentAddress>(address);
        if (!segment) return loia::nullopt;
        const auto measure = segment_measure(master, *segment);
        if (!measure || !*measure) return loia::nullopt;
        if (static_cast<loia::usize>(segment->staff) >= (*measure)->score()->nstaves()) return loia::nullopt;
        bool ambiguous = false;
        auto *seg = find_segment(**measure, *segment, &ambiguous);
        if (ambiguous || !seg) return loia::nullopt;
        return SegmentTrack{seg, mu::engraving::staff2track(segment->staff, segment->voice)};
    }
    return loia::nullopt;
}

bool linked_staff_segments_exist(const mu::engraving::Segment &segment, mu::engraving::track_idx_t track) {
    const auto *score = segment.score();
    const auto staff_idx = mu::engraving::track2staff(track);
    if (!score || staff_idx >= score->nstaves()) return false;
    const auto *ostaff = score->staff(staff_idx);
    if (!ostaff) return false;
    const auto tick = segment.tick();
    for (const mu::engraving::Staff *staff : ostaff->staff_list()) {
        if (!staff || staff == ostaff) continue;
        if (staff->rstaff() != ostaff->rstaff()) continue;
        const auto linked_track = ostaff->get_linked_track_in_staff(staff, track);
        if (linked_track == muse::nidx && mu::engraving::track2voice(track) != 0) continue;
        const auto *m = staff->score()->tick2measure(tick);
        if (!m || !m->find_segment(segment.segment_type(), tick)) return false;
    }
    return true;
}

bool system_text_segments_exist(MasterScore &master, const mu::engraving::Segment &segment) {
    const auto tick = segment.tick();
    for (const mu::engraving::Score *s : master.score_list()) {
        const auto *m = s ? s->tick2measure(tick) : nullptr;
        if (!m || !m->find_segment(mu::engraving::SegmentType::CHORD_REST, tick)) return false;
    }
    return true;
}

bool linked_chords_exist_for_articulation(const mu::engraving::Chord &chord) {
    const auto *ostaff = chord.staff();
    if (!ostaff) return false;
    const auto staves = ostaff->staff_list();
    if (staves.size() <= 1) return true;
    if (chord.is_grace()) return false;
    const auto *segment = chord.segment();
    if (!segment) return false;
    const auto tick = segment->tick();
    const auto strack = chord.track();
    for (const mu::engraving::Staff *staff : staves) {
        if (!staff || staff == ostaff) continue;
        const auto linked_track = ostaff->get_linked_track_in_staff(staff, strack);
        if (linked_track == muse::nidx) continue;
        const auto *m = staff->score()->tick2measure(tick);
        const auto *seg = m ? m->find_segment(mu::engraving::SegmentType::CHORD_REST, tick) : nullptr;
        if (!seg || !seg->element(linked_track) || !seg->element(linked_track)->is_chord_rest()) return false;
    }
    return true;
}

struct DeltaBatchClassification {
    bool delta_rollback = false;
    bool defer_leaf_semantics = false;
    bool defer_leaf_requires_delta = false;
};

DeltaBatchClassification classify_delta_batch(MasterScore &master, mu::engraving::Score *scoped_score, const Batch &batch) {
    if (batch.ops.empty()) return {};
    for (const auto *score : master.score_list()) {
        const auto &state = score->normalize_state;
        if (state.dirty || state.rebuild_midi_mapping || !state.includes_hidden_staves || score->need_update_ticks_and_time_sig_map())
            return {};
    }

    loia::Vec<loia::Optional<mu::engraving::ElementType>> created_types(batch.ops.size());
    bool requires_deferred_semantics = false;

    auto check_property_op = [&](loia::usize op_index, const Ref &ref, loia::StrView property) -> bool {
        const auto pid = pid_of(property);
        if (pid == mu::engraving::Pid::CENT_OFFSET) requires_deferred_semantics = true;
        if (const auto *made = loia::get_if<OpRef>(&ref)) {
            if (made->op >= op_index) return false;
            if (created_types[made->op].has_value() && made->item == 0) {
                const auto produced = *created_types[made->op];
                const bool pid_ok = is_delta_eligible_text_type(produced) ? is_delta_eligible_text_pid(pid) : is_delta_eligible_pid(pid);
                if (!pid_ok || is_excluded_type_pid_pair(produced, pid)) return false;
                return true;
            }
            // No element exists at this OpRef, so the step rejects cleanly before mutating.
            return is_delta_eligible_pid(pid) || is_delta_eligible_text_pid(pid);
        }
        const auto *id = loia::get_if<ElementId>(&ref);
        if (!id) return false;
        const auto found = resolve(master, *id);
        if (!found || !found->object) return false;
        const EngravingObject &obj = *found->object;
        if (is_automation_or_structural_target(obj) || obj.property_delegate(pid) != nullptr) return false;
        const bool pid_ok = is_delta_eligible_text_type(obj.type()) ? is_delta_eligible_text_pid(pid) : is_delta_eligible_pid(pid);
        if (!pid_ok || is_excluded_type_pid_pair(obj.type(), pid) || has_non_local_property_side_effect(obj, pid)) return false;
        return true;
    };

    loia::usize layout_break_ops = 0;
    for (loia::usize i = 0; i < batch.ops.size(); ++i) {
        const auto &op = batch.ops[i];
        if (const auto *set_prop = loia::get_if<SetProperty>(&op)) {
            if (!check_property_op(i, set_prop->target, set_prop->property)) return {};
        } else if (const auto *reset_prop = loia::get_if<ResetProperty>(&op)) {
            if (!check_property_op(i, reset_prop->target, reset_prop->property)) return {};
        } else if (const auto *set_style = loia::get_if<SetStyle>(&op)) {
            const auto sid = mu::engraving::MStyle::style_idx(muse::text_ops::from_utf8(set_style->style));
            if (!is_delta_eligible_sid(sid)) return {};
        } else if (const auto *brk = loia::get_if<SetLayoutBreak>(&op)) {
            if (++layout_break_ops > 1 || !brk->on || brk->kind == "section") return {};
            const auto *id = loia::get_if<ElementId>(&brk->measure);
            if (!id) return {};
            const auto found = resolve(master, *id);
            if (!found || !found->object || !found->object->is_measure_base()) return {};
            const auto *mb = mu::engraving::to_measure_base(found->object);
            if (mb->is_measure() && mu::engraving::to_measure(mb)->is_mm_rest()) mb = mu::engraving::to_measure(mb)->mm_rest_last();
            if (!mb) return {};
            for (const auto *item : mb->el()) {
                if (item && item->is_layout_break()) return {};
            }
        } else if (const auto *set_pitch = loia::get_if<SetPitch>(&op)) {
            requires_deferred_semantics = true;
            const auto *id = loia::get_if<ElementId>(&set_pitch->note);
            if (!id) return {};
            const auto found = resolve(master, *id);
            if (!found || !found->object || !found->object->is_note()) return {};
            const Note *note = mu::engraving::to_note(found->object);
            if (!note->chord() || !note->staff()) return {};
            for (const EngravingObject *linked : note->link_list()) {
                if (!linked || !linked->is_note()) continue;
                const Note *ln = mu::engraving::to_note(linked);
                if (!ln->chord() || !ln->staff()) return {};
                const auto tick = ln->chord()->tick();
                if (ln->staff()->is_tab_staff(tick) || ln->staff()->is_drum_staff(tick)) return {};
            }
        } else if (const auto *add = loia::get_if<Add>(&op)) {
            requires_deferred_semantics = true;
            const auto type = mu::engraving::TConv::from_xml(add->type, mu::engraving::ElementType::INVALID);
            if (type != mu::engraving::ElementType::ARTICULATION && type != mu::engraving::ElementType::STAFF_TEXT &&
                type != mu::engraving::ElementType::EXPRESSION) {
                return {};
            }
            for (const auto &[prop_name, _] : add->props) {
                const auto pid = pid_of(prop_name);
                const bool allowed = (type == mu::engraving::ElementType::ARTICULATION && pid == mu::engraving::Pid::SYMBOL) ||
                                     ((is_delta_eligible_text_type(type) ? is_delta_eligible_text_pid(pid) : is_delta_eligible_pid(pid)) &&
                                      !is_excluded_type_pid_pair(type, pid));
                if (!allowed) return {};
            }
            if (type == mu::engraving::ElementType::ARTICULATION) {
                if (const auto *id = loia::get_if<ElementId>(&add->anchor)) {
                    const auto found = resolve(master, *id);
                    if (!found || !found->object || !found->object->is_chord()) return {};
                    if (!linked_chords_exist_for_articulation(*mu::engraving::to_chord(found->object))) return {};
                } else if (loia::holds_alternative<RelativePosition>(add->anchor) || loia::holds_alternative<Address>(add->anchor)) {
                    if (const auto seg_track = resolve_delta_segment_track(master, scoped_score, add->anchor)) {
                        const auto *item = seg_track->segment->element(seg_track->track);
                        if (item && item->is_chord() && !linked_chords_exist_for_articulation(*mu::engraving::to_chord(item))) return {};
                    }
                } else if (!loia::holds_alternative<OpRef>(add->anchor)) {
                    return {};
                }
            } else {
                if (!loia::holds_alternative<RelativePosition>(add->anchor) && !loia::holds_alternative<Address>(add->anchor)) return {};
                if (const auto seg_track = resolve_delta_segment_track(master, scoped_score, add->anchor)) {
                    if (seg_track->segment->segment_type() == mu::engraving::SegmentType::CHORD_REST &&
                        !linked_staff_segments_exist(*seg_track->segment, seg_track->track)) {
                        return {};
                    }
                }
            }
            created_types[i] = type;
        } else if (const auto *add_text = loia::get_if<AddText>(&op)) {
            requires_deferred_semantics = true;
            const auto style = mu::engraving::TConv::from_xml(add_text->style, mu::engraving::TextStyleType::TEXT_TYPES);
            if (style != mu::engraving::TextStyleType::STAFF && style != mu::engraving::TextStyleType::SYSTEM) return {};
            const Ref at_ref = loia::visit([](const auto &value) -> Ref { return Ref{value}; }, add_text->at);
            if (const auto seg_track = resolve_delta_segment_track(master, scoped_score, at_ref)) {
                const auto *item = seg_track->segment->element(seg_track->track);
                if (item && item->is_chord_rest()) {
                    const bool segments_ready = style == mu::engraving::TextStyleType::STAFF ?
                                                    linked_staff_segments_exist(*seg_track->segment, seg_track->track) :
                                                    system_text_segments_exist(master, *seg_track->segment);
                    if (!segments_ready) return {};
                }
            }
            created_types[i] = style == mu::engraving::TextStyleType::STAFF ? mu::engraving::ElementType::STAFF_TEXT :
                                                                              mu::engraving::ElementType::SYSTEM_TEXT;
        } else {
            return {};
        }
    }
    if (requires_deferred_semantics && layout_break_ops > 0) return {};
    return {
        .delta_rollback = true, .defer_leaf_semantics = (layout_break_ops == 0), .defer_leaf_requires_delta = requires_deferred_semantics};
}

loia::String id_text(const EngravingObject &object) {
    return object.eid().is_valid() ? to_string(from_engine(object.eid())) : loia::String("(no id)");
}

// SetPitch moves only the note it names, so pairing a tie's ends is left to the
// rest of the batch. A tie still joining two pitches when the batch ends stays
// in the score, but MusicXML and 4.70 exports cannot keep it.
void warn_mismatched_ties(MasterScore &master, const loia::Vec<mu::engraving::SourceHandle> &notes, loia::Vec<Diagnostic> &out) {
    loia::Vec<const Tie *> reported;
    for (const auto handle : notes) {
        const EngravingObject *object = master.eid_register()->live_item(handle);
        if (!object || !object->is_note()) continue;
        const Note *note = mu::engraving::to_note(object);
        for (const Tie *tie : {note->tie_back(), note->tie_for()}) {
            if (!tie || !tie->start_note() || !tie->end_note() || tie->start_note()->ppitch() == tie->end_note()->ppitch()) continue;
            const bool duplicate = loia::any_of(reported.begin(), reported.end(), [&](const Tie *prev) {
                return prev == tie || (prev->has_links() && prev->link_group_id() == tie->link_group_id());
            });
            if (duplicate) continue;
            reported.push_back(tie);
            out.push_back({Severity::WARNING,
                           loia::format("tie {} now joins notes {} and {}, which have different pitches; MusicXML and 4.70 exports cannot "
                                        "keep it",
                                        id_text(*tie), id_text(*tie->start_note()), id_text(*tie->end_note()))});
        }
    }
}

template <class Op>
constexpr bool requires_master_score =
    loia::SameAs<Op, InsertMeasures> || loia::SameAs<Op, RemoveMeasures> || loia::SameAs<Op, AddPart> || loia::SameAs<Op, RemovePart> ||
    loia::SameAs<Op, GenerateExcerpts> || loia::SameAs<Op, SetTimeSig> || loia::SameAs<Op, SetRepeatBarlines>;

template <class T>
Result<T> in_field(Result<T> result, loia::StrView field) {
    if (result) return result;
    auto &error = result.error();
    error.message = loia::format("{}: {}", field, error.message);
    if (error.position && error.position->field.empty()) error.position->field = field;
    return result;
}

loia::Unexpected<Error> past_end(PositionError::Kind kind, loia::i32 index, loia::usize count, ErrorCode code) {
    loia::StrView noun;
    switch (kind) {
        case PositionError::Kind::MEASURE: noun = "measure"; break;
        case PositionError::Kind::STAFF: noun = "staff"; break;
        case PositionError::Kind::VOICE: noun = "voice"; break;
    }
    Error error{code, loia::format("the score has no {} at index {}", noun, index)};
    error.position = PositionError{kind, {}, index, count};
    return loia::Unexpected(loia::move(error));
}
} // namespace

// Entries in disjoint spans of measure rests read the edited rhythm directly.
// In an unlinked score with no spanning dependencies, accidental repair and
// ID publication can wait for commit.
bool can_defer_note_entry(const MasterScore &master, const Batch &batch) {
    if (batch.ops.size() < 2 || !master.excerpts().empty() || !master.spanner_map().map().empty() || (batch.scope && batch.scope->excerpt))
        return false;
    const auto &state = master.normalize_state;
    if (state.dirty || state.rebuild_midi_mapping || !state.includes_hidden_staves || master.need_update_ticks_and_time_sig_map())
        return false;
    for (const auto &op : batch.ops) {
        const auto *entry = loia::get_if<EnterNotes>(&op);
        if (!entry || !loia::holds_alternative<RelativePosition>(entry->at) || entry->pitches.size() != 1) return false;
    }
    for (const auto *staff : master.staves())
        if (staff->has_links()) return false;

    loia::Vec<const mu::engraving::Measure *> measures;
    for (auto *measure = master.first_measure(); measure; measure = measure->next_measure()) {
        if (measure->repeat_start() || measure->repeat_end()) return false;
        measures.push_back(measure);
        for (const auto &segment : measure->segments()) {
            if (!segment.is_chord_rest_type()) continue;
            for (const auto *item : segment.elist()) {
                if (!item) continue;
                if (!item->is_rest() && !item->is_chord()) return false;
                const auto *rhythm = mu::engraving::to_chord_rest(item);
                if (rhythm->tuplet() || !rhythm->lyrics().empty() || rhythm->staff_move() || rhythm->stored_staff_move()) return false;
                if (!item->is_chord()) continue;
                const auto *chord = mu::engraving::to_chord(item);
                if (chord->tremolo_two_chord() || !chord->grace_notes().empty()) return false;
                for (const auto *note : chord->notes())
                    if (note->tie_for() || note->tie_back() || !note->spanner_for().empty() || !note->spanner_back().empty()) return false;
            }
        }
    }

    struct EntrySpan {
        int staff;
        loia::i32 measure;
        Fraction begin;
        Fraction end;
    };

    loia::Vec<EntrySpan> spans;
    spans.reserve(batch.ops.size());
    for (const auto &op : batch.ops) {
        const auto &entry = loia::get<EnterNotes>(op);
        const auto &at = loia::get<RelativePosition>(entry.at);
        if (at.measure.index < 0 || static_cast<loia::usize>(at.measure.index) >= measures.size() || at.staff < 0 ||
            static_cast<loia::usize>(at.staff) >= master.nstaves() || at.voice != 0 || at.offset.num < 0 || entry.duration.num <= 0)
            return false;
        const auto *measure = measures[at.measure.index];
        const auto offset = to_reduced_engine_fraction(at.offset);
        const auto length = to_reduced_engine_fraction(entry.duration);
        const auto onset = to_reduced_engine_fraction({measure->tick().numerator64(), measure->tick().denominator64()});
        const auto measure_length = to_reduced_engine_fraction({measure->ticks().numerator64(), measure->ticks().denominator64()});
        if (!offset || !length || !onset || !measure_length) return false;
        // Two reduced int-sized fractions add without overflowing 64-bit intermediates.
        const auto raw_rel_end = *offset + *length;
        const auto rel_end = to_reduced_engine_fraction({raw_rel_end.numerator64(), raw_rel_end.denominator64()});
        if (!rel_end || Fraction{rel_end->numerator64(), rel_end->denominator64()} >
                            Fraction{measure_length->numerator64(), measure_length->denominator64()})
            return false;
        const auto duration = mu::engraving::TDuration(*length, true);
        if (!duration.is_valid() || duration.is_measure() || duration.fraction() != *length) return false;
        const auto raw_start = *onset + *offset;
        const auto start = to_reduced_engine_fraction({raw_start.numerator64(), raw_start.denominator64()});
        if (!start) return false;
        const auto raw_abs_end = *start + *length;
        const auto abs_end = to_reduced_engine_fraction({raw_abs_end.numerator64(), raw_abs_end.denominator64()});
        if (!abs_end) return false;
        const auto *staff = master.staff(at.staff);
        if (staff->time_stretch(*start) != mu::engraving::Fraction(1, 1)) return false;
        const auto track = mu::engraving::staff2track(at.staff, 0);
        const auto *rest = measure->find_chord_rest(measure->tick(), track);
        if (!rest || !rest->is_rest() || !rest->is_full_measure_rest()) return false;
        const auto rest_end = rest->end_tick();
        if (Fraction{rest_end.numerator64(), rest_end.denominator64()} < Fraction{abs_end->numerator64(), abs_end->denominator64()})
            return false;
        spans.push_back({at.staff,
                         at.measure.index,
                         {offset->numerator64(), offset->denominator64()},
                         {rel_end->numerator64(), rel_end->denominator64()}});
    }
    loia::sort(spans.begin(), spans.end(), [](const EntrySpan &a, const EntrySpan &b) noexcept {
        if (a.staff != b.staff) return a.staff < b.staff;
        if (a.measure != b.measure) return a.measure < b.measure;
        return a.begin < b.begin;
    });
    for (loia::usize i = 1; i < spans.size(); ++i)
        if (spans[i - 1].staff == spans[i].staff && spans[i - 1].measure == spans[i].measure && spans[i - 1].end > spans[i].begin)
            return false;
    return true;
}

Result<Target> EditContext::target(const Ref &ref, loia::StrView field, Selector selector) const {
    const auto prepare = [&]() -> Result<Target> {
        if (const auto *made = loia::get_if<OpRef>(&ref)) {
            if (made->op >= op_) {
                return fail(ErrorCode::INVALID_ARGUMENT,
                            loia::format("an OpRef names operation {}, which does not run before this one", made->op));
            }
            return Target{*made, field};
        }
        if (const auto *index = loia::get_if<MeasureIndex>(&ref)) {
            if (selector != Selector::MEASURE) return fail(ErrorCode::INVALID_ARGUMENT, "a measure index is not accepted here");
            if (index->index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the measure index must be nonnegative");
            return Target{*index, field};
        }
        if (const auto *index = loia::get_if<StaffIndex>(&ref)) {
            if (selector != Selector::STAFF) return fail(ErrorCode::INVALID_ARGUMENT, "a staff index is not accepted here");
            if (index->index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            return Target{*index, field};
        }
        if (const auto *position = loia::get_if<RelativePosition>(&ref)) {
            if (selector != Selector::POSITION) return fail(ErrorCode::INVALID_ARGUMENT, "a relative position is not accepted here");
            if (position->measure.index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the measure index must be nonnegative");
            if (position->staff < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            if (position->voice < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the voice index must be nonnegative");
            if (position->offset.num < 0 || !to_reduced_engine_fraction(position->offset))
                return fail(ErrorCode::INVALID_ARGUMENT, "offset must be a nonnegative fraction representable by the engine");
            return Target{*position, field};
        }
        if (const auto *address = loia::get_if<Address>(&ref)) {
            if (selector == Selector::MEASURE || selector == Selector::STAFF)
                return fail(ErrorCode::INVALID_ARGUMENT, "an address cannot name a measure or staff");
            const auto *segment = loia::get_if<SegmentAddress>(address);
            if (!segment) {
                if (const auto *spanner_segment = loia::get_if<SpannerSegmentAddress>(address)) {
                    const auto spanner = resolve(master_, spanner_segment->spanner);
                    if (!spanner) return loia::Unexpected(spanner.error());
                    if (!spanner->object->is_spanner())
                        return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
                    if (auto *score = spanner->object->score()) score->ensure_layout();
                    const auto found = resolve_spanner_segment(master_, *spanner_segment);
                    if (!found) return loia::Unexpected(found.error());
                } else {
                    const auto found = resolve(master_, *address);
                    if (!found) return loia::Unexpected(found.error());
                }
                return fail(ErrorCode::INVALID_ARGUMENT, "layout builds this element; it cannot be edited");
            }
            if (auto valid = validate_segment_address(*segment); !valid) return loia::Unexpected(valid.error());
            if (segment->staff < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            if (segment->voice < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the voice index must be nonnegative");
            if (static_cast<loia::usize>(segment->voice) >= mu::engraving::voices)
                return past_end(PositionError::Kind::VOICE, segment->voice, mu::engraving::voices, ErrorCode::INVALID_ARGUMENT);
            const auto measure = segment_measure(master_, *segment);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            return Target{*segment, field};
        }
        const auto id = loia::get<ElementId>(ref);
        const auto found = resolve(master_, id);
        if (!found) return loia::Unexpected(found.error());
        if (auto allowed = check_scope(*found->object); !allowed) return loia::Unexpected(allowed.error());
        return Target{id, field, found->object, epoch_, master_.eid_register()->handle_of(found->object)};
    };
    return in_field(prepare(), field);
}

Result<Target> EditContext::position_target(const EditAddress &at, bool chord_rest_only) const {
    if (const auto *relative = loia::get_if<RelativePosition>(&at)) return target(*relative, "at", Selector::POSITION);
    const auto &address = loia::get<Address>(at);
    const auto *segment = loia::get_if<SegmentAddress>(&address);
    if (!segment || (chord_rest_only && segment->kind != "ChordRest"))
        return fail(ErrorCode::INVALID_ARGUMENT,
                    chord_rest_only ? "at: a ChordRest segment address is required" : "at: a segment address is required");
    return target(address, "at");
}

Result<Target> EditContext::position_target(const EntryAddress &at) const {
    return loia::visit([this](const auto &value) { return position_target(EditAddress{value}, true); }, at);
}

Result<void> EditContext::check_scope(const EngravingObject &object) const {
    if (scoped_score_ && object.score() != scoped_score_)
        return fail(ErrorCode::INVALID_ARGUMENT, "the operand belongs to a different score than the batch scope");
    return {};
}

Result<mu::engraving::Measure *> EditContext::measure_at(MeasureIndex index) const {
    auto &score = scoped_score_ ? *scoped_score_ : master_;
    auto *measure = score.first_measure();
    for (loia::i32 i = 0; measure && i < index.index; ++i) measure = measure->next_measure();
    if (measure) return measure;
    return past_end(PositionError::Kind::MEASURE, index.index, score.nmeasures(), ErrorCode::EDIT_REJECTED);
}

Result<Position> EditContext::position(const Target &target) const {
    const auto locate = [&]() -> Result<Position> {
        if (const auto *address = loia::get_if<SegmentAddress>(&target.ref)) {
            const auto measure = segment_measure(master_, *address);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            if ((*measure)->score()->read_only() || id_class(**measure) == IdClass::LAYOUT)
                return fail(ErrorCode::INVALID_ARGUMENT, "the measure cannot be edited");
            if (const auto staves = (*measure)->score()->nstaves(); static_cast<loia::usize>(address->staff) >= staves)
                return past_end(PositionError::Kind::STAFF, address->staff, staves, ErrorCode::INVALID_ARGUMENT);
            return Position{*address, *measure};
        }

        const auto &relative = loia::get<RelativePosition>(target.ref);
        const auto measure = measure_at(relative.measure);
        if (!measure) return loia::Unexpected(measure.error());
        if (const auto staves = (*measure)->score()->nstaves(); static_cast<loia::usize>(relative.staff) >= staves)
            return past_end(PositionError::Kind::STAFF, relative.staff, staves, ErrorCode::EDIT_REJECTED);
        if (static_cast<loia::usize>(relative.voice) >= mu::engraving::voices)
            return past_end(PositionError::Kind::VOICE, relative.voice, mu::engraving::voices, ErrorCode::EDIT_REJECTED);
        const auto length = (*measure)->ticks();
        if (relative.offset >= Fraction{length.numerator64(), length.denominator64()})
            return fail(ErrorCode::EDIT_REJECTED, "offset must fall within the measure's duration");
        const auto start = (*measure)->tick();
        const auto onset = to_reduced_engine_fraction({start.numerator64(), start.denominator64()});
        if (!onset) return fail(ErrorCode::EDIT_REJECTED, "the measure's tick cannot be represented by the engine");
        // Two reduced int-sized fractions can be added with the engine's 64-bit intermediates.
        const auto sum = *onset + *to_reduced_engine_fraction(relative.offset);
        const auto tick = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
        if (!tick) return fail(ErrorCode::EDIT_REJECTED, "offset produces an unrepresentable score tick");
        return Position{
            {from_engine((*measure)->eid()), relative.staff, relative.voice, {tick->numerator64(), tick->denominator64()}, "ChordRest"},
            *measure};
    };
    return in_field(locate(), target.field);
}

Result<mu::engraving::Segment *> EditContext::segment(const Position &position, const Target &target, bool allow_missing) const {
    const auto locate = [&]() -> Result<mu::engraving::Segment *> {
        const bool relative = loia::holds_alternative<RelativePosition>(target.ref);
        bool ambiguous = false;
        auto *segment = find_segment(*position.measure, position.address, &ambiguous);
        if (ambiguous)
            return fail(ErrorCode::EDIT_REJECTED, loia::format("more than one {} segment matches this onset", position.address.kind));
        if (!segment) {
            if (allow_missing) return nullptr;
            auto error = missing_segment(position.address);
            if (relative) error.code = ErrorCode::EDIT_REJECTED;
            return loia::Unexpected(loia::move(error));
        }
        if (id_class(*segment) == IdClass::LAYOUT)
            return fail(ErrorCode::INVALID_ARGUMENT, "layout builds this element; it cannot be edited");
        return segment;
    };
    return in_field(locate(), target.field);
}

Result<SegmentTrack> EditContext::segment_track(const Target &target) const {
    const auto at = position(target);
    if (!at) return loia::Unexpected(at.error());
    const auto found = segment(*at, target);
    if (!found) return loia::Unexpected(found.error());
    return SegmentTrack{*found, mu::engraving::staff2track(at->address.staff, at->address.voice)};
}

Result<mu::engraving::ChordRest *> EditContext::chord_rest_at(const Target &target) const {
    EngravingObject *item = nullptr;
    if (target.is_position()) {
        const auto at = segment_track(target);
        if (!at) return loia::Unexpected(at.error());
        item = at->segment->element(at->track);
    } else {
        const auto found = object(target);
        if (!found) return loia::Unexpected(found.error());
        item = *found;
        if (item->is_note()) item = mu::engraving::to_note(item)->chord();
    }
    if (item && item->is_chord_rest()) return mu::engraving::to_chord_rest(item);
    const auto code = target.is_position() ? ErrorCode::EDIT_REJECTED : ErrorCode::INVALID_ARGUMENT;
    return fail(code, loia::format("{}: a chord or rest is required at the requested position", target.field));
}

Result<EngravingObject *> EditContext::object(const Target &target) const {
    if (target.is_position()) {
        const auto found = segment_track(target);
        if (!found) return loia::Unexpected(found.error());
        return found->segment;
    }
    const auto locate = [&]() -> Result<EngravingObject *> {
        if (const auto *measure = loia::get_if<MeasureIndex>(&target.ref)) {
            const auto found = measure_at(*measure);
            if (!found) return loia::Unexpected(found.error());
            return *found;
        }
        if (const auto *staff = loia::get_if<StaffIndex>(&target.ref)) {
            auto &score = scoped_score_ ? *scoped_score_ : master_;
            if (static_cast<loia::usize>(staff->index) >= score.nstaves())
                return past_end(PositionError::Kind::STAFF, staff->index, score.nstaves(), ErrorCode::EDIT_REJECTED);
            return score.staff(staff->index);
        }
        if (const auto *made = loia::get_if<OpRef>(&target.ref)) {
            const auto &list = created_[made->op];
            if (made->item >= list.size()) {
                return fail(ErrorCode::INVALID_ARGUMENT,
                            loia::format("operation {} created {} element(s), not {}", made->op, list.size(), made->item + 1));
            }
            EngravingObject *object = master_.eid_register()->live_item(list[made->item]);
            if (!object) {
                return fail(ErrorCode::STALE_HANDLE,
                            loia::format("element {} of operation {} is no longer part of the score", made->item, made->op));
            }
            return object;
        }
        if (target.epoch == epoch_) {
            if (auto *object = master_.eid_register()->live_item(target.handle)) return object;
            return fail(ErrorCode::STALE_HANDLE, "the prepared source element is no longer live");
        }
        const auto again = resolve(master_, loia::get<ElementId>(target.ref));
        if (!again) return loia::Unexpected(again.error());
        return again->object;
    };
    auto found = locate();
    if (found) {
        if (auto allowed = check_scope(**found); !allowed) found = loia::Unexpected(allowed.error());
    }
    return in_field(loia::move(found), target.field);
}

Result<ScoreSel> EditContext::style_selection(const loia::Optional<ScoreSel> &selection) const {
    if (scope_ && selection && selection->excerpt != scope_->excerpt)
        return fail(ErrorCode::INVALID_ARGUMENT, "score: the style selection conflicts with the batch scope");
    return selection ? *selection : scope_.value_or(ScoreSel{});
}

Result<mu::engraving::Score *> EditContext::score(const ScoreSel &selection) const {
    auto selected = select_score(master_, selection);
    if (!selected) return selected;
    if (selection.excerpt && (*selected)->is_master()) return fail(ErrorCode::INVALID_ARGUMENT, "the selection must identify an excerpt");
    if ((*selected)->read_only()) return fail(ErrorCode::INVALID_ARGUMENT, "the selected score is read-only");
    return selected;
}

void EditContext::created(EngravingObject *object) {
    created_[op_].push_back(object ? master_.eid_register()->enroll(*object) : mu::engraving::SourceHandle{});
}

void EditContext::repitched(EngravingObject &note) { repitched_.push_back(master_.eid_register()->enroll(note)); }

void EditContext::prepare_semantics() {
    bool pending = false;
    for (auto *score : master_.score_list()) {
        const auto &state = score->normalize_state;
        pending |=
            state.dirty || state.rebuild_midi_mapping || !state.includes_hidden_staves || score->need_update_ticks_and_time_sig_map();
    }
    if (!pending) return;
    mu::engraving::normalize_document(master_, {.include_hidden_staves = true});
    // Repairs can add/remove semantic children or change direct source anchors,
    // so earlier targets must be resolved again.
    ++epoch_;
    assign_missing_ids(master_);
}

BatchGuard::BatchGuard(Document &document) : document_(document), context_(*DocumentAccess::impl(document).project->master_score()) {}

Result<void> BatchGuard::admit(loia::Optional<loia::u64> expected_revision) const {
    const auto &document = DocumentAccess::impl(document_);
    if (document.poisoned) return fail(ErrorCode::POISONED, "restore_checkpoint or reopen the document before editing");
    if (expected_revision && *expected_revision != document.revision)
        return fail(ErrorCode::REVISION_CONFLICT,
                    loia::format("the document is at revision {}, not {}", document.revision, *expected_revision));
    const auto &master = context_.master();
    if (master.read_only() || master.cmd_state().locked() || master.mutation_session()->is_active())
        return fail(ErrorCode::EDIT_REJECTED, "the score cannot be edited now");
    return {};
}

Result<loia::Vec<Step>> BatchGuard::prepare_batch(const Batch &batch) {
    context_.scope_ = batch.scope;
    if (batch.scope) {
        auto selected = in_field(context_.score(*batch.scope), "scope");
        if (!selected) return loia::Unexpected(selected.error());
        context_.scoped_score_ = *selected;
    }
    context_.created_.clear();
    context_.created_.resize(batch.ops.size());
    loia::Vec<Step> steps;
    steps.reserve(batch.ops.size());
    for (loia::usize i = 0; i < batch.ops.size(); ++i) {
        context_.op_ = i;
        auto step = loia::visit(
            [this](const auto &op) -> Result<Step> {
                using Operation = loia::remove_cvref_t<decltype(op)>;
                if constexpr (requires_master_score<Operation>) {
                    if (context_.scope_ && context_.scope_->excerpt)
                        return fail(ErrorCode::INVALID_ARGUMENT, "scope: this operation requires the master score");
                }
                return prepare(context_, op);
            },
            batch.ops[i]);
        if (!step) {
            auto error = loia::move(step.error());
            error.op_index = i;
            return loia::Unexpected(loia::move(error));
        }
        steps.push_back(loia::move(*step));
    }
    defer_note_entry_ = can_defer_note_entry(context_.master(), batch);
    const auto delta = classify_delta_batch(context_.master(), context_.scoped_score_, batch);
    delta_rollback_eligible_ = delta.delta_rollback;
    defer_leaf_semantics_ = delta.defer_leaf_semantics;
    defer_leaf_requires_delta_ = delta.defer_leaf_requires_delta;
    return steps;
}

static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::PropertyDelta> &&
              loia::is_nothrow_move_constructible_v<EditDeltaLog::PropertyDelta>);
static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::TextPropertyDelta> &&
              loia::is_nothrow_move_constructible_v<EditDeltaLog::TextPropertyDelta>);
static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::PitchDelta> && loia::is_nothrow_move_constructible_v<EditDeltaLog::PitchDelta>);
static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::AddedItemDelta> &&
              loia::is_nothrow_move_constructible_v<EditDeltaLog::AddedItemDelta>);
static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::StyleDelta> && loia::is_nothrow_move_constructible_v<EditDeltaLog::StyleDelta>);
static_assert(loia::is_nothrow_destructible_v<EditDeltaLog::AddedBreakDelta> &&
              loia::is_nothrow_move_constructible_v<EditDeltaLog::AddedBreakDelta>);

void EditDeltaLog::record_property(MasterScore &master, EngravingObject &target, mu::engraving::Pid pid) {
    loia::Vec<EngravingObject *> affected;
    auto push_unique = [&](EngravingObject *obj) {
        if (!obj) return;
        if (loia::find(affected.begin(), affected.end(), obj) == affected.end()) affected.push_back(obj);
    };
    push_unique(&target);
    for (EngravingObject *linked : target.link_list_for_property_propagation()) push_unique(linked);
    if (target.is_engraving_item()) {
        auto *item = mu::engraving::to_engraving_item(&target);
        for (auto *origin : item->origin_items()) push_unique(origin);
        if (auto *shared = item->shared_item()) push_unique(shared);
    }
    const bool is_text_or_format = pid == mu::engraving::Pid::TEXT || pid == mu::engraving::Pid::FONT_FACE ||
                                   pid == mu::engraving::Pid::FONT_SIZE || pid == mu::engraving::Pid::FONT_STYLE;
    auto capture_property = [](const EngravingObject &obj, mu::engraving::Pid prop) {
        if (prop == mu::engraving::Pid::AUTOPLACE && obj.is_engraving_item()) {
            return mu::engraving::PropertyValue(!mu::engraving::to_engraving_item(&obj)->flag(mu::engraving::ElementFlag::NO_AUTOPLACE));
        }
        return obj.get_property(prop);
    };
    for (EngravingObject *obj : affected) {
        if (is_delta_eligible_text_type(obj->type())) {
            auto *text = static_cast<mu::engraving::TextBase *>(obj);
            TextPropertyDelta delta;
            delta.handle = master.eid_register()->enroll(*obj);
            delta.pid = pid;
            if (!is_text_or_format) delta.old_value = capture_property(*obj, pid);
            delta.old_flags = obj->property_flags(pid);
            delta.old_xml_text = text->xml_text();
            delta.old_text_flags = obj->property_flags(mu::engraving::Pid::TEXT);
            delta.old_font_family = text->family();
            delta.old_font_size = text->size();
            delta.old_font_style = text->font_style();
            delta.old_frame_color = text->frame_color();
            delta.old_frame_color_flags = obj->property_flags(mu::engraving::Pid::FRAME_FG_COLOR);
            delta.old_generated = obj->get_property(mu::engraving::Pid::GENERATED).to_bool();
            delta.old_pos_linked = text->is_position_linked_to_master();
            delta.old_app_linked = text->is_appearance_linked_to_master();
            delta.old_text_linked = text->is_text_linked_to_master();
            entries.push_back(loia::move(delta));
            continue;
        }
        PropertyDelta delta;
        delta.handle = master.eid_register()->enroll(*obj);
        delta.pid = pid;
        delta.old_value = capture_property(*obj, pid);
        delta.old_flags = obj->property_flags(pid);
        if (obj->is_engraving_item()) {
            const auto *item = mu::engraving::to_engraving_item(obj);
            delta.is_item = true;
            delta.old_generated = obj->get_property(mu::engraving::Pid::GENERATED).to_bool();
            delta.old_pos_linked = item->is_position_linked_to_master();
            delta.old_app_linked = item->is_appearance_linked_to_master();
        }
        entries.push_back(loia::move(delta));
    }
}

void EditDeltaLog::record_pitch(MasterScore &master, mu::engraving::Note &target) {
    for (EngravingObject *linked : target.link_list()) {
        if (!linked || !linked->is_note()) continue;
        auto *note = mu::engraving::to_note(linked);
        entries.push_back(PitchDelta{master.eid_register()->enroll(*note), note->pitch(), note->tpc1(), note->tpc2()});
    }
}

void EditDeltaLog::record_added_item(MasterScore &master, mu::engraving::EngravingItem &created) {
    AddedItemDelta delta;
    for (EngravingObject *linked : created.link_list()) {
        if (!linked || !linked->is_engraving_item()) continue;
        delta.handles.push_back(master.eid_register()->enroll(*linked));
    }
    entries.push_back(loia::move(delta));
}

void EditDeltaLog::record_style(MasterScore &master, mu::engraving::Score &score, mu::engraving::Sid sid) {
    entries.push_back(StyleDelta{master.eid_register()->enroll(score), sid,
                                 score.style().has_explicit_value(sid) ? score.style().style_v(sid) : mu::engraving::PropertyValue{}});
}

void EditDeltaLog::record_added_break(MasterScore &master, mu::engraving::MeasureBase &measure, mu::engraving::EngravingItem &added) {
    entries.push_back(AddedBreakDelta{master.eid_register()->enroll(measure), master.eid_register()->enroll(added)});
}

void EditDeltaLog::rollback(MasterScore &master) {
    loia::Vec<mu::engraving::Score *> style_scores;
    bool broke_automation = false;
    for (loia::usize idx = entries.size(); idx > 0; --idx) {
        loia::visit(
            [&](const auto &entry) {
                using T = loia::decay_t<decltype(entry)>;
                if constexpr (loia::SameAs<T, PropertyDelta>) {
                    auto *obj = master.eid_register()->live_item(entry.handle);
                    if (!obj) return;
                    obj->set_property(entry.pid, entry.old_value);
                    obj->set_property_flags(entry.pid, entry.old_flags);
                    if (entry.is_item) {
                        auto *item = mu::engraving::to_engraving_item(obj);
                        item->set_generated(entry.old_generated);
                        item->set_position_linked_to_master(entry.old_pos_linked);
                        item->set_appearance_linked_to_master(entry.old_app_linked);
                        item->trigger_layout();
                    }
                } else if constexpr (loia::SameAs<T, TextPropertyDelta>) {
                    auto *obj = master.eid_register()->live_item(entry.handle);
                    if (!obj || !is_delta_eligible_text_type(obj->type())) return;
                    auto *text = static_cast<mu::engraving::TextBase *>(obj);
                    const bool is_text_or_format = entry.pid == mu::engraving::Pid::TEXT || entry.pid == mu::engraving::Pid::FONT_FACE ||
                                                   entry.pid == mu::engraving::Pid::FONT_SIZE ||
                                                   entry.pid == mu::engraving::Pid::FONT_STYLE;
                    if (!is_text_or_format) {
                        text->set_property(entry.pid, entry.old_value);
                    }
                    text->set_property_flags(entry.pid, entry.old_flags);
                    // Restore frame_color after Pid::COLOR because TextBase couples frame_color when color == frame_color.
                    text->set_frame_color(entry.old_frame_color);
                    text->set_property_flags(mu::engraving::Pid::FRAME_FG_COLOR, entry.old_frame_color_flags);
                    if (is_text_or_format) {
                        // Clear xml_text before restoring base_format_ so set_output_format updates base_format_ directly
                        // without rewriting markup, then bypass MMRestRange::set_xml_text via set_xml_text_impl.
                        text->set_xml_text_impl(loia::String());
                        text->set_family(entry.old_font_family);
                        text->set_size(entry.old_font_size);
                        text->set_font_style(entry.old_font_style);
                        text->set_xml_text_impl(entry.old_xml_text);
                        text->set_property_flags(mu::engraving::Pid::TEXT, entry.old_text_flags);
                    }
                    text->set_generated(entry.old_generated);
                    text->set_position_linked_to_master(entry.old_pos_linked);
                    text->set_appearance_linked_to_master(entry.old_app_linked);
                    text->set_text_linked_to_master(entry.old_text_linked);
                    text->trigger_layout();
                } else if constexpr (loia::SameAs<T, PitchDelta>) {
                    auto *obj = master.eid_register()->live_item(entry.handle);
                    if (!obj || !obj->is_note()) return;
                    auto *note = mu::engraving::to_note(obj);
                    note->set_pitch(entry.old_pitch, entry.old_tpc1, entry.old_tpc2);
                    note->trigger_layout();
                } else if constexpr (loia::SameAs<T, AddedItemDelta>) {
                    for (const auto handle : entry.handles) {
                        auto *obj = master.eid_register()->live_item(handle);
                        if (!obj || !obj->is_engraving_item()) continue;
                        auto *item = mu::engraving::to_engraving_item(obj);
                        auto *parent = item->ownership_parent_item();
                        mu::engraving::EngravingItem::disconnect_shared_tree(item);
                        item->score()->remove_element(item);
                        item->unlink();
                        delete item;
                        if (parent) parent->trigger_layout();
                    }
                } else if constexpr (loia::SameAs<T, StyleDelta>) {
                    auto *obj = master.eid_register()->live_item(entry.score_handle);
                    if (!obj || !obj->is_score()) return;
                    auto *score = mu::engraving::to_score(obj);
                    if (entry.old_value.is_valid())
                        score->style().set(entry.sid, entry.old_value);
                    else
                        score->style().clear(entry.sid);
                    if (loia::find(style_scores.begin(), style_scores.end(), score) == style_scores.end()) style_scores.push_back(score);
                } else if constexpr (loia::SameAs<T, AddedBreakDelta>) {
                    if (auto *lb_obj = master.eid_register()->live_item(entry.break_handle); lb_obj && lb_obj->is_engraving_item()) {
                        auto *lb = mu::engraving::to_engraving_item(lb_obj);
                        lb->score()->remove_element(lb);
                        delete lb;
                        broke_automation = true;
                    }
                    if (auto *mb_obj = master.eid_register()->live_item(entry.measure_handle); mb_obj && mb_obj->is_engraving_item())
                        mu::engraving::to_engraving_item(mb_obj)->trigger_layout();
                }
            },
            entries[idx - 1]);
    }
    for (auto *score : style_scores) score->style_changed();
    for (auto *score : master.score_list()) score->invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    mu::engraving::normalize_document(master, {.include_hidden_staves = true});
    if (broke_automation) master.init_automation();
    master.restore_source_revisions(source_revision, saved_revision);
    master.invalidate_repeat_list();
    master.cmd_state().reset();
}

Result<EditResult> BatchGuard::run(loia::Vec<Step> steps) {
    if (auto admitted = admit({}); !admitted) return loia::Unexpected(admitted.error());
    context_.created_.clear();
    context_.created_.resize(steps.size());
    return execute(loia::move(steps), EditMode::Prefix);
}

Result<EditResult> BatchGuard::execute(loia::Vec<Step> steps, EditMode mode) {
    auto &document = DocumentAccess::impl(document_);
    EditResult result{.revision = document.revision};
    if (steps.empty()) return result;
    if (document.revision == loia::max_value<loia::u64>()) return fail(ErrorCode::RESOURCE_LIMIT, "document revision exhausted");
    auto &master = context_.master();
    auto *session = master.mutation_session();
    auto &registry = *master.eid_register();
    registry.begin_id_diff();

    struct DiffScope {
        mu::engraving::EIDRegister &registry;

        ~DiffScope() { registry.end_id_diff(); }
    } diff_scope{registry};

    loia::Vec<loia::usize> applied_ops;
    applied_ops.reserve(steps.size());
    result.ops.resize(steps.size());
    loia::Optional<Error> failure;
    const auto close_failed_batch = [&] {
        const bool changed = master.cmd_state().mutation_count != 0;
        document.poisoned = changed;
        if (changed) {
            ++document.revision;
            master.invalidate_repeat_list();
        }
        session->end(true);
        master.cmd_state().clear_error();
    };
    const auto report_failure = [&](Error error) -> Result<EditResult> {
        error.poisoned = document.poisoned;
        error.applied_ops = loia::move(applied_ops);
        return loia::Unexpected(loia::move(error));
    };
    const auto check_engine = [&](loia::Optional<loia::usize> op) {
        if (engine_failed(master))
            failure = Error{ErrorCode::EDIT_REJECTED,
                            loia::format("the engine refused it: {}", MScore::error_to_string(master.cmd_state().error)), op};
        else if (engine_warned(master))
            result.diagnostics.push_back({Severity::WARNING, loia::String(MScore::error_to_string(master.cmd_state().error))});
        master.cmd_state().clear_error();
        return !failure;
    };
    const bool defer_leaf_semantics = defer_leaf_semantics_ && (!defer_leaf_requires_delta_ || context_.delta_log() != nullptr);
    std::exception_ptr outer_unknown;
    try {
        session->begin();
        for (loia::usize i = 0; i < steps.size(); ++i) {
            context_.op_ = i;
            if (!defer_leaf_semantics && (!defer_note_entry_ || master.need_update_ticks_and_time_sig_map())) {
                context_.prepare_semantics();
                defer_note_entry_ = false;
            }
            const auto marking = master.cmd_state().mutation_count;
            std::exception_ptr unknown;
            try {
                if (context_.scope_) {
                    auto selected = in_field(context_.score(*context_.scope_), "scope");
                    if (!selected)
                        failure = loia::move(selected.error());
                    else
                        context_.scoped_score_ = *selected;
                }
                if (!failure) {
                    if (auto applied = steps[i](context_); !applied) failure = loia::move(applied.error());
                }
                if (failure) {
                    failure->op_index = i;
                }
            } catch (const std::exception &error) {
                failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the engine failed: {}", error.what()), i};
            } catch (...) {
                if (mode == EditMode::Prefix) {
                    unknown = std::current_exception();
                } else {
                    failure = Error{ErrorCode::EDIT_REJECTED, "the engine threw an unknown exception", i};
                }
            }
            if (unknown) std::rethrow_exception(unknown);
            if (!failure) check_engine(i);
            if (failure) {
                if (mode == EditMode::Prefix && master.cmd_state().mutation_count == marking) {
                    result.rejection = BatchRejection{i, loia::move(*failure)};
                    failure.reset();
                    master.cmd_state().clear_error();
                }
                break;
            }
            applied_ops.push_back(i);
            if (!defer_leaf_semantics) ++context_.epoch_;
        }
        if (!failure) {
            context_.op_ = steps.size();
            session->prepare_commit();
            if (check_engine({})) {
                assign_missing_ids(master);
                warn_mismatched_ties(master, context_.repitched_, result.diagnostics);
                auto diff = batch_id_diff(master);
                result.created = loia::move(diff.created);
                result.removed = loia::move(diff.removed);
                result.replaced = loia::move(diff.replaced);
                for (loia::usize i = 0; i < steps.size(); ++i)
                    for (auto handle : context_.created_[i]) {
                        const auto *object = master.eid_register()->live_item(handle);
                        result.ops[i].created.push_back(object && takes_id(*object) && object->eid().is_valid() ?
                                                            loia::Optional<ElementId>(from_engine(object->eid())) :
                                                            loia::nullopt);
                    }
                const bool changed = master.cmd_state().mutation_count != 0;
                session->commit_prepared();
                if (changed) ++document.revision;
                result.applied = applied_ops.size();
                result.ops.resize(result.applied);
                result.revision = document.revision;
                return result;
            }
        }
    } catch (const std::exception &error) {
        close_failed_batch();
        return report_failure({ErrorCode::EDIT_REJECTED, loia::format("the engine failed: {}", error.what()),
                               context_.op_ < steps.size() ? loia::Optional<loia::usize>(context_.op_) : loia::nullopt});
    } catch (...) {
        close_failed_batch();
        if (mode == EditMode::Atomic)
            return report_failure({ErrorCode::EDIT_REJECTED, "the engine threw an unknown exception",
                                   context_.op_ < steps.size() ? loia::Optional<loia::usize>(context_.op_) : loia::nullopt});
        outer_unknown = std::current_exception();
    }
    if (outer_unknown) std::rethrow_exception(outer_unknown);
    close_failed_batch();
    return report_failure(loia::move(*failure));
}
} // namespace api
} // namespace engrave
