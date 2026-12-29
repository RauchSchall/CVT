#include "machine.hpp"
#include "audio_output.hpp"
#include "audio_output_level.hpp"
#include "sdl_video.hpp"
#include "renderer.hpp"
#include "xop1_audio.hpp"
#include "xop2_pcm_audio.hpp"
#include "xop2_audio.hpp"
#include "rom_image.hpp"
#include "trace_writer.hpp"
#include "input_script.hpp"
#include "frame_capture.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <thread>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <cstdint>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
volatile std::sig_atomic_t stop_requested = 0;

void request_stop(int) {
    stop_requested = 1;
}

void usage(const char* argv0) {
    std::cerr
        << "Usage: " << argv0 << " ROM.bin [options]\n"
        << "  --trace FILE             write a JSON execution trace\n"
        << "  --input-script FILE      frame-indexed controller JSON\n"
        << "  --capture DIR            write BMP frames into DIR\n"
        << "  --capture-frames LIST    comma-separated frame numbers\n"
        << "  --capture-every N        capture every Nth frame\n"
        << "  --frames N               stop after N frames\n"
        << "  --xresinip 0|1           reset-vector strap (default 0)\n"
        << "  --wav FILE               dump 44.1 kHz stereo 16-bit audio to FILE\n"
        << "  --volume PERCENT         output level 0..400 (default 100)\n"
        << "  --no-audio               do not open an audio device\n"
        << "  --ram-2k                 gate-only: model 2 KiB mirrored program RAM\n"
        << "  --ram-page0f-alias       oracle: alias $0F00-$0FFF onto $0700-$07FF\n"
        << "  --ram-decode NAME        gate decode option (WP2; default full4k)\n"
        << "  --low-ram-mirrors-1000   gate option: mirror $1000-$1FFF onto $0000-$0FFF\n"
        << "  --flash-speed 80|90|100  Spansion S29GL128N speed option (default 100)\n"
        << "  --status-sample-start    gate-only: $2002.D7 at opcode start\n"
        << "  --nmi-no-retrigger       gate-only: never retrigger NMI from $2000\n"
        << "  --nmi-retrigger-always   gate-only: retrigger whenever VSYN visible\n"
        << "  --sprite0-line N         gate-only: set $2002.D6 on scanline N\n";
}

std::uint32_t parse_u32(const std::string_view text, const char* option,
                        bool allow_zero) {
    if (text.empty())
        throw std::runtime_error(std::string(option) + " requires a value");
    std::size_t used = 0;
    unsigned long value = 0;
    try {
        value = std::stoul(std::string(text), &used);
    } catch (const std::exception&) {
        throw std::runtime_error(std::string("invalid value for ") + option +
                                 ": " + std::string(text));
    }
    if (used != text.size() || value > 0xFFFFFFFFul || (!allow_zero && value == 0))
        throw std::runtime_error(std::string("invalid value for ") + option +
                                 ": " + std::string(text));
    return static_cast<std::uint32_t>(value);
}

std::set<std::uint32_t> parse_frame_list(const std::string_view text) {
    std::set<std::uint32_t> frames;
    std::size_t begin = 0;
    while (begin <= text.size()) {
        const auto comma = text.find(',', begin);
        const auto end = comma == std::string_view::npos ? text.size() : comma;
        const auto item = text.substr(begin, end - begin);
        if (item.empty())
            throw std::runtime_error("empty frame number in --capture-frames");
        frames.insert(parse_u32(item, "--capture-frames", true));
        if (comma == std::string_view::npos) break;
        begin = comma + 1;
    }
    return frames;
}

std::string capture_name(const std::string& directory, std::uint32_t frame) {
    std::ostringstream name;
    name << "frame_" << std::setw(6) << std::setfill('0') << frame << ".bmp";
    return (std::filesystem::path(directory) / name.str()).string();
}
}

