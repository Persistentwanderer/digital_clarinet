#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "clarinet_synth.h"

namespace {

struct MidiEvent {
  uint64_t tick = 0;
  uint64_t sample = 0;
  uint8_t type = 0;    // 0x80 off, 0x90 on, 0xB0 CC, 0xE0 bend, 0xFF tempo
  uint8_t d1 = 0;
  uint8_t d2 = 0;
  uint32_t tempo_us = 500000;
};

uint16_t readBE16(const uint8_t* p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t readBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint32_t readVLQ(const uint8_t* data, size_t& pos, size_t end) {
  uint32_t val = 0;
  while (pos < end) {
    const uint8_t b = data[pos++];
    val = (val << 7) | (b & 0x7F);
    if ((b & 0x80) == 0) break;
  }
  return val;
}

bool loadMidiFile(const std::string& path, int sr, std::vector<MidiEvent>& out, bool& has_cc2) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), {});
  if (buf.size() < 14 || std::memcmp(buf.data(), "MThd", 4) != 0) return false;

  const uint16_t n_tracks = readBE16(&buf[10]);
  const uint16_t tpq = readBE16(&buf[12]);
  if (tpq == 0 || (tpq & 0x8000)) return false;  // SMPTE timing not supported

  size_t pos = 8 + readBE32(&buf[4]);
  has_cc2 = false;

  for (uint16_t t = 0; t < n_tracks && pos + 8 <= buf.size(); ++t) {
    if (std::memcmp(&buf[pos], "MTrk", 4) != 0) break;
    const uint32_t len = readBE32(&buf[pos + 4]);
    pos += 8;
    const size_t track_end = std::min(buf.size(), pos + len);

    uint64_t tick = 0;
    uint8_t running_status = 0;
    while (pos < track_end) {
      tick += readVLQ(buf.data(), pos, track_end);
      if (pos >= track_end) break;

      uint8_t status = buf[pos];
      if (status & 0x80) {
        ++pos;
        if (status < 0xF0) running_status = status;
      } else {
        status = running_status;
      }

      if (status == 0xFF) {
        if (pos >= track_end) break;
        const uint8_t meta = buf[pos++];
        const uint32_t mlen = readVLQ(buf.data(), pos, track_end);
        if (meta == 0x51 && mlen == 3 && pos + 3 <= track_end) {
          MidiEvent ev;
          ev.tick = tick;
          ev.type = 0xFF;
          ev.tempo_us = (static_cast<uint32_t>(buf[pos]) << 16) |
                        (static_cast<uint32_t>(buf[pos + 1]) << 8) | buf[pos + 2];
          out.push_back(ev);
        }
        pos = std::min(track_end, pos + mlen);
      } else if (status == 0xF0 || status == 0xF7) {
        const uint32_t slen = readVLQ(buf.data(), pos, track_end);
        pos = std::min(track_end, pos + slen);
      } else {
        const uint8_t kind = status & 0xF0;
        const int nbytes = (kind == 0xC0 || kind == 0xD0) ? 1 : 2;
        if (pos + nbytes > track_end) break;
        const uint8_t d1 = buf[pos++];
        const uint8_t d2 = (nbytes == 2) ? buf[pos++] : 0;

        if (kind == 0x80 || kind == 0x90 || kind == 0xB0 || kind == 0xE0) {
          MidiEvent ev;
          ev.tick = tick;
          ev.type = (kind == 0x90 && d2 == 0) ? 0x80 : kind;
          ev.d1 = d1;
          ev.d2 = d2;
          if (kind == 0xB0 && d1 == 2) has_cc2 = true;
          out.push_back(ev);
        }
      }
    }
    pos = track_end;
  }

  std::stable_sort(out.begin(), out.end(),
                   [](const MidiEvent& a, const MidiEvent& b) { return a.tick < b.tick; });

  // Convert ticks to sample positions using tempo map
  double cur_sec = 0.0;
  uint64_t last_tick = 0;
  double us_per_quarter = 500000.0;  // 120 BPM default
  for (auto& ev : out) {
    const uint64_t dt = ev.tick - last_tick;
    cur_sec += (static_cast<double>(dt) * (us_per_quarter * 1e-6)) / static_cast<double>(tpq);
    ev.sample = static_cast<uint64_t>(std::llround(cur_sec * sr));
    last_tick = ev.tick;
    if (ev.type == 0xFF) us_per_quarter = static_cast<double>(ev.tempo_us);
  }
  return !out.empty();
}

