// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio;

import loia;
import engrave.base;

namespace engrave::base::midi {

loia::StrView Event::opcode_string() const {
    static const auto m = [] {
        using Map = loia::HashMap<Opcode, loia::StrView>;
        const Map::value_type entries[] = {
            {Opcode::REGISTERED_PER_NOTE_CONTROLLER, "Opcode::RegisteredPerNoteController"},
            {Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER, "Opcode::AssignablePerNoteController"},
            {Opcode::REGISTERED_CONTROLLER, "Opcode::RegisteredController"},
            {Opcode::ASSIGNABLE_CONTROLLER, "Opcode::AssignableController"},
            {Opcode::RELATIVE_REGISTERED_CONTROLLER, "Opcode::RelativeRegisteredController"},
            {Opcode::RELATIVE_ASSIGNABLE_CONTROLLER, "Opcode::RelativeAssignableController"},
            {Opcode::PER_NOTE_PITCH_BEND, "Opcode::PerNotePitchBend"},
            {Opcode::NOTE_OFF, "Opcode::NoteOff"},
            {Opcode::NOTE_ON, "Opcode::NoteOn"},
            {Opcode::POLY_PRESSURE, "Opcode::PolyPressure"},
            {Opcode::CONTROL_CHANGE, "Opcode::ControlChange"},
            {Opcode::PROGRAM_CHANGE, "Opcode::ProgramChange"},
            {Opcode::CHANNEL_PRESSURE, "Opcode::ChannelPressure"},
            {Opcode::PITCH_BEND, "Opcode::PitchBend"},
            {Opcode::PER_NOTE_MANAGEMENT, "Opcode::PerNoteManagement"},
        };
        return Map::from_span(entries);
    }();
    return engrave::base::value(m, opcode());
}

loia::String Event::to_string() const {
    loia::String str;
    auto data_to_str = [&str, this]() {
        str += " {";
        for (const auto &d : data_) {
            loia::format_to(str, " {}", d);
        }
        str += "}";
    };

    switch (message_type()) {
        case MessageType::CHANNEL_VOICE10: {
            loia::format_to(str, "MIDI1.0 {} group: {} channel: {}", opcode_string(), group(), channel());
            switch (opcode()) {
                case Opcode::NOTE_ON:
                case Opcode::NOTE_OFF: loia::format_to(str, " note: {} velocity: {}", note(), velocity7()); break;
                case Opcode::POLY_PRESSURE: loia::format_to(str, " note: {} data: {}", note(), data()); break;
                case Opcode::CONTROL_CHANGE: loia::format_to(str, " index: {} data: {}", index(), data()); break;
                case Opcode::PROGRAM_CHANGE: loia::format_to(str, " program: {}", program()); break;
                case Opcode::CHANNEL_PRESSURE: loia::format_to(str, " data: {}", data()); break;
                case Opcode::PITCH_BEND: loia::format_to(str, " value: {}", pitch()); break;
                default: /* silence warning */ break;
            }
            break;
        }
        case MessageType::CHANNEL_VOICE20: {
            loia::format_to(str, "MIDI2.0 {} group: {} channel: {}", opcode_string(), group(), channel());
            switch (opcode()) {
                case Opcode::NOTE_OFF:
                case Opcode::NOTE_ON:
                    loia::format_to(str, " note: {} velocity: {} attr type: {} attr value: {}", note(), velocity16(),
                                    static_cast<loia::u32>(attribute_type()), attribute());
                    if (attribute_type() == AttributeType::PITCH) {
                        loia::format_to(str, "pitch: note:{} {} semitone", pitch_note(), pitch_tuning());
                    }
                    break;
                case Opcode::POLY_PRESSURE:
                case Opcode::PER_NOTE_PITCH_BEND: loia::format_to(str, " note: {} data: {}", note(), data()); break;
                case Opcode::REGISTERED_PER_NOTE_CONTROLLER:
                case Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER:
                    loia::format_to(str, " note: {} index: {} data: {}", note(), index(), data());
                    break;
                case Opcode::PER_NOTE_MANAGEMENT:
                    loia::format_to(str, " note: {}{}{}", note(), (data_[0] & 0b10 ? " detach controller" : ""),
                                    (data_[0] & 0b01 ? " reset controller" : ""));
                    break;
                case Opcode::CONTROL_CHANGE: loia::format_to(str, " index: {} data: {}", index(), data()); break;
                case Opcode::PROGRAM_CHANGE:
                    loia::format_to(str, " program: {}", program());
                    if (is_bank_valid()) {
                        loia::format_to(str, " set bank: {}", bank());
                    }
                    break;
                case Opcode::REGISTERED_CONTROLLER:
                case Opcode::ASSIGNABLE_CONTROLLER:
                case Opcode::RELATIVE_REGISTERED_CONTROLLER:
                case Opcode::RELATIVE_ASSIGNABLE_CONTROLLER:
                    loia::format_to(str, " bank: {} index: {} data: {}", bank(), index(), data());
                    break;
                case Opcode::CHANNEL_PRESSURE: loia::format_to(str, " data: {}", data()); break;
                case Opcode::PITCH_BEND: loia::format_to(str, " value: {}", pitch()); break;
            }

            break;
        }
        case MessageType::UTILITY:
            str += "MIDI2.0 Utility ";
            if (data_[0] == 0) {
                str += " NOOP";
                break;
            }
            data_to_str();
            break;
        case MessageType::SYSTEM_REAL_TIME:
            str += "MIDI System";
            data_to_str();
            break;
        case MessageType::SYSTEM_EXCLUSIVE_DATA:
            str += "MIDI System Exclusive";
            data_to_str();
            break;
        case MessageType::DATA:
            str += "MIDI2.0 Data";
            data_to_str();
            break;
    }
    return str;
}

} // namespace engrave::base::midi
