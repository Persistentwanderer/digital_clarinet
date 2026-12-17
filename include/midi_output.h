#pragma once
#include <Control_Surface.h>
#include <MIDI_Interfaces/BluetoothMIDI_Interface.hpp>
#include <MIDI_Interfaces/USBMIDI_Interface.hpp>
#include <cstring>
#include "breath_engine.h"
#include "config.h"
#include "fingering_engine.h"

namespace eclarinet {

class OutputRouter {
 public:
  void begin() {
    usb_midi_ | pipes_;
    ble_midi_ | pipes_;
    Control_Surface.begin();
  }

  void poll() { Control_Surface.loop(); }

  void dispatch(const BreathEvent& breath, const PitchResult& pitch,
                const float norm[NUM_CHANNELS], const CalibConfig& cfg) {
    if (cfg.output_mode == OutputMode::STANDARD_MIDI) {
      emitStandardMidi(breath, pitch);
    } else {
      emitCobsTelemetry(norm, pitch);
    }
  }

  // Always available for the WebSerial configurator bar graph when requested
  void emitCobsTelemetry(const float norm[NUM_CHANNELS], const PitchResult& pitch) {
    // Frame layout: [0xAA, 0x55, uint8_t note, uint16_t bend, float[26], uint8_t xor_crc]
    uint8_t raw[1 + 2 + (NUM_CHANNELS * 4) + 1];
    size_t idx = 0;
    raw[idx++] = pitch.midi_note;
    raw[idx++] = static_cast<uint8_t>(pitch.pitch_bend & 0xFF);
    raw[idx++] = static_cast<uint8_t>((pitch.pitch_bend >> 8) & 0xFF);
    std::memcpy(&raw[idx], norm, NUM_CHANNELS * sizeof(float));
    idx += NUM_CHANNELS * sizeof(float);

    uint8_t crc = 0;
    for (size_t i = 0; i < idx; ++i) crc ^= raw[i];
    raw[idx++] = crc;

    uint8_t encoded[sizeof(raw) + 4];
    const size_t enc_len = cobsEncode(raw, idx, encoded);
    Serial.write(encoded, enc_len);
    Serial.write(static_cast<uint8_t>(0x00));  // COBS frame delimiter
  }

 private:
  void emitStandardMidi(const BreathEvent& breath, const PitchResult& pitch) {
    constexpr Channel ch = CHANNEL_1;

    // Trigger new note first before releasing old note for clean legato overlap
    if (breath.send_note_on) {
      pipes_.sendNoteOn({breath.note, ch}, breath.velocity);
    }
    if (breath.send_note_off) {
      pipes_.sendNoteOff({breath.prev_note, ch}, 0);
    }
    if (breath.send_cc2) {
      pipes_.sendControlChange({MIDI_CC::Breath_Controller, ch}, breath.cc2_value);
    }
    if (pitch.pitch_bend != last_bend_) {
      pipes_.sendPitchBend(ch, pitch.pitch_bend);
      last_bend_ = pitch.pitch_bend;
    }
    if (pitch.timbre_cc74 != last_cc74_) {
      pipes_.sendControlChange({MIDI_CC::Sound_Controller_5, ch}, pitch.timbre_cc74);
      last_cc74_ = pitch.timbre_cc74;
    }
  }

  static size_t cobsEncode(const uint8_t* input, size_t length, uint8_t* output) {
    size_t read_index = 0, write_index = 1, code_index = 0;
    uint8_t code = 1;
    while (read_index < length) {
      if (input[read_index] == 0) {
        output[code_index] = code;
        code = 1;
        code_index = write_index++;
        read_index++;
      } else {
        output[write_index++] = input[read_index++];
        if (++code == 0xFF) {
          output[code_index] = code;
          code = 1;
          code_index = write_index++;
        }
      }
    }
    output[code_index] = code;
    return write_index;
  }

  USBMIDI_Interface usb_midi_;
  BluetoothMIDI_Interface ble_midi_{"E-Clarinet S3"};
  MIDI_PipeFactory<2> pipes_;
  uint16_t last_bend_ = 8192;
  uint8_t  last_cc74_ = 64;
};

}  // namespace eclarinet
