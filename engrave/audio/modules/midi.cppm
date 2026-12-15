// SPDX-License-Identifier: GPL-3.0-only
module;

#include "engrave/base/macros/global.h"

export module engrave.audio:midi;

import loia;
import engrave.base;

export namespace engrave::base::midi {
using channel_t = loia::u8;
using tuning_t = float;

/*!
 * MIDI Event stored in Universal MIDI Packet Format Message
 * @see M2-104-UM
 * @see midi.org
 */
struct Event {
    enum struct MessageType {
        UTILITY = 0x0,
        SYSTEM_REAL_TIME = 0x1,
        //! MIDI1.0 voice message
        CHANNEL_VOICE10 = 0x2,
        SYSTEM_EXCLUSIVE_DATA = 0x3,
        //! MIDI2.0 voice message
        CHANNEL_VOICE20 = 0x4,
        DATA = 0x5
    };

    enum struct Opcode {
        REGISTERED_PER_NOTE_CONTROLLER = 0b0000,
        ASSIGNABLE_PER_NOTE_CONTROLLER = 0b0001,
        REGISTERED_CONTROLLER = 0b0010,
        ASSIGNABLE_CONTROLLER = 0b0011,
        RELATIVE_REGISTERED_CONTROLLER = 0b0100,
        RELATIVE_ASSIGNABLE_CONTROLLER = 0b0101,
        PER_NOTE_PITCH_BEND = 0b0110,
        NOTE_OFF = 0b1000,
        NOTE_ON = 0b1001,
        POLY_PRESSURE = 0b1010,
        CONTROL_CHANGE = 0b1011,
        PROGRAM_CHANGE = 0b1100,
        CHANNEL_PRESSURE = 0b1101,
        PITCH_BEND = 0b1110,
        PER_NOTE_MANAGEMENT = 0b1111
    };

    enum struct AttributeType { NO_DATA = 0x00, MANUFACTURER_SPECIFIC = 0x01, PROFILE_SPECIFIC = 0x02, PITCH = 0x03 };

    enum struct UtilityStatus { NO_OPERATION = 0x00, JR_CLOCK = 0x01, JR_TIMESTAMP = 0x02 };

    inline Event() : data_{{0, 0, 0, 0}} {}

    inline Event(const loia::Array<loia::u32, 4> &d) : data_(d) {}

    inline Event(Opcode opcode, MessageType type = MessageType::CHANNEL_VOICE20) {
        set_message_type(type);
        set_opcode(opcode);
    }

    //! 4.8.1 NOOP Utility message
    static inline Event noop() { return Event(); }

    inline const loia::u32 *midi20_words() const { return data_.data(); }

    inline bool operator==(const Event &other) const noexcept { return data_ == other.data_; }

    inline operator bool() const { return *this != noop() && is_valid(); }

    inline bool operator<(const Event &other) const noexcept { return data_ < other.data_; }

    inline bool is_channel_voice() const {
        return message_type() == MessageType::CHANNEL_VOICE10 || message_type() == MessageType::CHANNEL_VOICE20;
    }

    inline bool is_channel_voice20() const { return message_type() == MessageType::CHANNEL_VOICE20; }

    inline bool is_message_type_in(loia::Span<const MessageType> types) const {
        return loia::find(types.begin(), types.end(), message_type()) != types.end();
    }

    template <loia::usize N>
    bool is_message_type_in(const MessageType (&types)[N]) const {
        return is_message_type_in(loia::Span<const MessageType>(types, N));
    }

    inline bool is_opcode_in(loia::Span<const Opcode> opcodes) const {
        return loia::find(opcodes.begin(), opcodes.end(), opcode()) != opcodes.end();
    }

    template <loia::usize N>
    bool is_opcode_in(const Opcode (&opcodes)[N]) const {
        return is_opcode_in(loia::Span<const Opcode>(opcodes, N));
    }

