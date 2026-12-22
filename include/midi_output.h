#pragma once
#include <Control_Surface.h>
#include <MIDI_Interfaces/BluetoothMIDI_Interface.hpp>
#include <MIDI_Interfaces/USBMIDI_Interface.hpp>
#include <cstring>
#include "breath_engine.h"
#include "config.h"
#include "fingering_engine.h"
#include "telemetry_cobs.h"

namespace eclarinet {

class OutputRouter {
 public:
  void begin() {
    ble_midi_.setName("E-Clarinet S3");
    Control_Surface >> pipes_ >> usb_midi_;
    Control_Surface >> pipes_ >> ble_midi_;
    Control_Surface.begin();
    Serial1.begin(2000000, SERIAL_8N1, PIN_UART1_RX, PIN_UART1_TX);
  }

  void poll() { Control_Surface.loop(); }

  void dispatch(const BreathEvent& breath, const PitchResult& pitch,
                const float norm[NUM_CHANNELS], const CalibConfig& cfg,
                uint32_t now_us = 0, bool mirror_usb = false,
                bool breath_active = false) {
    if (cfg.output_mode == OutputMode::STANDARD_MIDI) {
      emitStandardMidi(breath, pitch);
    } else {
      emitCobsTelemetry(norm, pitch, now_us, mirror_usb, breath_active);
    }
  }

  // Emits Mode B COBS telemetry packet over UART1 (2 Mbps) and optionally mirrors to USB Serial.
  void emitCobsTelemetry(const float norm[NUM_CHANNELS], const PitchResult& pitch,
                         uint32_t now_us = 0, bool mirror_usb = true,
                         bool breath_active = false, bool send_uart = true) {
    TelemetryPacket pkt{};
    pkt.seq = seq_++;
    pkt.timestamp_us = now_us;
    std::memcpy(pkt.channels, norm, NUM_CHANNELS * sizeof(float));
    pkt.midi_note = breath_active ? pitch.midi_note : TelemetryPacket::kNoNote;
    uint8_t flags = 0;
    if (breath_active) flags |= ModeBFlag::BREATH_ON;
    if (norm[CH_REGISTER] > 0.5f) flags |= ModeBFlag::REGISTER_ACTIVE;
    pkt.flags = flags;
    pkt.pitch_bend = static_cast<int16_t>(static_cast<int>(pitch.pitch_bend) - 8192);

    uint8_t frame[TelemetryPacket::kMaxEncodedSize];
    const size_t frame_len = encodeTelemetryFrame(pkt, frame);
    if (send_uart) Serial1.write(frame, frame_len);
    if (mirror_usb) {
      Serial.write(frame, frame_len);
    }
  }

 private:
  void emitStandardMidi(const BreathEvent& breath, const PitchResult& pitch) {
    constexpr Channel ch = Channel_1;

    // Trigger new note first before releasing old note for clean legato overlap
    if (breath.send_note_on) {
      Control_Surface.sendNoteOn({breath.note, ch}, breath.velocity);
    }
    if (breath.send_note_off) {
      Control_Surface.sendNoteOff({breath.prev_note, ch}, 0);
    }
    if (breath.send_cc2) {
      Control_Surface.sendControlChange({MIDI_CC::Breath_Controller, ch}, breath.cc2_value);
    }
    if (pitch.pitch_bend != last_bend_) {
      Control_Surface.sendPitchBend(ch, pitch.pitch_bend);
      last_bend_ = pitch.pitch_bend;
    }
    if (pitch.timbre_cc74 != last_cc74_) {
      Control_Surface.sendControlChange({MIDI_CC::Sound_Controller_5, ch}, pitch.timbre_cc74);
      last_cc74_ = pitch.timbre_cc74;
    }
  }

  USBMIDI_Interface usb_midi_;
  BluetoothMIDI_Interface ble_midi_;
  MIDI_PipeFactory<2> pipes_;
  uint16_t last_bend_ = 8192;
  uint8_t  last_cc74_ = 64;
  uint16_t seq_       = 0;
};

}  // namespace eclarinet