int main(int argc, char** argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }

    std::string_view rom_path;
    std::string_view trace_path;
    bool ram_2k = false;
    bool ram_page0f_alias = false;
    std::string ram_decode_name;
    bool low_ram_mirrors_1000 = false;
    int flash_speed = 100;
    bool status_sample_start = false;
    bool nmi_no_retrigger = false;
    bool nmi_retrigger_always = false;
    int sprite0_line = -1;
    std::string input_script_path;
    std::string capture_directory;
    std::set<std::uint32_t> capture_frames;
    std::uint32_t capture_every = 0;
    std::uint32_t frame_limit = 0;
    std::uint32_t volume_percent = cvt::kDefaultOutputVolumePercent;
    bool volume_seen = false;
    std::string wav_path;
    bool no_audio = false;
    int xresinip = 0;
    bool xresinip_seen = false;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            auto take_value = [&](const char* option) -> std::string_view {
                if (i + 1 >= argc)
                    throw std::runtime_error(std::string(option) + " requires a value");
                return argv[++i];
            };
            if (arg == "--trace") {
                if (!trace_path.empty()) {
                    usage(argv[0]);
                    return 2;
                }
                trace_path = take_value("--trace");
            } else if (arg == "--input-script") {
                if (!input_script_path.empty()) {
                    usage(argv[0]);
                    return 2;
                }
                input_script_path = std::string(take_value("--input-script"));
            } else if (arg == "--capture") {
                if (!capture_directory.empty()) {
                    usage(argv[0]);
                    return 2;
                }
                capture_directory = std::string(take_value("--capture"));
            } else if (arg == "--capture-frames") {
                if (!capture_frames.empty()) {
                    usage(argv[0]);
                    return 2;
                }
                capture_frames = parse_frame_list(take_value("--capture-frames"));
            } else if (arg == "--capture-every") {
                if (capture_every != 0) {
                    usage(argv[0]);
                    return 2;
                }
                capture_every = parse_u32(take_value("--capture-every"),
                                          "--capture-every", false);
            } else if (arg == "--wav") {
                if (!wav_path.empty()) {
                    usage(argv[0]);
                    return 2;
                }
                wav_path = std::string(take_value("--wav"));
            } else if (arg == "--volume") {
                if (volume_seen) {
                    usage(argv[0]);
                    return 2;
                }
                volume_percent = parse_u32(take_value("--volume"),
                                           "--volume", true);
                if (volume_percent > cvt::kMaxOutputVolumePercent)
                    throw std::runtime_error("--volume must be between 0 and 400");
                volume_seen = true;
            } else if (arg == "--ram-2k") {
                ram_2k = true;
            } else if (arg == "--ram-page0f-alias") {
                ram_page0f_alias = true;
            } else if (arg == "--ram-decode") {
                ram_decode_name = std::string(take_value("--ram-decode"));
            } else if (arg == "--low-ram-mirrors-1000") {
                low_ram_mirrors_1000 = true;
            } else if (arg == "--flash-speed") {
                const std::string text(take_value("--flash-speed"));
                if (text == "80") flash_speed = 80;
                else if (text == "90") flash_speed = 90;
                else if (text == "100") flash_speed = 100;
                else throw std::runtime_error("--flash-speed must be 80, 90 or 100");
            } else if (arg == "--status-sample-start") {
                status_sample_start = true;
            } else if (arg == "--nmi-no-retrigger") {
                nmi_no_retrigger = true;
            } else if (arg == "--nmi-retrigger-always") {
                nmi_retrigger_always = true;
            } else if (arg == "--sprite0-line") {
                sprite0_line = std::stoi(std::string(take_value("--sprite0-line")));
            } else if (arg == "--no-audio") {
                no_audio = true;
            } else if (arg == "--xresinip") {
                if (xresinip_seen) {
                    usage(argv[0]);
                    return 2;
                }
                const std::string text(take_value("--xresinip"));
                if (text == "0") xresinip = 0;
                else if (text == "1") xresinip = 1;
                else throw std::runtime_error("--xresinip must be 0 or 1");
                xresinip_seen = true;
            } else if (arg == "--frames") {
                if (frame_limit != 0) {
                    usage(argv[0]);
                    return 2;
                }
                frame_limit = parse_u32(take_value("--frames"), "--frames", false);
            } else if (!arg.empty() && arg.front() == '-') {
                std::cerr << "Unknown option: " << arg << '\n';
                usage(argv[0]);
                return 2;
            } else if (rom_path.empty()) {
                rom_path = arg;
            } else {
                usage(argv[0]);
                return 2;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "cvt: " << error.what() << '\n';
        return 2;
    }
    if (rom_path.empty()) {
        usage(argv[0]);
        return 2;
    }
    if (capture_directory.empty() &&
        (!capture_frames.empty() || capture_every != 0)) {
        std::cerr << "--capture-frames/--capture-every require --capture\n";
        return 2;
    }

    try {
        const auto image = cvt::RomImage::load(std::string(rom_path));
        cvt::Machine machine(image.bytes(), xresinip);
        machine.bus().set_ram_2k(ram_2k);
        machine.bus().set_ram_page0f_alias_07(ram_page0f_alias);
        if (!ram_decode_name.empty()) {
            cvt::BoardMemory::RamDecode decode{};
            if (!cvt::BoardMemory::parse_ram_decode(ram_decode_name, decode))
                throw std::runtime_error("--ram-decode: unknown decode name: " +
                                         ram_decode_name);
            machine.bus().set_ram_decode(decode);
        }
        if (low_ram_mirrors_1000)
            machine.bus().set_low_ram_mirrors_1000(true);
        if (flash_speed == 80)
            machine.bus().flash_device().set_timing(
                cvt::SpansionFlash::Timing::s29gl128n_80ns());
        else if (flash_speed == 90)
            machine.bus().flash_device().set_timing(
                cvt::SpansionFlash::Timing::s29gl128n_90ns());
        else
            machine.bus().flash_device().set_timing(
                cvt::SpansionFlash::Timing::s29gl128n_100ns());
        machine.bus().set_status_sample_start(status_sample_start);
        machine.bus().ppu().set_nmi_retrigger_mode(
            nmi_no_retrigger ? 1 : (nmi_retrigger_always ? 2 : 0));
        machine.bus().ppu().set_sprite0_line(sprite0_line);
        cvt::SdlAudioOutput audio_output(!no_audio);
        cvt::SdlVideoOutput video_output;
        cvt::Xop1Audio audio;
        cvt::Xop2PcmAudio pcm_audio;
        cvt::Xop2Audio xop2_audio;
        std::uint64_t audio_samples_rendered = 0;
        std::uint64_t clipped_samples = 0;
        std::uint64_t audio_flush_cycle = 0;
        constexpr double sample_rate = 44100.0;
        if (video_output.available()) {
            std::cerr << "Video: SDL window opened; P1 Z/X, Space/Enter, arrows; "
                         "P2 G/H, T/Y, I/K/J/L\n";
        } else {
            std::cerr << "Video unavailable: " << video_output.error()
                      << "; continuing headlessly\n";
        }
        std::ofstream wav_file;
        if (!wav_path.empty()) {
            wav_file.open(wav_path, std::ios::binary | std::ios::trunc);
            if (!wav_file)
                throw std::runtime_error("cannot open WAV output: " + wav_path);
            const auto put16 = [&](std::uint16_t v) {
                wav_file.put(static_cast<char>(v & 0xFF));
                wav_file.put(static_cast<char>((v >> 8) & 0xFF));
            };
            const auto put32 = [&](std::uint32_t v) {
                put16(static_cast<std::uint16_t>(v & 0xFFFF));
                put16(static_cast<std::uint16_t>(v >> 16));
            };
            wav_file.write("RIFF", 4); put32(0);
            wav_file.write("WAVEfmt ", 8); put32(16); put16(1); put16(2);
            put32(static_cast<std::uint32_t>(sample_rate));
            put32(static_cast<std::uint32_t>(sample_rate) * 4); put16(4); put16(16);
            wav_file.write("data", 4); put32(0);
        }
        if (no_audio) {
            std::cerr << "Audio disabled (--no-audio)\n";
        } else if (audio_output.available()) {
            machine.set_audio_capture_enabled(true);
        } else {
            std::cerr << "Audio unavailable: " << audio_output.error()
                      << "; continuing without sound\n";
        }
        if (!wav_path.empty()) machine.set_audio_capture_enabled(true);
        const auto flush_audio = [&]() {
            if (!audio_output.available() && wav_path.empty()) return;
            for (const auto& event : machine.take_audio_events()) {
                audio.push(event);
                pcm_audio.push(event);
                xop2_audio.push(event);
            }
            const auto target_samples = static_cast<std::uint64_t>(
                machine.bus().elapsed_seconds() * sample_rate);
            const auto count = target_samples - audio_samples_rendered;
            if (count == 0) return;
            const double start_time = static_cast<double>(audio_samples_rendered) / sample_rate;
            const auto xop1_samples = audio.render_seconds(
                static_cast<std::size_t>(count), start_time);
            const auto xop2_pcm_samples = pcm_audio.render_seconds(
                static_cast<std::size_t>(count), start_time);
            const auto xop2_rhythm_samples = xop2_audio.render_seconds(
                static_cast<std::size_t>(count), start_time);
            std::vector<std::int16_t> stereo(
                static_cast<std::size_t>(count) * 2);
            clipped_samples += cvt::mix_dacs_to_stereo(
                xop1_samples, xop2_rhythm_samples, xop2_pcm_samples,
                stereo, volume_percent);
            if (wav_file) {
                for (const auto sample : stereo) {
                    wav_file.put(static_cast<char>(sample & 0xFF));
                    wav_file.put(static_cast<char>((sample >> 8) & 0xFF));
                }
            }
            if (audio_output.available()) audio_output.queue(stereo);
            audio_samples_rendered = target_samples;
        };

        std::ofstream trace_file;
        std::unique_ptr<cvt::InstructionTrace> trace;
        if (!trace_path.empty()) {
            trace_file.open(std::string(trace_path), std::ios::out | std::ios::trunc);
            if (!trace_file)
                throw std::runtime_error("cannot open trace output: " +
                                         std::string(trace_path));
            trace = std::make_unique<cvt::InstructionTrace>(trace_file);
    machine.cpu().set_trace_callback(
                &cvt::InstructionTrace::callback, trace.get());
        }

        cvt::InputScript input;
        if (!input_script_path.empty()) {
            input = cvt::InputScript::load(input_script_path);
            std::cerr << "Input script: " << input_script_path << '\n';
        }
        if (!capture_directory.empty()) {
            std::error_code error;
            std::filesystem::create_directories(capture_directory, error);
            if (error) {
                throw std::runtime_error(
                    "cannot create capture directory " + capture_directory +
                    ": " + error.message());
            }
            std::cerr << "Frame capture: " << capture_directory;
            if (!capture_frames.empty() || capture_every != 0)
                std::cerr << " (selective)";
            std::cerr << '\n';
        }
        const bool capture_enabled = !capture_directory.empty();
        const bool selective_capture = !capture_frames.empty() || capture_every != 0;
        std::set<std::uint32_t> captured_frames;
        const auto should_capture = [&](std::uint32_t frame) {
            if (!capture_enabled) return false;
            if (capture_frames.find(frame) != capture_frames.end()) return true;
            return capture_every != 0 && frame % capture_every == 0;
        };
        const auto write_frame = [&](std::uint32_t frame, const std::string& path) {
            const auto rgb = cvt::Renderer::render_frame(machine.bus());
            cvt::write_bmp24(path, rgb, 256, 240);
            captured_frames.insert(frame);
        };

        std::signal(SIGINT, request_stop);
        std::cerr << "CVT running " << image.path().string() << " ("
                  << image.size() << " bytes); Ctrl-C to stop\n";
        const auto start_frame = machine.bus().ppu().frame();
        const auto stop_frame = frame_limit == 0 ? 0 : start_frame + frame_limit;
        auto displayed_frame = start_frame;
        if (!input.empty())
            machine.bus().set_controller(0, input.mask_at(start_frame));
        if (should_capture(start_frame)) {
            const auto rgb = cvt::Renderer::render_frame(machine.bus());
            cvt::write_bmp24(capture_name(capture_directory, start_frame),
                             rgb, 256, 240);
            captured_frames.insert(start_frame);
        }
        // If the SDL renderer could not obtain vsync (software fallback),
        // pace presentation to the VT18 frame rate so scrolling and input
        // sampling do not run at the host's unthrottled rate.
        auto next_present = std::chrono::steady_clock::now();
        // Never present faster than the desktop refresh: a 60.0988 Hz stream
        // on a 60 Hz display necessarily loses one frame every ~10 s, which
        // reads as a hitch in scrolling.  Slightly slower playback is smooth.
        double target_rate = video_output.native_rate();
        const double refresh = video_output.refresh_rate();
        if (refresh > 1.0) {
            // Prefer a refresh divisor (60 on 60/120 Hz panels) so updates
            // land on the same phase every frame; otherwise keep native.
            const double k = std::round(refresh / target_rate);
            if (k >= 1.0) {
                const double candidate = refresh / k;
                if (candidate <= target_rate * 1.002 &&
                    candidate >= target_rate * 0.98)
                    target_rate = candidate;
            }
        }
        const auto frame_period =
            std::chrono::duration<double>(1.0 / target_rate);
        while (!stop_requested && !machine.cpu().halted &&
               (stop_frame == 0 || machine.bus().ppu().frame() < stop_frame)) {
            (void)machine.step();
            const auto frame = machine.bus().ppu().frame();
            if (frame != displayed_frame) {
                displayed_frame = frame;
                if (!input.empty())
                    machine.bus().set_controller(0, input.mask_at(frame));
                const bool capture = should_capture(frame);
                if (video_output.available() || capture) {
                    const auto rgb = cvt::Renderer::render_frame(machine.bus());
                    if (video_output.available()) {
                        video_output.present(rgb);
                        next_present += std::chrono::duration_cast<
                            std::chrono::steady_clock::duration>(frame_period);
                        const auto now = std::chrono::steady_clock::now();
                        if (next_present > now)
                            std::this_thread::sleep_until(next_present);
                        else
                            next_present = now;
                    }
                    if (capture) {
                        cvt::write_bmp24(capture_name(capture_directory, frame),
                                         rgb, 256, 240);
                        captured_frames.insert(frame);
                    }
                }
            }
            if (machine.total_cycles() - audio_flush_cycle >= 8192) {
                if (audio_output.available() || !wav_path.empty()) flush_audio();
                audio_flush_cycle = machine.total_cycles();
                if (!video_output.poll_events(machine.bus())) break;
                if (!input.empty())
                    machine.bus().set_controller(0,
                                                 input.mask_at(displayed_frame));
            }
        }
        flush_audio();
        if (wav_file) {
            const auto data_bytes = static_cast<std::uint32_t>(
                audio_samples_rendered * 2 * sizeof(std::int16_t));
            wav_file.seekp(4);
            const auto put16 = [&](std::uint16_t v) {
                wav_file.put(static_cast<char>(v & 0xFF));
                wav_file.put(static_cast<char>((v >> 8) & 0xFF));
            };
            const auto put32 = [&](std::uint32_t v) {
                put16(static_cast<std::uint16_t>(v & 0xFFFF));
                put16(static_cast<std::uint16_t>(v >> 16));
            };
            put32(36 + data_bytes);
            wav_file.seekp(40);
            put32(data_bytes);
            wav_file.close();
        }

        if (cvt::should_write_final_frame(
                capture_enabled, selective_capture,
                captured_frames.find(displayed_frame) != captured_frames.end())) {
            const auto path = (std::filesystem::path(capture_directory) /
                               "frame_final.bmp").string();
            write_frame(displayed_frame, path);
        }

        if (trace) trace->finish();
        std::cerr << "\nStopped at PC=$" << std::hex << machine.cpu().pc
                  << " after " << std::dec << machine.total_cycles()
                  << " CPU cycles / " << machine.bus().ppu().frame()
                  << " frames\n";
        if (volume_seen)
            std::cerr << "audio: " << clipped_samples
                      << " clipped samples at --volume " << volume_percent
                      << "\n";
        if (machine.bus().pcm_fetches())
            std::cerr << "pcm: " << machine.bus().pcm_fetches()
                      << " fetches, " << machine.bus().pcm_program_bus_fetches()
                      << " from program bus\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "cvt: " << error.what() << '\n';
        return 1;
    }
}