    //! check UMP for correct structure
    inline bool is_valid() const {
        switch (message_type()) {
            case MessageType::UTILITY: {
                const auto st = static_cast<UtilityStatus>(status());
                return st == UtilityStatus::NO_OPERATION || st == UtilityStatus::JR_CLOCK || st == UtilityStatus::JR_TIMESTAMP;
            }

            case MessageType::SYSTEM_REAL_TIME:
            case MessageType::SYSTEM_EXCLUSIVE_DATA:
            case MessageType::DATA: return true;

            case MessageType::CHANNEL_VOICE10:
                return is_opcode_in({Opcode::NOTE_OFF, Opcode::NOTE_ON, Opcode::POLY_PRESSURE, Opcode::CONTROL_CHANGE,
                                     Opcode::PROGRAM_CHANGE, Opcode::CHANNEL_PRESSURE, Opcode::PITCH_BEND});

            case MessageType::CHANNEL_VOICE20:
                return is_opcode_in({Opcode::REGISTERED_PER_NOTE_CONTROLLER, Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER,
                                     Opcode::REGISTERED_CONTROLLER, Opcode::ASSIGNABLE_CONTROLLER, Opcode::RELATIVE_REGISTERED_CONTROLLER,
                                     Opcode::RELATIVE_ASSIGNABLE_CONTROLLER, Opcode::PER_NOTE_PITCH_BEND, Opcode::NOTE_OFF, Opcode::NOTE_ON,
                                     Opcode::POLY_PRESSURE, Opcode::CONTROL_CHANGE, Opcode::PROGRAM_CHANGE, Opcode::CHANNEL_PRESSURE,
                                     Opcode::PITCH_BEND, Opcode::PER_NOTE_MANAGEMENT});
        }
        return false;
    }

    inline MessageType message_type() const { return static_cast<MessageType>(data_[0] >> 28); }

    inline void set_message_type(MessageType type) {
        loia::u32 mask = static_cast<loia::u32>(type) << 28;
        data_[0] &= 0x0FFFFFFF;
        data_[0] |= mask;
    }

    inline channel_t group() const { return (data_[0] >> 24) & 0b00001111; }

    inline void set_group(channel_t group) {
        ENGRAVE_DEBUG_ASSERT(group < 16);
        loia::u32 mask = group << 24;
        data_[0] &= 0xF0FFFFFF;
        data_[0] |= mask;
    }

    inline Opcode opcode() const {
        assert_channel_voice();
        return static_cast<Opcode>((data_[0] >> 20) & 0b00001111);
    }

    inline void set_opcode(Opcode code) {
        assert_channel_voice();
        loia::u32 mask = static_cast<loia::u32>(code) << 20;
        data_[0] &= 0xFF0FFFFF;
        data_[0] |= mask;
    }

    inline loia::u8 status() const {
        assert_message_type({MessageType::SYSTEM_REAL_TIME, MessageType::UTILITY});

        switch (message_type()) {
            case MessageType::SYSTEM_REAL_TIME: return (data_[0] >> 16) & 0b11111111;
            case MessageType::UTILITY: return (data_[0] >> 16) & 0b00001111;
            default: break;
        }
        return 0;
    }

    inline channel_t channel() const {
        assert_channel_voice();
        return (data_[0] >> 16) & 0b00001111;
    }

    inline void set_channel(channel_t channel) {
        assert_channel_voice();
        ENGRAVE_DEBUG_ASSERT(channel < 16);
        loia::u32 mask = channel << 16;
        data_[0] &= 0xFFF0FFFF;
        data_[0] |= mask;
    }