void writeWavStereo16(const std::string& path, const std::vector<float>& interleaved, int sr) {
  std::ofstream f(path, std::ios::binary);
  const uint32_t data_bytes = static_cast<uint32_t>(interleaved.size() * sizeof(int16_t));
  const uint32_t riff_size = 36 + data_bytes;
  const uint16_t audio_fmt = 1, channels = 2, bits = 16;
  const uint32_t byte_rate = sr * channels * (bits / 8);
  const uint16_t block_align = channels * (bits / 8);

  auto put32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
  auto put16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };

  f.write("RIFF", 4); put32(riff_size); f.write("WAVE", 4);
  f.write("fmt ", 4); put32(16); put16(audio_fmt); put16(channels);
  put32(sr); put32(byte_rate); put16(block_align); put16(bits);
  f.write("data", 4); put32(data_bytes);

  for (float s : interleaved) {
    const float c = std::clamp(s, -1.0f, 1.0f);
    const int16_t pcm = static_cast<int16_t>(std::lround(c * 32767.0f));
    f.write(reinterpret_cast<const char*>(&pcm), 2);
  }
}

void renderDemo(clarinet_dsp::ClarinetSynth& synth, int sr, std::vector<float>& out) {
  // 10-second clarinet stress test:
  // 0.0-2.8s: Chalumeau E3 (52) ppp -> fff -> pp swell
  // 3.0-5.4s: Legato break crossing G4(67) -> A4(69) -> Bb4(70) -> B4(71) -> C5(72) -> D5(74)
  // 5.6-7.6s: Staccato clarion arpeggio C5 -> E5 -> G5 -> C6 -> G5 -> E5
  // 7.8-9.8s: Expressive F4(65) with half-hole shading & bite bend gliss
  const size_t total = static_cast<size_t>(10.5 * sr);
  out.resize(total * 2);

  struct Step { double t; uint8_t note; bool on; };
  const Step notes[] = {
      {0.05, 52, true},  {2.80, 52, false},
      {3.00, 67, true},  {3.40, 69, true},  {3.80, 70, true},
      {4.20, 71, true},  {4.60, 72, true},  {5.00, 74, true},  {5.45, 74, false},
      {5.65, 72, true},  {5.85, 72, false}, {6.00, 76, true},  {6.20, 76, false},
      {6.35, 79, true},  {6.55, 79, false}, {6.70, 84, true},  {6.95, 84, false},
      {7.10, 79, true},  {7.30, 79, false}, {7.45, 76, true},  {7.65, 76, false},
      {7.85, 65, true},  {9.80, 65, false},
  };
  size_t idx = 0;

  for (size_t i = 0; i < total; ++i) {
    const double t = static_cast<double>(i) / sr;
    while (idx < std::size(notes) && t >= notes[idx].t) {
      if (notes[idx].on) synth.noteOn(notes[idx].note, 0.85f);
      else synth.noteOff(notes[idx].note);
      ++idx;
    }

    float breath = 0.65f;
    float bend = 0.0f;
    float shade = 0.0f;

    if (t < 2.85) {
      // Smooth ppp -> fff -> pp swell on low E3
      const double u = std::clamp((t - 0.05) / 2.75, 0.0, 1.0);
      breath = 0.08f + 0.90f * static_cast<float>(std::sin(clarinet_dsp::kPi * u));
    } else if (t < 5.5) {
      breath = 0.68f + 0.12f * static_cast<float>(std::sin(2.0 * clarinet_dsp::kPi * 4.5 * t));
    } else if (t < 7.75) {
      breath = 0.78f;
    } else {
      // Half-hole shading + jazz scoop/vibrato on F4
      const double u = std::clamp((t - 7.85) / 1.95, 0.0, 1.0);
      breath = 0.72f * (1.0f - 0.4f * static_cast<float>(u));
      if (u < 0.25) bend = -1.2f * static_cast<float>(1.0 - u / 0.25);
      else bend = 0.14f * static_cast<float>(std::sin(2.0 * clarinet_dsp::kPi * 5.2 * (t - 7.85)));
      shade = 0.5f * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * clarinet_dsp::kPi * u));
    }

    synth.setBreath(breath);
    synth.setPitchBendSemitones(bend);
    synth.setShading(shade);
    synth.processSample(out[2 * i], out[2 * i + 1]);
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::string midi_path;
  std::string out_path = "audition.wav";
  float ir_mix = 0.0f;
  float rev_mix = 0.18f;
  float bend_range = 2.0f;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--midi" && i + 1 < argc) midi_path = argv[++i];
    else if (arg == "-o" && i + 1 < argc) out_path = argv[++i];
    else if (arg == "--ir-mix" && i + 1 < argc) ir_mix = std::stof(argv[++i]);
    else if (arg == "--reverb" && i + 1 < argc) rev_mix = std::stof(argv[++i]);
    else if (arg == "--bend-range" && i + 1 < argc) bend_range = std::stof(argv[++i]);
    else if (arg == "--help") {
      std::cout << "Usage: audition [--midi file.mid] [-o out.wav] [--ir-mix 0..1] [--reverb 0..1] [--bend-range 2]\n";
      return 0;
    }
  }

  constexpr int sr = clarinet_assets::kSampleRate;
  clarinet_dsp::ClarinetSynth synth;
  synth.init(static_cast<float>(sr));
  synth.setBodyIrMix(ir_mix);
  synth.setReverbMix(rev_mix);

  std::vector<float> audio;
  if (midi_path.empty()) {
    std::cout << "Rendering built-in clarinet stress-test phrase -> " << out_path << "\n";
    renderDemo(synth, sr, audio);
  } else {
    std::vector<MidiEvent> events;
    bool has_cc2 = false;
    if (!loadMidiFile(midi_path, sr, events, has_cc2)) {
      std::cerr << "Failed to load MIDI file: " << midi_path << "\n";
      return 1;
    }
    const uint64_t total = events.back().sample + static_cast<uint64_t>(1.5 * sr);
    audio.resize(total * 2);
    size_t idx = 0;

    std::cout << "Rendering " << midi_path << " (" << events.size() << " events, CC2="
              << (has_cc2 ? "yes" : "auto-from-velocity") << ") -> " << out_path << "\n";

    for (uint64_t i = 0; i < total; ++i) {
      while (idx < events.size() && events[idx].sample <= i) {
        const auto& ev = events[idx++];
        if (ev.type == 0x90) {
          const float vel = static_cast<float>(ev.d2) / 127.0f;
          synth.noteOn(ev.d1, vel);
          if (!has_cc2) synth.setBreath(0.20f + 0.75f * vel);
        } else if (ev.type == 0x80) {
          synth.noteOff(ev.d1);
        } else if (ev.type == 0xB0) {
          if (ev.d1 == 2) synth.setBreath(static_cast<float>(ev.d2) / 127.0f);
          else if (ev.d1 == 74) synth.setShading(std::clamp((ev.d2 - 64) / 63.0f, 0.0f, 1.0f));
        } else if (ev.type == 0xE0) {
          const int bend14 = (static_cast<int>(ev.d2) << 7) | ev.d1;
          const float norm = (static_cast<float>(bend14) - 8192.0f) / 8191.0f;
          synth.setPitchBendSemitones(norm * bend_range);
        }
      }
      synth.processSample(audio[2 * i], audio[2 * i + 1]);
    }
  }

  writeWavStereo16(out_path, audio, sr);
  std::cout << "Wrote " << out_path << " (" << (audio.size() / 2) / static_cast<double>(sr) << " s)\n";
  return 0;
}