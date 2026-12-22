#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "clarinet_dsp/clarinet_model.hpp"
#include "clarinet_dsp/telemetry.hpp"

#include <atomic>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#if defined(__APPLE__) || defined(__linux__)
#include <fcntl.h>
#include <poll.h>
#ifdef __APPLE__
#include <IOKit/serial/ioss.h>
#include <sys/ioctl.h>
#endif
#include <termios.h>
#include <unistd.h>
#endif

namespace {

std::atomic<bool> g_running{true};

void handle_signal(int) {
    g_running.store(false, std::memory_order_relaxed);
}

struct AudioContext {
    clarinet_dsp::ClarinetSynth synth;
    clarinet_dsp::AtomicControlBridge control_bridge;
    std::atomic<std::uint64_t> frames_rendered{0};
};

void data_callback(ma_device* device, void* output, const void* /*input*/, ma_uint32 frame_count) {
    auto* ctx = static_cast<AudioContext*>(device->pUserData);
    auto* out_lr = static_cast<float*>(output);
    const clarinet_dsp::ControlState& ctrl = ctx->control_bridge.consume();
    ctx->synth.process_block_stereo_interleaved(ctrl, out_lr, static_cast<std::size_t>(frame_count));
    ctx->frames_rendered.fetch_add(frame_count, std::memory_order_relaxed);
}

void run_builtin_demo(AudioContext& ctx) {
    // Expressive demo phrase: chalumeau melody -> half-hole gliss -> reed-bite vibrato -> clarion leap
    struct Step {
        float midi;
        float breath;
        float bite;
        float shade;
        float reg;
        int   dur_ms;
    };
    const Step phrase[] = {
        {50.0f, 0.45f, 0.50f, 0.00f, 0.0f, 450}, // Concert D3 (chalumeau)
        {53.0f, 0.58f, 0.50f, 0.00f, 0.0f, 350}, // F3
        {57.0f, 0.65f, 0.50f, 0.00f, 0.0f, 350}, // A3
        {60.0f, 0.72f, 0.50f, 0.35f, 0.0f, 400}, // C4 half-hole shaded
        {62.0f, 0.75f, 0.50f, 0.00f, 0.0f, 400}, // D4
        {62.0f, 0.78f, 0.50f, 0.00f, 1.0f, 700}, // A5 clarion overblow (12th leap!)
        {72.0f, 0.68f, 0.50f, 0.00f, 1.0f, 400}, // C5
        {69.0f, 0.55f, 0.50f, 0.00f, 1.0f, 550}, // A4
        {69.0f, 0.00f, 0.50f, 0.00f, 0.0f, 300}, // Breath release
    };

    std::printf("[demo] Playing continuous clarinet audition loop (Ctrl-C to quit)...\n");
    while (g_running.load(std::memory_order_relaxed)) {
        for (const auto& s : phrase) {
            if (!g_running.load(std::memory_order_relaxed)) break;
            const int ticks = s.dur_ms / 5;
            for (int t = 0; t < ticks && g_running.load(std::memory_order_relaxed); ++t) {
                const float u = static_cast<float>(t) / static_cast<float>(ticks);
                clarinet_dsp::ControlState c{};
                c.target_midi = s.midi;
                // Gentle phrasing swell + subtle embouchure bite vibrato on sustained clarion note
                const float env = (s.breath > 0.0f) ? (0.82f + 0.18f * std::sin(clarinet_dsp::kPi * u)) : 0.0f;
                c.breath = s.breath * env;
                c.bite   = (s.dur_ms >= 600) ? (0.50f + 0.08f * std::sin(2.0f * clarinet_dsp::kTwoPi * u)) : s.bite;
                c.half_hole_shade = s.shade * std::sin(clarinet_dsp::kPi * u);
                c.register_key = s.reg;
                ctx.control_bridge.publish(c);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
    }
}

bool run_cobs_fd_reader(AudioContext& ctx, int fd, const char* label) {
    std::printf("[%s] Listening for Mode B COBS packets (Ctrl-C to quit)...\n", label);
    clarinet_dsp::CobsFrameReceiver rx;
    clarinet_dsp::ModeBFrame frame{};
    std::uint8_t buf[256];
    std::uint64_t ok_packets = 0;

    while (g_running.load(std::memory_order_relaxed)) {
#if defined(__APPLE__) || defined(__linux__)
        pollfd input{fd, POLLIN, 0};
        const int ready = ::poll(&input, 1, 100);
        if (ready == 0) {
            // Release a held note when telemetry stops.
            ctx.control_bridge.publish({});
            continue;
        }
        if (ready < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n > 0) {
            for (ssize_t i = 0; i < n; ++i) {
                if (rx.push_byte(buf[i], frame)) {
                    const auto ctrl = clarinet_dsp::ClarinetSynth::control_from_mode_b(frame);
                    ctx.control_bridge.publish(ctrl);
                    if ((++ok_packets % 250u) == 0u) {
                        std::printf("[%s] rx=%llu note=%u breath=%.2f bite=%.2f shade=%.2f\n",
                                    label,
                                    static_cast<unsigned long long>(ok_packets),
                                    static_cast<unsigned>(frame.midi_note),
                                    ctrl.breath, ctrl.bite, ctrl.half_hole_shade);
                    }
                }
            }
        } else if (n == 0) {
            return fd == STDIN_FILENO;
        } else if (errno != EINTR && errno != EAGAIN) {
            return false;
        }
#else
        (void)fd; (void)buf; (void)rx; (void)frame; (void)ok_packets;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
#endif
    }
    return true;
}

#if defined(__APPLE__) || defined(__linux__)
int open_serial_port(const std::string& path, int baud) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;
    struct termios tty{};
    auto fail = [fd]() { ::close(fd); return -1; };
    if (::tcgetattr(fd, &tty) != 0) return fail();
    ::cfmakeraw(&tty);
    tty.c_cflag |= (CLOCAL | CREAD);
#ifdef __APPLE__
    // Darwin accepts non-standard baud rates through IOSSIOSPEED.
    if (::cfsetspeed(&tty, B115200) || ::tcsetattr(fd, TCSANOW, &tty)) return fail();
    speed_t speed = static_cast<speed_t>(baud);
    if (::ioctl(fd, IOSSIOSPEED, &speed) < 0) return fail();
#else
    const speed_t speed = baud == 1500000 ? B1500000 : B2000000;
    if (::cfsetspeed(&tty, speed) || ::tcsetattr(fd, TCSANOW, &tty)) return fail();
#endif
    return fd;
}
#endif

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    std::string mode = "demo";
    std::string serial_path;
    std::string alsa_dev;
    std::string soundbanks_dir;
    int serial_baud = 2000000;
    ma_uint32 period_frames = 64; // 1.33 ms at 48 kHz (use --block 32 for 0.67 ms)

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--demo") {
            mode = "demo";
        } else if (arg == "--stdin-cobs") {
            mode = "stdin";
        } else if ((arg == "--serial" || arg == "--uart") && i + 1 < argc) {
            mode = "serial";
            serial_path = argv[++i];
        } else if (arg == "--baud" && i + 1 < argc) {
            serial_baud = std::atoi(argv[++i]);
        } else if (arg == "--alsa" && i + 1 < argc) {
            alsa_dev = argv[++i];
        } else if (arg == "--soundbanks" && i + 1 < argc) {
            soundbanks_dir = argv[++i];
        } else if (arg == "--block" && i + 1 < argc) {
            period_frames = static_cast<ma_uint32>(std::atoi(argv[++i]));
        } else if (arg == "--help" || arg == "-h") {
            std::printf("Usage: clarinet_audition [--demo | --stdin-cobs | --serial|--uart <dev>] "
                        "[--baud 1500000|2000000] [--alsa <dev>] [--soundbanks <dir>] [--block 32|64|128]\n");
            return 0;
        }
    }
    if ((serial_baud != 1500000 && serial_baud != 2000000) ||
        (period_frames != 32 && period_frames != 64 && period_frames != 128)) {
        std::fprintf(stderr, "Invalid baud or block size. See --help.\n");
        return 1;
    }

    AudioContext ctx{};
    clarinet_dsp::ClarinetConfig cfg{};
    cfg.sample_rate = 48000.0f;
    ctx.synth.init(cfg);
    if (!soundbanks_dir.empty()) {
        const auto path = soundbanks_dir + "/clarinet_body_ir.wav";
        ma_decoder decoder{};
        auto format = ma_decoder_config_init(ma_format_f32, 1, 48000);
        bool loaded = false;
        if (ma_decoder_init_file(path.c_str(), &format, &decoder) == MA_SUCCESS) {
            std::array<float, clarinet_dsp::ClarinetSynth::kMaxBodyTaps + 1> taps{};
            ma_uint64 count = 0;
            const auto status = ma_decoder_read_pcm_frames(&decoder, taps.data(), taps.size(), &count);
            loaded = (status == MA_SUCCESS || status == MA_AT_END) && ctx.synth.set_body_ir(taps.data(), count);
            ma_decoder_uninit(&decoder);
        }
        if (!loaded) std::fprintf(stderr, "Cannot load %s, using built-in formants.\n", path.c_str());
    }

    ma_device_config dev_cfg = ma_device_config_init(ma_device_type_playback);
    dev_cfg.playback.format   = ma_format_f32;
    dev_cfg.playback.channels = 2;
    dev_cfg.sampleRate        = 48000;
    dev_cfg.periodSizeInFrames = period_frames;
    dev_cfg.dataCallback      = data_callback;
    dev_cfg.pUserData         = &ctx;

    ma_device device{};
    ma_device_id output_id{};
    const ma_backend alsa = ma_backend_alsa;
    if (!alsa_dev.empty()) {
        if (alsa_dev.size() >= sizeof(output_id.alsa)) {
            std::fprintf(stderr, "ALSA device name is too long.\n");
            return 1;
        }
        std::memcpy(output_id.alsa, alsa_dev.c_str(), alsa_dev.size() + 1);
        dev_cfg.playback.pDeviceID = &output_id;
    }
    const ma_result result = alsa_dev.empty()
        ? ma_device_init(nullptr, &dev_cfg, &device)
        : ma_device_init_ex(&alsa, 1, nullptr, &dev_cfg, &device);
    if (result != MA_SUCCESS) {
        std::fprintf(stderr, "Failed to initialize miniaudio playback device.\n");
        return 1;
    }

    if (ma_device_start(&device) != MA_SUCCESS) {
        std::fprintf(stderr, "Failed to start miniaudio playback device.\n");
        ma_device_uninit(&device);
        return 1;
    }

    std::printf("Audio running at 48 kHz stereo f32 (block=%u frames, %.2f ms)\n",
                period_frames, 1000.0 * static_cast<double>(period_frames) / 48000.0);

    bool ok = true;
    if (mode == "demo") {
        run_builtin_demo(ctx);
    } else if (mode == "stdin") {
#if defined(__APPLE__) || defined(__linux__)
        ok = run_cobs_fd_reader(ctx, STDIN_FILENO, "stdin-cobs");
#endif
    } else if (mode == "serial") {
#if defined(__APPLE__) || defined(__linux__)
        const int fd = open_serial_port(serial_path, serial_baud);
        if (fd < 0) {
            ok = false;
            std::fprintf(stderr, "Failed to open serial port: %s\n", serial_path.c_str());
        } else {
            ok = run_cobs_fd_reader(ctx, fd, serial_path.c_str());
            ::close(fd);
        }
#endif
    }

    ma_device_uninit(&device);
    return ok ? 0 : 1;
}