    inline loia::u8 note() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF, Opcode::POLY_PRESSURE, Opcode::PER_NOTE_PITCH_BEND, Opcode::PER_NOTE_MANAGEMENT,
                       Opcode::REGISTERED_PER_NOTE_CONTROLLER, Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER});
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10:
            case MessageType::CHANNEL_VOICE20: return (data_[0] >> 8) & 0x7F; break;
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
        return 0;
    }

    inline void set_note(loia::u8 value) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF, Opcode::POLY_PRESSURE, Opcode::PER_NOTE_PITCH_BEND, Opcode::PER_NOTE_MANAGEMENT,
                       Opcode::REGISTERED_PER_NOTE_CONTROLLER, Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER});
        ENGRAVE_DEBUG_ASSERT(value < 128);
        loia::u32 mask = value << 8;
        data_[0] &= 0xFFFF00FF;
        data_[0] |= mask;
    }

    //! return note from Pitch attribute (for NoteOn & NoteOff) events) if exists else return note()
    inline loia::u8 pitch_note() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        if (attribute_type() == AttributeType::PITCH) {
            return static_cast<loia::u8>(attribute() >> 9);
        }
        return note();
    }

    //! return tuning in semitones from Pitch attribute (for NoteOn & NoteOff) events) if exists else return 0.f
    inline tuning_t pitch_tuning() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        if (attribute_type() == AttributeType::PITCH) {
            return static_cast<tuning_t>((attribute() & 0x1FF) / static_cast<tuning_t>(0x200));
        }
        return 0.f;
    }

    //! return tuning in cents
    inline tuning_t pitch_tuning_cents() const { return pitch_tuning() * 100; }

    //! 4.2.14.3 @see pitchNote(), pitchTuning()
    inline void set_pitch_note(loia::u8 note, tuning_t tuning) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        assert_message_type({MessageType::CHANNEL_VOICE20});

        set_attribute_type(AttributeType::PITCH);
        loia::u16 attribute = static_cast<loia::u16>(tuning * 0x200);
        attribute &= 0x1FF; //for safe clear first 7 bits
        attribute |= static_cast<loia::u16>(note) << 9;
        set_attribute(attribute);
    }

    inline loia::u8 velocity7() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});

        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: return data_[0] & 0x7F;
            case MessageType::CHANNEL_VOICE20: return static_cast<loia::u8>(scale_down(data_[1] >> 16, 16, 7));
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
        return 0;
    }

    inline void set_velocity7(loia::u8 value) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        ENGRAVE_DEBUG_ASSERT(value < 128);

        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: {
                loia::u32 mask = value & 0x7F;
                data_[0] &= 0xFFFFFF00;
                data_[0] |= mask;
            } break;
            case MessageType::CHANNEL_VOICE20: {
                loia::u32 mask = scale_up(value, 7, 16) << 16;
                data_[1] &= 0x0000FFFF;
                data_[1] |= mask;
            } break;
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
    }

    inline loia::u16 velocity16() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});

        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: return static_cast<loia::u16>(scale_up(data_[0] & 0x7F, 7, 16));
            case MessageType::CHANNEL_VOICE20: return static_cast<loia::u16>(data_[1] >> 16);
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
        return 0;
    }

    inline void set_velocity16(loia::u16 value) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});

        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: {
                loia::u32 mask = scale_down(value, 16, 7);
                data_[0] &= 0xFFFFFF00;
                data_[0] |= mask;
            } break;
            case MessageType::CHANNEL_VOICE20: {
                loia::u32 mask = value << 16;
                data_[1] &= 0x0000FFFF;
                data_[1] |= mask;
            } break;
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
    }

    inline loia::u32 data() const {
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10:
                switch (opcode()) {
                    case Opcode::POLY_PRESSURE:
                    case Opcode::CONTROL_CHANGE: return data_[0] & 0x7F;
                    case Opcode::CHANNEL_PRESSURE: return (data_[0] >> 8) & 0x7F;
                    case Opcode::PITCH_BEND: return ((data_[0] & 0x7F) << 7) | ((data_[0] & 0x7F00) >> 8);
                    default: ENGRAVE_DEBUG_ASSERT(false);
                }
                [[fallthrough]];
            case MessageType::CHANNEL_VOICE20:
                switch (opcode()) {
                    case Opcode::POLY_PRESSURE:
                    case Opcode::REGISTERED_PER_NOTE_CONTROLLER:
                    case Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER:
                    case Opcode::REGISTERED_CONTROLLER:
                    case Opcode::ASSIGNABLE_CONTROLLER:
                    case Opcode::RELATIVE_REGISTERED_CONTROLLER:
                    case Opcode::RELATIVE_ASSIGNABLE_CONTROLLER:
                    case Opcode::CONTROL_CHANGE:
                    case Opcode::CHANNEL_PRESSURE:
                    case Opcode::PITCH_BEND:
                    case Opcode::PER_NOTE_PITCH_BEND: return data_[1];
                    default: ENGRAVE_DEBUG_ASSERT(false);
                }
                [[fallthrough]];
            default:; //TODO
        }

        return 0;
    }

    inline void set_data(loia::u32 data) {
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10:
                switch (opcode()) {
                    case Opcode::POLY_PRESSURE:
                    case Opcode::CONTROL_CHANGE: {
                        ENGRAVE_DEBUG_ASSERT(data < 128);
                        loia::u32 mask = data & 0x7F;
                        data_[0] &= 0xFFFFFF00;
                        data_[0] |= mask;
                        break;
                    }
                    case Opcode::CHANNEL_PRESSURE: {
                        ENGRAVE_DEBUG_ASSERT(data < 128);
                        loia::u32 mask = (data & 0x7F) << 8;
                        data_[0] &= 0xFFFF00FF;
                        data_[0] |= mask;
                        break;
                    }
                    case Opcode::PITCH_BEND: {
                        data &= 0x3FFF;
                        data_[0] &= 0xFFFF0000;
                        //3d byte: r,lsb 4th: r,msb
                        data_[0] |= ((data >> 7) & 0x7F) | ((data & 0x7F) << 8);
                        break;
                    }
                    default: ENGRAVE_DEBUG_ASSERT(false);
                }
                break;

            case MessageType::CHANNEL_VOICE20:
                switch (opcode()) {
                    case Opcode::POLY_PRESSURE:
                    case Opcode::REGISTERED_PER_NOTE_CONTROLLER:
                    case Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER:
                    case Opcode::REGISTERED_CONTROLLER:
                    case Opcode::ASSIGNABLE_CONTROLLER:
                    case Opcode::RELATIVE_REGISTERED_CONTROLLER:
                    case Opcode::RELATIVE_ASSIGNABLE_CONTROLLER:
                    case Opcode::CONTROL_CHANGE:
                    case Opcode::CHANNEL_PRESSURE:
                    case Opcode::PITCH_BEND:
                    case Opcode::PER_NOTE_PITCH_BEND: data_[1] = data; break;
                    default: ENGRAVE_DEBUG_ASSERT(false);
                }
                break;
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
    }

    inline loia::u8 data7() const {
        loia::u32 val = data();
        if (message_type() == MessageType::CHANNEL_VOICE20) {
            val = scale_down(val, 32, 7);
        } else if (message_type() == MessageType::CHANNEL_VOICE10 && opcode() == Opcode::PITCH_BEND) {
            val = scale_down(val, 14, 7);
        }
        return val & 0x7F;
    }

    inline loia::u32 data14() const {
        loia::u32 val = data();
        if (message_type() == MessageType::CHANNEL_VOICE20) {
            return scale_down(val, 32, 14);
        }
        return val;
    }

    inline loia::u32 pitch_bend14() const {
        ENGRAVE_DEBUG_ASSERT(is_channel_voice() && opcode() == Opcode::PITCH_BEND);
        return data14();
    }

    /*! return signed value:
     *  float value for Pitch attribute of NoteOn
     *  @see: data() can return pitch centered unsigned raw value depenned on MIDI version
     */
    inline float pitch() const {
        assert_opcode({Opcode::PITCH_BEND});
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE20: return (data() - 0x80000000) / static_cast<float>(0xFFFFFFFF);
            default: /* silence */ break;
        }
        return (data() - 8192) / static_cast<float>(0x3FFF); //MIDI1.0
    }

    inline loia::u8 index() const {
        assert_opcode({Opcode::CONTROL_CHANGE, Opcode::REGISTERED_PER_NOTE_CONTROLLER, Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER,
                       Opcode::REGISTERED_CONTROLLER, Opcode::ASSIGNABLE_CONTROLLER, Opcode::RELATIVE_REGISTERED_CONTROLLER,
                       Opcode::RELATIVE_ASSIGNABLE_CONTROLLER});
        switch (opcode()) {
            case Opcode::CONTROL_CHANGE:
            case Opcode::REGISTERED_CONTROLLER:
            case Opcode::ASSIGNABLE_CONTROLLER:
            case Opcode::RELATIVE_REGISTERED_CONTROLLER:
            case Opcode::RELATIVE_ASSIGNABLE_CONTROLLER: return (data_[0] >> 8) & 0x7F;

            case Opcode::REGISTERED_PER_NOTE_CONTROLLER:
            case Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER: return data_[0] & 0xFF;

            default: ENGRAVE_DEBUG_ASSERT(false);
        }
        return 0;
    }

    inline void set_index(loia::u8 value) {
        assert_opcode({Opcode::CONTROL_CHANGE, Opcode::REGISTERED_PER_NOTE_CONTROLLER, Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER,
                       Opcode::REGISTERED_CONTROLLER, Opcode::ASSIGNABLE_CONTROLLER, Opcode::RELATIVE_REGISTERED_CONTROLLER,
                       Opcode::RELATIVE_ASSIGNABLE_CONTROLLER});

        switch (opcode()) {
            case Opcode::CONTROL_CHANGE:
            case Opcode::REGISTERED_CONTROLLER:
            case Opcode::ASSIGNABLE_CONTROLLER:
            case Opcode::RELATIVE_REGISTERED_CONTROLLER:
            case Opcode::RELATIVE_ASSIGNABLE_CONTROLLER: {
                ENGRAVE_DEBUG_ASSERT(value < 128);
                loia::u32 mask = value << 8;
                data_[0] &= 0xFFFF00FF;
                data_[0] |= mask;
                break;
            }
            case Opcode::REGISTERED_PER_NOTE_CONTROLLER:
            case Opcode::ASSIGNABLE_PER_NOTE_CONTROLLER: {
                data_[0] &= 0xFFFFFF00;
                data_[0] |= value;
                break;
            }
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
    }

    inline loia::u8 program() const {
        assert_opcode({Opcode::PROGRAM_CHANGE});
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: return (data_[0] >> 8) & 0x7F; break;
            case MessageType::CHANNEL_VOICE20: return (data_[1] >> 24) & 0x7F; break;
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
        return 0;
    }

    inline void set_program(loia::u8 value) {
        assert_opcode({Opcode::PROGRAM_CHANGE});
        ENGRAVE_DEBUG_ASSERT(value < 128);
        switch (message_type()) {
            case MessageType::CHANNEL_VOICE10: {
                loia::u32 mask = value << 8;
                data_[0] &= 0xFFFF00FF;
                data_[0] |= mask;
                break;
            }
            case MessageType::CHANNEL_VOICE20: {
                loia::u32 mask = value << 24;
                data_[1] &= 0x00FFFFFF;
                data_[1] |= mask;
                break;
            }
            default: ENGRAVE_DEBUG_ASSERT(false);
        }
    }

    inline loia::u16 bank() const {
        assert_opcode({Opcode::PROGRAM_CHANGE, Opcode::REGISTERED_CONTROLLER, Opcode::ASSIGNABLE_CONTROLLER,
                       Opcode::RELATIVE_REGISTERED_CONTROLLER, Opcode::RELATIVE_ASSIGNABLE_CONTROLLER});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        if (opcode() == Opcode::PROGRAM_CHANGE) {
            return ((data_[1] & 0x7F00) >> 1) | (data_[1] & 0x7F);
        }
        return (data_[0] >> 8) & 0x7F;
    }

    inline void set_bank(loia::u16 bank) {
        assert_opcode({Opcode::PROGRAM_CHANGE, Opcode::REGISTERED_CONTROLLER, Opcode::ASSIGNABLE_CONTROLLER,
                       Opcode::RELATIVE_REGISTERED_CONTROLLER, Opcode::RELATIVE_ASSIGNABLE_CONTROLLER});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        if (opcode() == Opcode::PROGRAM_CHANGE) {
            data_[0] |= 0x01; //set BankValid bit
            loia::u32 mask = (bank & 0x3F80) << 8 | (bank & 0x7F);
            data_[1] &= 0xFFFF0000;
            data_[1] |= mask;
            return;
        }
        ENGRAVE_DEBUG_ASSERT(bank < 128);
        loia::u32 mask = bank << 8;
        data_[0] &= 0xFFFF00FF;
        data_[0] |= mask;
    }

    inline bool is_bank_valid() const {
        assert_opcode({Opcode::PROGRAM_CHANGE});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        return data_[0] & 0x01;
    }

    inline AttributeType attribute_type() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        return static_cast<AttributeType>(data_[0] & 0xFF);
    }

    inline void set_attribute_type(AttributeType type) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        data_[0] &= 0xFFFFFF00;
        data_[0] |= static_cast<loia::u32>(type);
    }

    inline void set_attribute_type(loia::u8 type) { set_attribute_type(static_cast<AttributeType>(type)); }

    inline loia::u16 attribute() const {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        if (message_type() == MessageType::CHANNEL_VOICE20) {
            return data_[1] & 0xFFFF;
        }
        return 0x00;
    }

    inline void set_attribute(loia::u16 value) {
        assert_opcode({Opcode::NOTE_ON, Opcode::NOTE_OFF});
        assert_message_type({MessageType::CHANNEL_VOICE20});
        data_[1] &= 0xFFFF0000;
        data_[1] |= value;
    }

    loia::StrView opcode_string() const;
    loia::String to_string() const;

private:
    template <loia::usize N>
    void assert_message_type([[maybe_unused]] const MessageType (&supported_types)[N]) const {
        ENGRAVE_DEBUG_ASSERT(is_message_type_in(supported_types));
    }

    inline void assert_channel_voice() const { ENGRAVE_DEBUG_ASSERT(is_channel_voice()); }

    template <loia::usize N>
    void assert_opcode([[maybe_unused]] const Opcode (&supported_opcodes)[N]) const {
        ENGRAVE_DEBUG_ASSERT(is_opcode_in(supported_opcodes));
    }

    static inline loia::u32 scale_up(loia::u32 src_val, loia::usize src_bits, loia::usize dst_bits) {
        // simple bit shift
        loia::usize scale_bits = dst_bits - src_bits;
        loia::u32 bit_shifted_value = src_val << scale_bits;
        loia::u32 src_center = static_cast<loia::u32>(2 ^ (src_bits - 1));
        if (src_val <= src_center) {
            return bit_shifted_value;
        }
        // expanded bit repeat scheme
        loia::usize repeat_bits = src_bits - 1;
        loia::u32 repeat_mask = static_cast<loia::u32>((2 ^ repeat_bits) - 1);
        loia::u32 repeat_value = src_val & repeat_mask;
        if (scale_bits > repeat_bits) {
            repeat_value <<= scale_bits - repeat_bits;
        } else {
            repeat_value >>= repeat_bits - scale_bits;
        }
        while (repeat_value != 0) {
            bit_shifted_value |= repeat_value;
            repeat_value >>= repeat_bits;
        }
        return bit_shifted_value;
    }

    static inline loia::u32 scale_down(loia::u32 src_val, loia::usize src_bits, loia::usize dst_bits) {
        loia::usize scale_bits = (src_bits - dst_bits);
        return src_val >> scale_bits;
    }

    loia::Array<loia::u32, 4> data_ = {{0, 0, 0, 0}};
};
} // namespace engrave::base::midi

export namespace engrave::base::midi {
using track_t = loia::i32;
using program_t = loia::i32;
using bank_t = loia::i32;
using tick_t = loia::u32;
using tempo_t = loia::u32;
using velocity_t = loia::u16;
using note_idx_t = loia::u8;
using TempoMap = loia::BTreeMap<tick_t, tempo_t>;
using Events = loia::BTreeMap<tick_t, loia::Vec<Event>>;

inline constexpr int modwheel_controller = 1;
inline constexpr int expression_controller = 11;
inline constexpr int sustain_pedal_controller = 64;
inline constexpr int sostenuto_pedal_controller = 66;

struct Program {
    inline Program(bank_t b = 0, program_t p = 0) : bank(b), program(p) {}

    bank_t bank = 0;
    program_t program = 0;

    inline bool operator==(const Program &other) const noexcept { return bank == other.bank && program == other.program; }

    inline bool operator<(const Program &other) const noexcept {
        if (bank < other.bank) {
            return true;
        }

        if (bank == other.bank) {
            return program < other.program;
        }

        return false;
    }
};

struct Programs : loia::Vec<midi::Program> {
    using trivially_relocatable_self = Programs;
    using loia::Vec<midi::Program>::Vec;
    Programs() noexcept = default;

    template <class... Ps>
        requires(sizeof...(Ps) > 0 && (loia::SameAs<loia::remove_cvref_t<Ps>, midi::Program> && ...))
    Programs(Ps &&...programs) {
        this->reserve_exact(sizeof...(Ps));
        (this->push_back(loia::forward<Ps>(programs)), ...);
    }
};

struct MidiMapping {
    int division = 480;
    TempoMap tempo;
    Programs programms;

    inline bool is_valid() const { return !programms.empty() && !tempo.empty(); }

    inline bool operator==(const MidiMapping &other) const {
        return division == other.division && tempo == other.tempo && programms == other.programms;
    }
};
} // namespace engrave::base::midi
