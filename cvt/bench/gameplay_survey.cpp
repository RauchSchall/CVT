// Fast gameplay survey harness for the custom and original VT18 images.
//
// For every manifest row it boots the menu, navigates to the title, launches
// it, applies a deterministic generic controller probe, and captures several
// frames.  It never opens a window or audio device.  The manifest is TSV:
//
//   id <TAB> title <TAB> mode <TAB> list_index <TAB> record_index <TAB> rows_per_page
//
// mode=custom   boot to frame 120, press START once, then move to the row.
// mode=original boot to frame 120, select the genre list, then move to the row.
//
// Outputs one directory per title with frame_XXXX.bmp captures and meta.txt
// (one JSON object) describing navigation, launch state, captures and faults.
//
// This tool is intentionally outside the default test/CI path.

#include "frame_capture.hpp"
#include "machine.hpp"
#include "renderer.hpp"
#include "rom_image.hpp"
#include "audio_output_level.hpp"
#include "envelope.hpp"
#include "xop1_audio.hpp"
#include "xop2_audio.hpp"
#include "xop2_pcm_audio.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

namespace {

constexpr std::uint8_t kA = 0x01, kB = 0x02, kSelect = 0x04, kStart = 0x08;
constexpr std::uint8_t kUp = 0x10, kDown = 0x20, kLeft = 0x40, kRight = 0x80;
constexpr double kCpuHz = 1789772.5;
constexpr std::uint32_t kSampleRate = 44100;

void write_audio_wav(const std::filesystem::path& path, cvt::Machine& machine,
                     std::uint64_t start_cycle,
                     std::uint32_t volume_percent) {
    cvt::Xop1Audio xop1;
    cvt::Xop2PcmAudio pcm;
    cvt::Xop2Audio xop2;
    for (const auto& event : machine.take_audio_events()) {
        xop1.push(event);
        pcm.push(event);
        xop2.push(event);
    }
    const auto end_cycle = machine.total_cycles();
    const auto elapsed = static_cast<double>(end_cycle - start_cycle) / kCpuHz;
    const auto sample_count = static_cast<std::size_t>(elapsed * kSampleRate);
    const auto start_time = static_cast<double>(start_cycle) / kCpuHz;
    const auto left = xop1.render_seconds(sample_count, start_time);
    const auto pcm_samples = pcm.render_seconds(sample_count, start_time);
    const auto right = xop2.render_seconds(sample_count, start_time);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot open WAV: " + path.string());
    const auto put16 = [&](std::uint16_t value) {
        out.put(static_cast<char>(value & 0xFF));
        out.put(static_cast<char>(value >> 8));
    };
    const auto put32 = [&](std::uint32_t value) {
        put16(static_cast<std::uint16_t>(value & 0xFFFF));
        put16(static_cast<std::uint16_t>(value >> 16));
    };
    const auto data_bytes = static_cast<std::uint32_t>(sample_count * 4);
    out.write("RIFF", 4); put32(36 + data_bytes);
    out.write("WAVEfmt ", 8); put32(16); put16(1); put16(2);
    put32(kSampleRate); put32(kSampleRate * 4); put16(4); put16(16);
    out.write("data", 4); put32(data_bytes);
    std::vector<std::int16_t> stereo(sample_count * 2);
    (void)cvt::mix_dacs_to_stereo(left, right, pcm_samples, stereo,
                                  volume_percent);
    for (const auto sample : stereo)
        put16(static_cast<std::uint16_t>(sample));
}

struct Row {
    int id = 0;
    std::string title;
    std::string mode;
    int list_index = 0;
    int record_index = 0;
    int rows_per_page = 8;
};

std::string sanitize(std::string_view text) {
    std::string out;
    for (char c : text) {
        const auto uc = static_cast<unsigned char>(c);
        if ((uc >= '0' && uc <= '9') || (uc >= 'A' && uc <= 'Z') ||
            (uc >= 'a' && uc <= 'z')) {
            out.push_back(static_cast<char>(uc));
        } else if (!out.empty() && out.back() != '_') {
            out.push_back('_');
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) out = "title";
    return out;
}

std::vector<Row> load_manifest(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open manifest: " + path);
    std::vector<Row> rows;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line.front() == '#') continue;
        std::vector<std::string> fields;
        std::size_t begin = 0;
        for (;;) {
            const auto tab = line.find('\t', begin);
            fields.push_back(line.substr(begin, tab == std::string::npos
                                                    ? std::string::npos
                                                    : tab - begin));
            if (tab == std::string::npos) break;
            begin = tab + 1;
        }
        if (fields.size() < 6) {
            throw std::runtime_error("bad manifest row: " + line);
        }
        Row row;
        row.id = std::stoi(fields[0]);
        row.title = fields[1];
        row.mode = fields[2];
        row.list_index = std::stoi(fields[3]);
        row.record_index = std::stoi(fields[4]);
        row.rows_per_page = std::stoi(fields[5]);
        rows.push_back(std::move(row));
    }
    return rows;
}

void step_frames(cvt::Machine& machine, int frames) {
    for (int i = 0; i < frames; ++i) {
        const auto target = machine.bus().ppu().frame() + 1;
        while (machine.bus().ppu().frame() < target &&
               !machine.cpu().halted) {
            (void)machine.step();
        }
    }
}

template <std::size_t N>
std::string feature_addresses(const std::array<bool, N>& used, unsigned base) {
    std::string out = "[";
    bool first = true;
    for (std::size_t i = 0; i < N; ++i) {
        if (!used[i]) continue;
        if (!first) out += ", ";
        first = false;
        char buf[16];
        std::snprintf(buf, sizeof buf, "\"$%04X\"", base + static_cast<unsigned>(i));
        out += buf;
    }
    out += "]";
    return out;
}

template <std::size_t N>
std::string feature_write_histograms(
        const std::array<std::array<std::uint32_t, 0x100>, N>& counts,
        unsigned base) {
    std::ostringstream out;
    out << '{';
    bool first_register = true;
    for (std::size_t reg = 0; reg < N; ++reg) {
        bool has_values = false;
        for (const auto count : counts[reg]) has_values |= count != 0;
        if (!has_values) continue;
        if (!first_register) out << ',';
        first_register = false;
        out << "\"$" << std::uppercase << std::hex << std::setw(4)
            << std::setfill('0') << (base + reg) << "\":{";
        bool first_value = true;
        for (unsigned value = 0; value < 0x100; ++value) {
            if (counts[reg][value] == 0) continue;
            if (!first_value) out << ',';
            first_value = false;
            out << "\"$" << std::setw(2) << value << "\":"
                << std::dec << counts[reg][value] << std::hex;
        }
        out << '}';
    }
    out << '}';
    return out.str();
}

std::string feature_opcode_histograms(
        const std::array<std::uint64_t, 0x100>& counts) {
    std::ostringstream out;
    out << '{';
    bool first = true;
    for (unsigned opcode = 0; opcode < 0x100; ++opcode) {
        if (counts[opcode] == 0) continue;
        if (!first) out << ',';
        first = false;
        out << "\"$" << std::uppercase << std::hex << std::setw(2)
            << std::setfill('0') << opcode << "\":" << std::dec
            << counts[opcode];
    }
    out << '}';
    return out.str();
}

std::string json_escape(std::string_view text);

std::string hex_bytes(const std::uint8_t* data, std::size_t count) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0x0F]);
        out.push_back(kHex[data[i] & 0x0F]);
    }
    return out;
}

template <std::size_t N>
std::string footprint_address_list(const std::array<bool, N>& used,
                                   unsigned base) {
    std::string out = "[";
    bool first = true;
    char buf[16];
    for (std::size_t i = 0; i < N; ++i) {
        if (!used[i]) continue;
        if (!first) out += ", ";
        first = false;
        std::snprintf(buf, sizeof buf, "\"$%04X\"", base + static_cast<unsigned>(i));
        out += buf;
    }
    out += "]";
    return out;
}

void write_footprint_json(const std::filesystem::path& path, int id,
                          const std::string& title,
                          const cvt::MachineBus& bus) {
    const auto& fp = bus.footprint();
    std::ofstream out(path, std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write footprint: " + path.string());
    out << "{\n"
        << "  \"schema\": \"vt18.footprint.v1\",\n"
        << "  \"id\": " << id << ",\n"
        << "  \"title\": \"" << json_escape(title) << "\",\n"
        << "  \"ram\": {\n"
        << "    \"read\": " << footprint_address_list(fp.ram_read, 0x0000) << ",\n"
        << "    \"write\": " << footprint_address_list(fp.ram_write, 0x0000) << ",\n"
        << "    \"read_before_write\": "
        << footprint_address_list(fp.ram_read_before_write, 0x0000) << "\n"
        << "  },\n"
        << "  \"ext_ram\": {\n"
        << "    \"read\": " << footprint_address_list(fp.ext_ram_read, 0x6000) << ",\n"
        << "    \"write\": " << footprint_address_list(fp.ext_ram_write, 0x6000) << ",\n"
        << "    \"read_before_write\": "
        << footprint_address_list(fp.ext_ram_read_before_write, 0x6000) << "\n"
        << "  },\n"
        << "  \"registers\": {\n"
        << "    \"read\": " << footprint_address_list(fp.register_read, 0x2000) << ",\n"
        << "    \"write\": [";
    bool first_reg = true;
    for (std::uint16_t reg = 0x2000; reg <= 0x41FF; ++reg) {
        const auto idx = static_cast<std::size_t>(reg - 0x2000);
        if (!fp.register_write[idx]) continue;
        const auto it = fp.register_write_values.find(reg);
        if (!first_reg) out << ',';
        first_reg = false;
        char buf[16];
        std::snprintf(buf, sizeof buf, "\"$%04X\"", reg);
        out << "\n      {\"address\": " << buf << ", \"values\": [";
        bool first_val = true;
        if (it != fp.register_write_values.end()) {
            for (unsigned v = 0; v < 0x100; ++v) {
                if (!it->second[v]) continue;
                if (!first_val) out << ", ";
                first_val = false;
                std::snprintf(buf, sizeof buf, "\"$%02X\"", v);
                out << buf;
            }
        }
        out << "]}";
    }
    if (!first_reg) out << "\n    ";
    out << "]\n  },\n  \"flash_reads\": [";
    bool first = true;
    for (const auto& [key, stat] : fp.flash_reads) {
        if (!first) out << ',';
        first = false;
        char buf[32];
        out << "\n    {\"bank\": \"" << hex_bytes(key.bank.data(), key.bank.size())
            << "\", ";
        std::snprintf(buf, sizeof buf, "\"cpu\": \"$%04X\", ", key.cpu_address);
        out << buf;
        std::snprintf(buf, sizeof buf, "\"physical\": \"$%06X\", ", key.physical);
        out << buf
            << "\"count\": " << stat.count
            << ", \"first_frame\": " << stat.first_frame
            << ", \"first_pc\": " << stat.first_pc << "}";
    }
    if (!first) out << "\n  ";
    out << "],\n  \"video_flash_reads\": [";
    first = true;
    for (const auto& [key, stat] : fp.video_flash_reads) {
        if (!first) out << ',';
        first = false;
        char buf[32];
        out << "\n    {\"bank\": \""
            << hex_bytes(key.bank.data(), key.bank.size()) << "\", ";
        std::snprintf(buf, sizeof buf, "\"ppu_address\": \"$%04X\", ", key.ppu_address);
        out << buf;
        std::snprintf(buf, sizeof buf, "\"physical\": \"$%06X\", ", key.physical);
        out << buf
            << "\"flags\": " << unsigned(key.flags)
            << ", \"count\": " << stat.count
            << ", \"first_frame\": " << stat.first_frame
            << ", \"first_pc\": " << stat.first_pc << "}";
    }
    if (!first) out << "\n  ";
    out << "],\n  \"flash_writes\": [";
    first = true;
    for (const auto& [key, stat] : fp.flash_space_writes) {
        if (!first) out << ',';
        first = false;
        char buf[32];
        std::snprintf(buf, sizeof buf, "\"address\": \"$%04X\"", key.address);
        out << "\n    {" << buf;
        std::snprintf(buf, sizeof buf, ", \"value\": \"$%02X\"", key.value);
        out << buf << ", \"bank\": \""
            << hex_bytes(key.bank.data(), key.bank.size())
            << "\", \"fwen\": " << (key.fwen ? "true" : "false")
            << ", \"count\": " << stat.count
            << ", \"first_frame\": " << stat.first_frame
            << ", \"first_pc\": " << stat.first_pc << "}";
    }
    if (!first) out << "\n  ";
    out << "],\n  \"bank_switch_events\": [";
    first = true;
    for (const auto& [key, stat] : fp.bank_switch_events) {
        if (!first) out << ',';
        first = false;
        out << "\n    {\"reg\": \"$" << std::uppercase << std::hex
            << std::setw(4) << std::setfill('0') << key.reg << std::dec
            << "\", \"value\": \"$" << std::uppercase << std::hex
            << std::setw(2) << std::setfill('0') << unsigned(key.value)
            << std::dec << "\", \"affected_mask\": "
            << unsigned(key.affected_mask)
            << ", \"code_in_remapped_window\": "
            << (key.code_in_remapped_window ? "true" : "false")
            << ", \"cycles\": " << key.cycles
            << ", \"instructions\": " << key.instructions
            << ", \"count\": " << stat.count
            << ", \"first_frame\": " << stat.first_frame
            << ", \"first_pc\": " << stat.first_pc << "}";
    }
    if (!first) out << "\n  ";
    out << "],\n  \"unresolved_bank_switches\": "
        << bus.footprint_unresolved_bank_switches() << ",\n"
        << "  \"flash_read_pages_1k\": [";
    first = true;
    for (std::size_t i = 0; i < fp.flash_read_pages_1k.size(); ++i) {
        if (!fp.flash_read_pages_1k[i]) continue;
        if (!first) out << ", ";
        first = false;
        out << i;
    }
    out << "]\n}\n";
}

// Z2 hand-off recorder: cycle count, I flag and register state at the RAM
// stub entry, every NMI/IRQ/BRK taken until the first game opcode fetch, and
// the cycle that fetch happens on.  Diagnostic only; installed around the
// launch press and removed afterwards.
struct HandoffRecord {
    struct Irq {
        std::uint64_t cycle;
        std::uint16_t vector;
        std::uint16_t from_pc;
        std::uint8_t kind;   // 0 NMI, 1 IRQ, 2 BRK
        bool i_before;
    };
    cvt::Machine* machine{nullptr};
    bool loader_seen{false}, started{false}, done{false};
    bool enable_low_watch{false};
    bool menu_stub_seen{false}, menu_jumped{false};
    bool blob_seen{false}, blob_jumped{false};
    std::uint16_t loader_pc{0}, stub_pc{0}, game_pc{0};
    std::uint64_t game_frame{0};
    int handoff_slot{-1};
    std::uint16_t menu_stub_pc{0}, menu_target_pc{0};
    std::uint64_t loader_cycle{0}, stub_cycle{0}, game_cycle{0};
    std::uint64_t menu_stub_cycle{0};
    bool menu_stub_i{false};
    std::uint8_t menu_stub_2000{0}, menu_stub_4017{0};
    bool stub_i{false};
    std::uint8_t stub_2000{0}, stub_4017{0};
    std::uint8_t last_opcode{0};
    std::vector<Irq> interrupts;

    void on_opcode(std::uint16_t pc, std::uint8_t opcode) {
        if (!machine) return;
        // The loader dispatch tail writes the vector and jumps through it.
        // Old builds used $03FA/$03FB (np9); stock-like builds use
        // $08CA/$08CB.  Sample before the JMP executes.
        const bool old_vec = machine->bus().read(pc + 1) == 0xFA &&
                             machine->bus().read(pc + 2) == 0x03;
        const bool new_vec = machine->bus().read(pc + 1) == 0xCA &&
                             machine->bus().read(pc + 2) == 0x08;
        const bool low_vec = machine->bus().read(pc + 1) == 0xEA &&
                             machine->bus().read(pc + 2) == 0x03;
        if (handoff_slot < 0 && opcode == 0x6C && pc >= 0xE000 &&
            pc < 0x10000 && (old_vec || new_vec || low_vec)) {
            const auto vec_addr = static_cast<std::uint16_t>(
                low_vec ? 0x03EA : (old_vec ? 0x03FA : 0x08CA));
            const auto p = static_cast<std::uint16_t>(
                machine->bus().ram(vec_addr) |
                (static_cast<std::uint16_t>(
                    machine->bus().ram(static_cast<std::uint16_t>(vec_addr + 1))) << 8));
            if (p >= 0xE8C0 && p < 0xE8C0 + 37 * 0x40)
                handoff_slot = (p - 0xE8C0) / 0x40;
        }
        // The opcode that follows the blob's JMP ($FFFC) is the first game
        // fetch: record it before doing any further classification.
        if (blob_jumped && !done) {
            done = true;
            game_pc = pc;
            game_cycle = machine->total_cycles();
            game_frame = machine->bus().ppu().frame();
            if (enable_low_watch) machine->bus().set_low_watch(true);
            return;
        }
        // Resolve the target of the previous stub JMP on this fetch.
        if (menu_jumped) {
            menu_jumped = false;
            if (pc != menu_stub_pc) {
                const bool inside_stub = pc >= 0x0208 && pc <= 0x02F7;
                if (!inside_stub) {
                    menu_target_pc = pc;
                    if (pc == 0xE000) {
                        loader_seen = true;
                        loader_pc = pc;
                        loader_cycle = machine->total_cycles();
                    } else if (!blob_seen && !loader_seen) {
                        // No loader in the path: the stock stub handed off
                        // directly to the game.
                        started = true;
                        stub_pc = menu_stub_pc;
                        stub_cycle = menu_stub_cycle;
                        stub_i = menu_stub_i;
                        stub_2000 = menu_stub_2000;
                        stub_4017 = menu_stub_4017;
                        done = true;
                        game_pc = pc;
                        game_cycle = machine->total_cycles();
                    }
                }
            }
        }
        // $0208 is the stock-format RAM stub the menu copies; on a custom
        // image it is the trampoline that jumps to the loader at $E000.
        if (!menu_stub_seen && pc == 0x0208) {
            menu_stub_seen = true;
            menu_stub_pc = pc;
            menu_stub_cycle = machine->total_cycles();
            menu_stub_i = machine->cpu().i;
            menu_stub_2000 = machine->bus().ppu().control();
            menu_stub_4017 = machine->bus().sound_register(0x4017);
        }
        if (menu_stub_seen && !menu_jumped && !blob_seen && opcode == 0x6C &&
            pc >= 0x0208 && pc <= 0x02F7)
            menu_jumped = true;
        // The custom loader is entered at its dispatch tail ($E0D3 =
        // JMP ($03FA)) on some builds, and at $E000 (SEI) on others.
        if (!loader_seen && (pc == 0xE000 && opcode == 0x78)) {
            loader_seen = true;
            loader_pc = pc;
            loader_cycle = machine->total_cycles();
        }
        // Custom launch blob (copied to $0900 in stock-like builds, $0300 in
        // older builds).  Its JMP ($FFFC) is the real game hop.
        // The custom loader is entered at its dispatch tail ($E0D3 =
        // JMP ($03FA)) on some builds, and at $E000 (SEI) on others.
        if (!loader_seen && (pc == 0xE000 && opcode == 0x78)) {
            loader_seen = true;
            loader_pc = pc;
            loader_cycle = machine->total_cycles();
        }
        if (!blob_seen && (pc == 0x0300 || pc == 0x0900)) {
            blob_seen = true;
            started = true;
            stub_pc = pc;
            stub_cycle = machine->total_cycles();
            stub_i = machine->cpu().i;
            stub_2000 = machine->bus().ppu().control();
            stub_4017 = machine->bus().sound_register(0x4017);
        }
        if (blob_seen && !blob_jumped && opcode == 0x6C &&
            ((pc >= 0x0300 && pc <= 0x03EF) ||
             (pc >= 0x0900 && pc <= 0x09EF)))
            blob_jumped = true;
        last_opcode = opcode;
    }

    void on_interrupt(std::uint16_t vector, std::uint16_t from_pc,
                      std::uint8_t kind, bool i_before) {
        if (!machine || !started || done) return;
        interrupts.push_back({machine->total_cycles(), vector, from_pc, kind,
                              i_before});
    }

    static void opcode_cb(void* ctx, std::uint16_t pc, std::uint8_t opcode,
                          std::uint8_t) {
        static_cast<HandoffRecord*>(ctx)->on_opcode(pc, opcode);
    }
    static void interrupt_cb(void* ctx, std::uint16_t vector,
                             std::uint16_t from_pc, std::uint8_t kind,
                             bool i_before) {
        static_cast<HandoffRecord*>(ctx)->on_interrupt(vector, from_pc, kind,
                                                       i_before);
    }
};

// Diagnostic timing: shim cycles and NMI duration.  The trace callback is
// installed only when the survey asks for it; normal runs are unchanged.
struct TimingRecord {
    cvt::Machine* machine{nullptr};
    int launch_frame{0};
    std::uint64_t shim_cycles{0}, shim_max_call{0}, shim_calls{0};
    std::uint64_t call_cycles{0};
    bool in_shim{false};
    std::vector<std::uint64_t> frame_shim;
    bool in_nmi{false};
    std::uint64_t nmi_current{0}, nmi_total{0}, nmi_max{0}, nmi_calls{0};
    int nmi_start_frame{0};
    std::uint64_t nmi_unterminated{0};
    std::uint64_t nmi_shim_cycles{0};
    std::vector<std::uint64_t> nmi_shim_frame;
    // Optional per-opcode PC log (CVT_PC_LOG) for offline bank/flow analysis.
    std::ofstream pc_file;
    int pc_from{-1};
    int pc_to{-1};
    bool pc_dump{false};
    int pc_dump_count{0};

    static bool is_shim(std::uint16_t pc) {
        return (pc >= 0x0A20 && pc <= 0x0BFF) ||
               (pc >= 0x0C00 && pc <= 0x0FFF);
    }

    void on_trace(std::uint16_t pc, std::uint8_t opcode,
                  std::uint8_t cycles) {
        if (!machine) return;
        const auto frame = static_cast<int>(machine->bus().ppu().frame());
        if (pc_file.is_open() && (pc_from < 0 || frame >= pc_from) &&
            (pc_to < 0 || frame < pc_to)) {
            pc_file << frame << ',' << pc << ',' << unsigned(opcode) << ','
                    << unsigned(cycles) << '\n';
        }
        if (pc_dump && pc >= 0xFFD0 && pc <= 0xFFD6 && pc_dump_count < 40) {
            ++pc_dump_count;
            std::cerr << "PCDUMP frame=" << frame << " pc=$" << std::hex << pc
                      << " op=$" << unsigned(opcode) << " read=$"
                      << unsigned(machine->bus().read(pc))
                      << " r100=$" << unsigned(machine->bus().bank_register(0x4100))
                      << " r107=$" << unsigned(machine->bus().bank_register(0x4107))
                      << " r10a=$" << unsigned(machine->bus().bank_register(0x410A))
                      << " r10b=$" << unsigned(machine->bus().bank_register(0x410B))
                      << std::dec << '\n';
        }
        const bool shim = is_shim(pc);
        if (in_shim && !shim) {
            in_shim = false;
            if (call_cycles > shim_max_call) shim_max_call = call_cycles;
        }
        if (shim) {
            if (!in_shim) {
                in_shim = true;
                call_cycles = 0;
                ++shim_calls;
            }
            shim_cycles += cycles;
            call_cycles += cycles;
            if (frame >= launch_frame) {
                const auto idx = static_cast<std::size_t>(frame - launch_frame);
                if (idx < frame_shim.size()) frame_shim[idx] += cycles;
            }
        }
        if (in_nmi) {
            if (frame > nmi_start_frame) {
                in_nmi = false;
                ++nmi_unterminated;
            } else {
                nmi_current += cycles;
                if (shim) {
                    nmi_shim_cycles += cycles;
                    if (frame >= launch_frame) {
                        const auto idx = static_cast<std::size_t>(
                            frame - launch_frame);
                        if (idx < nmi_shim_frame.size())
                            nmi_shim_frame[idx] += cycles;
                    }
                }
                if (opcode == 0x40) { // RTI
                    in_nmi = false;
                    ++nmi_calls;
                    nmi_total += nmi_current;
                    if (nmi_current > nmi_max) nmi_max = nmi_current;
                }
            }
        }
    }

    void on_interrupt(std::uint16_t vector) {
        if (vector == 0xFFFA) {
            in_nmi = true;
            nmi_current = 0;
            nmi_start_frame = static_cast<int>(machine->bus().ppu().frame());
        }
    }

    static void trace_cb(void* ctx, std::uint16_t pc, std::uint8_t opcode,
                         std::uint8_t cycles) {
        static_cast<TimingRecord*>(ctx)->on_trace(pc, opcode, cycles);
    }
    static void interrupt_cb(void* ctx, std::uint16_t vector,
                             std::uint16_t, std::uint8_t, bool) {
        static_cast<TimingRecord*>(ctx)->on_interrupt(vector);
    }
};

void press(cvt::Machine& machine, std::uint8_t mask, int hold, int settle) {
    machine.bus().set_controller(0, mask);
    step_frames(machine, hold);
    machine.bus().set_controller(0, 0);
    if (settle > 0) step_frames(machine, settle);
}

void genre(cvt::Machine& machine, int list_index) {
    // Original 240-in-1 genre ring: indices 0..5 clockwise.
    static const std::array<std::vector<std::uint8_t>, 6> sequence{{
        {}, {0x80}, {0x80, 0x80}, {0x20}, {0x20, 0x80}, {0x20, 0x80, 0x80},
    }};
    const auto index = static_cast<std::size_t>(
        std::clamp(list_index, 0, 5));
    for (const auto mask : sequence[index]) press(machine, mask, 3, 10);
}

bool row_to(cvt::Machine& machine, int record_index, int rows_per_page) {
    rows_per_page = std::max(1, rows_per_page);
    const int target_page = record_index / rows_per_page;
    const int target_row = record_index % rows_per_page;
    const bool debug = std::getenv("CVT_SURVEY_DEBUG") != nullptr;
    for (int attempt = 0; attempt < 240; ++attempt) {
        const auto page = machine.bus().ram(0x0385);
        const auto row = machine.bus().ram(0x03D3);
        if (debug && attempt < 64)
            std::cerr << "row_to attempt " << attempt << " page "
                      << int(page) << " row " << int(row)
                      << " target " << target_page << "/" << target_row
                      << "\n";
        if (page == target_page && row == target_row) {
            const char* settle_env = std::getenv("CVT_ROW_SETTLE");
            const int settle = settle_env ? std::max(0, std::atoi(settle_env)) : 40;
            if (settle > 0) step_frames(machine, settle);
            return true;
        }
        const auto before_page = page;
        const auto before_row = row;
        press(machine, kDown, 3, 4);
        const auto start = machine.bus().ppu().frame();
        while (machine.bus().ppu().frame() < start + 30 &&
               machine.bus().ram(0x0385) == before_page &&
               machine.bus().ram(0x03D3) == before_row) {
            if (machine.cpu().halted) break;
            (void)machine.step();
        }
        if (machine.bus().ram(0x0385) == before_page &&
            machine.bus().ram(0x03D3) == before_row) {
            step_frames(machine, 12);
        } else if (machine.bus().ram(0x0385) != before_page) {
            step_frames(machine, 40);
        }
    }
    return machine.bus().ram(0x0385) == target_page &&
           machine.bus().ram(0x03D3) == target_row;
}

std::uint8_t probe_mask(int rel) {
    std::uint8_t mask = 0;
    const auto in = [rel](int start, int length = 4) {
        return rel >= start && rel < start + length;
    };
    // Get past title screens, player selects and simple menus.  The late
    // presses cover long intros and attract loops without changing the
    // probe between titles.
    if (in(18, 4) || in(92, 4) || in(262, 4) || in(702, 4) ||
        in(1240, 4) || in(1800, 4) || in(2200, 4) || in(2600, 4) ||
        in(3000, 4)) mask |= kStart;
    if (in(48, 4) || in(140, 4) || in(322, 4) || in(760, 4) ||
        in(1002, 4) || in(1322, 4) || in(1900, 4) || in(2300, 4) ||
        in(2700, 4) || in(3100, 4)) mask |= kA;
    if (in(200, 4) || in(822, 4) || in(2000, 4) || in(2800, 4))
        mask |= kB;
    if (in(1600, 4) || in(2400, 4) || in(3200, 4)) mask |= kSelect;

    // Movement lane: tap a direction, then attack while moving.
    if (rel >= 400 && rel < 3200) {
        constexpr std::array<std::uint8_t, 8> pattern{
            kRight, static_cast<std::uint8_t>(kRight | kA),
            kUp, static_cast<std::uint8_t>(kUp | kA),
            kLeft, static_cast<std::uint8_t>(kLeft | kA),
            kDown, static_cast<std::uint8_t>(kDown | kB),
        };
        const int slot = (rel - 400) / 26;
        const int within = (rel - 400) % 26;
        if (within < 10) mask |= pattern[static_cast<std::size_t>(slot % 8)];
    }
    return mask;
}

// Deterministic post-launch input script.  Each line is
//   <start_frame> <length> <hex_mask>
// and applies the button mask to [start, start+length) relative to the
// title's launch frame.  Overlapping lines are OR-ed, so a script can hold a
// direction while tapping an attack button.  This lets a C++ survey replay
// exactly the same post-launch sequence that FCEUX was driven with, instead
// of relying on one generic probe for every title.
struct ScriptEntry {
    int start = 0;
    int length = 0;
    std::uint8_t mask = 0;
};

std::vector<ScriptEntry> load_script(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open input script: " + path);
    std::vector<ScriptEntry> out;
    std::string line;
    while (std::getline(in, line)) {
        const auto hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream ls(line);
        ScriptEntry e;
        std::string hex;
        if (!(ls >> e.start >> e.length >> hex)) continue;
        e.mask = static_cast<std::uint8_t>(std::stoul(hex, nullptr, 16));
        out.push_back(e);
    }
    return out;
}

std::uint8_t script_mask(const std::vector<ScriptEntry>& script, int rel) {
    std::uint8_t mask = 0;
    for (const auto& e : script)
        if (rel >= e.start && rel < e.start + e.length) mask |= e.mask;
    return mask;
}

std::uint64_t fnv1a(std::span<const std::uint8_t> data) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto byte : data) {
        h ^= byte;
        h *= 1099511628211ull;
    }
    return h;
}

int colour_count(std::span<const std::uint8_t> rgb) {
    std::set<std::uint32_t> colours;
    for (std::size_t i = 0; i + 2 < rgb.size(); i += 3) {
        colours.insert((static_cast<std::uint32_t>(rgb[i]) << 16) |
                       (static_cast<std::uint32_t>(rgb[i + 1]) << 8) |
                       static_cast<std::uint32_t>(rgb[i + 2]));
    }
    return static_cast<int>(colours.size());
}

// Fraction of 8x8-tile neighbouring pixels that differ.  Random CHR data is
// near 0.8; ordinary NES art is usually well below 0.6.  The survey report
// uses this only as a review hint, never as a verdict.
double tile_transition(std::span<const std::uint8_t> rgb, int width,
                       int height) {
    long long transitions = 0, pairs = 0;
    const auto px = [&](int x, int y) {
        const auto i = static_cast<std::size_t>((y * width + x) * 3);
        return (static_cast<std::uint32_t>(rgb[i]) << 16) |
               (static_cast<std::uint32_t>(rgb[i + 1]) << 8) |
               static_cast<std::uint32_t>(rgb[i + 2]);
    };
    for (int ty = 0; ty < height; ty += 8) {
        for (int tx = 0; tx < width; tx += 8) {
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    if (x + 1 < 8) {
                        ++pairs;
                        transitions += px(tx + x, ty + y) !=
                                       px(tx + x + 1, ty + y);
                    }
                    if (y + 1 < 8) {
                        ++pairs;
                        transitions += px(tx + x, ty + y) !=
                                       px(tx + x, ty + y + 1);
                    }
                }
            }
        }
    }
    return pairs ? static_cast<double>(transitions) /
                       static_cast<double>(pairs)
                 : 0.0;
}

std::string json_escape(std::string_view text) {
    std::string out;
    for (char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x",
                              static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(c);
            }
        }
    }
    return out;
}

struct Capture {
    int rel = 0;
    std::uint32_t frame = 0;
    std::uint64_t hash = 0;
    int colours = 0;
    double transitions = 0.0;
    bool wrote = false;
    bool oam_wrote = false;
    std::string state;
    std::string error;
};

std::uint8_t seeded_byte(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<std::uint8_t>(state >> 24);
}

void seed_power_on_memory(cvt::Machine& machine, std::uint32_t seed) {
    auto state = seed == 0 ? 0x6D2B79F5u : seed;
    auto& bus = machine.bus();
    for (std::uint16_t address = 0; address < 0x1000; ++address)
        bus.set_ram_byte_for_harness(address, seeded_byte(state));
    auto& ppu = bus.ppu();
    auto vram = ppu.vram_data();
    for (auto& byte : vram) byte = seeded_byte(state);
    ppu.set_vram_data(vram);
    for (std::uint16_t address = 0; address < 0x100; ++address) {
        const auto offset = static_cast<std::uint8_t>(address);
        ppu.set_oam_byte(offset, seeded_byte(state));
        ppu.set_palette_byte(offset, seeded_byte(state));
    }
    machine.reset();
}

} // namespace

int main(int argc, char** argv) {
    std::string rom_path, manifest_path, out_dir;
    std::string audio_out_dir;
    int probe_frames = 1500;
    std::uint32_t volume_percent = cvt::kDefaultOutputVolumePercent;
    bool volume_seen = false;
    std::vector<int> capture_offsets{10, 100, 260, 500, 800, 1100, 1400};
    std::string script_path;
    std::string fault_dump_path;
    std::string reglog_path;
    std::string bank_trace_path;
    std::string handoff_path;
    std::string emit_envelope_path;
    std::string envelope_path;
    std::string envelope_exceptions_path;
    bool strict_envelope = false;
    bool seeded_power_on = false;
    std::uint32_t power_on_seed = 0;
    int xresinip = 0;
    bool ram_2k = false;
    bool ram_page0f_alias = false;
    std::string ram_decode_name = "mirror2k";  // T1/T1b hardware default
    bool low_ram_mirrors_1000 = false;
    std::uint32_t flash_addr_stuck_low = 0;
    std::uint32_t flash_addr_stuck_high = 0;
    std::uint32_t flash_addr_open = 0;
    std::uint16_t flash_data_stuck_low = 0;
    std::uint16_t flash_data_stuck_high = 0;
    std::uint16_t flash_data_open = 0;
    std::vector<std::pair<std::uint32_t, std::uint8_t>> flash_weak_flips;
    int flash_speed = 100;
    bool status_sample_start = false;
    bool strict_aperture = false;
    bool ram_mirror_0800 = false;
    bool no_external_chr_ram = true;  // G4 hardware-faithful default
    bool no_runtime_direct_bank = false;
    std::string sram_mode = "a9";  // a9|none|2k|4k|8k
    std::string ext_window = "a9"; // a9|ram8k|alias4k|open00|openff|openbus|flash-alias
    bool aperture_d5_from_write = false;
    bool a000_invert = false;
    bool ppu_read_open_bus = false;
    int tsyn_precedence = 0;
    int unknown_411c_mode = 0;
    bool ram_watch = false;
    bool ext_ram_watch = false;
    std::string low_watch_ranges_arg;
    bool timing = false;
    double cpu_skew_percent = 0.0;
    int scanline_offset = 0;
    std::string chr_upload_log_path;
    bool align_game_start = false;
    bool dump_chr = false;
    bool dump_ram = false;
    bool footprint = false;
    std::string ram_init;          // random[:N]|00|ff|aa|55
    std::string ext_ram_init;      // random[:N]|00|ff|aa|55
    std::uint32_t ram_init_seed = 1;
    std::uint32_t ext_ram_init_seed = 1;
    bool nmi_no_retrigger = false;
    bool nmi_retrigger_always = false;
    int sprite0_line = -1;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string(arg) +
                                                        " needs a value");
            return argv[++i];
        };
        if (arg == "--rom") rom_path = value();
        else if (arg == "--manifest") manifest_path = value();
        else if (arg == "--out") out_dir = value();
        else if (arg == "--audio-out") audio_out_dir = value();
        else if (arg == "--volume") {
            if (volume_seen) throw std::runtime_error("--volume specified more than once");
            const auto text = value();
            std::size_t used = 0;
            const auto parsed = std::stoul(text, &used);
            if (used != text.size() || parsed > cvt::kMaxOutputVolumePercent)
                throw std::runtime_error("--volume must be between 0 and 400");
            volume_percent = static_cast<std::uint32_t>(parsed);
            volume_seen = true;
        }
        else if (arg == "--probe") probe_frames = std::stoi(value());
        else if (arg == "--fault-dump") fault_dump_path = value();
        else if (arg == "--reglog") reglog_path = value();
        else if (arg == "--bank-trace") bank_trace_path = value();
        else if (arg == "--handoff-log") handoff_path = value();
        else if (arg == "--footprint") footprint = true;
        else if (arg == "--emit-envelope") emit_envelope_path = value();
        else if (arg == "--envelope") envelope_path = value();
        else if (arg == "--envelope-exceptions") envelope_exceptions_path = value();
        else if (arg == "--strict-envelope") strict_envelope = true;
        else if (arg == "--script") script_path = value();
        else if (arg == "--xresinip") {
            const auto text = value();
            if (text == "0") xresinip = 0;
            else if (text == "1") xresinip = 1;
            else throw std::runtime_error("--xresinip must be 0 or 1");
        }
        else if (arg == "--ram-2k") ram_2k = true;
        else if (arg == "--ram-page0f-alias") ram_page0f_alias = true;
        else if (arg == "--ram-decode") ram_decode_name = value();
        else if (arg.rfind("--ram-decode=", 0) == 0)
            ram_decode_name = std::string(arg.substr(13));
        else if (arg == "--low-ram-mirrors-1000")
            low_ram_mirrors_1000 = true;
        else if (arg == "--flash-addr-stuck-low")
            flash_addr_stuck_low = static_cast<std::uint32_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-addr-stuck-high")
            flash_addr_stuck_high = static_cast<std::uint32_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-addr-open")
            flash_addr_open = static_cast<std::uint32_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-data-stuck-low")
            flash_data_stuck_low = static_cast<std::uint16_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-data-stuck-high")
            flash_data_stuck_high = static_cast<std::uint16_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-data-open")
            flash_data_open = static_cast<std::uint16_t>(
                std::stoul(value(), nullptr, 0));
        else if (arg == "--flash-weak-flip") {
            const auto text = value();
            const auto colon = text.find(':');
            if (colon == std::string::npos)
                throw std::runtime_error("--flash-weak-flip needs ADDR:MASK");
            const auto addr = static_cast<std::uint32_t>(
                std::stoul(text.substr(0, colon), nullptr, 0));
            const auto mask = static_cast<std::uint8_t>(
                std::stoul(text.substr(colon + 1), nullptr, 0));
            flash_weak_flips.emplace_back(addr, mask);
        }
        else if (arg == "--flash-speed") {
            const auto text = value();
            if (text == "80") flash_speed = 80;
            else if (text == "90") flash_speed = 90;
            else if (text == "100") flash_speed = 100;
            else throw std::runtime_error(
                "--flash-speed must be 80, 90 or 100");
        }
        else if (arg.rfind("--flash-speed=", 0) == 0) {
            const auto text = std::string(arg.substr(14));
            if (text == "80") flash_speed = 80;
            else if (text == "90") flash_speed = 90;
            else if (text == "100") flash_speed = 100;
            else throw std::runtime_error(
                "--flash-speed must be 80, 90 or 100");
        }
        else if (arg == "--strict-aperture") strict_aperture = true;
        else if (arg == "--ram-mirror-0800") ram_mirror_0800 = true;
        else if (arg == "--no-external-chr-ram") no_external_chr_ram = true;
        else if (arg == "--allow-external-chr-ram") no_external_chr_ram = false;
        else if (arg == "--no-runtime-direct-bank") no_runtime_direct_bank = true;
        else if (arg == "--ext-window") {
            ext_window = value();
            if (ext_window != "a9" && ext_window != "ram8k" &&
                ext_window != "alias4k" && ext_window != "open00" &&
                ext_window != "openff" && ext_window != "openbus" &&
                ext_window != "flash-alias")
                throw std::runtime_error(
                    "--ext-window must be a9, ram8k, alias4k, open00, openff, "
                    "openbus or flash-alias");
        }
        else if (arg.rfind("--ext-window=", 0) == 0) {
            ext_window = arg.substr(13);
            if (ext_window != "a9" && ext_window != "ram8k" &&
                ext_window != "alias4k" && ext_window != "open00" &&
                ext_window != "openff" && ext_window != "openbus" &&
                ext_window != "flash-alias")
                throw std::runtime_error(
                    "--ext-window must be a9, ram8k, alias4k, open00, openff, "
                    "openbus or flash-alias");
        }
        else if (arg == "--sram") {
            sram_mode = value();
            if (sram_mode != "a9" && sram_mode != "none" &&
                sram_mode != "2k" && sram_mode != "4k" &&
                sram_mode != "8k")
                throw std::runtime_error(
                    "--sram must be a9, none, 2k, 4k or 8k");
        }
        else if (arg.rfind("--sram=", 0) == 0) {
            sram_mode = std::string(arg.substr(7));
            if (sram_mode != "a9" && sram_mode != "none" &&
                sram_mode != "2k" && sram_mode != "4k" &&
                sram_mode != "8k")
                throw std::runtime_error(
                    "--sram must be a9, none, 2k, 4k or 8k");
        }
        else if (arg == "--aperture-d5-from-write")
            aperture_d5_from_write = true;
        else if (arg == "--a000-invert") a000_invert = true;
        else if (arg == "--extended-read-open-bus") ppu_read_open_bus = true;
        else if (arg == "--ram-watch") ram_watch = true;
        else if (arg == "--ext-ram-watch") ext_ram_watch = true;
        else if (arg == "--low-watch") low_watch_ranges_arg = value();
        else if (arg == "--timing") timing = true;
        else if (arg == "--skew-percent")
            cpu_skew_percent = std::stod(value());
        else if (arg.rfind("--skew-percent=", 0) == 0)
            cpu_skew_percent = std::stod(std::string(arg.substr(15)));
        else if (arg == "--scanline-offset")
            scanline_offset = std::stoi(value());
        else if (arg.rfind("--scanline-offset=", 0) == 0)
            scanline_offset = std::stoi(std::string(arg.substr(18)));
        else if (arg == "--chr-upload-log") chr_upload_log_path = value();
        else if (arg == "--align-game-start") align_game_start = true;
        else if (arg == "--chr-dump") dump_chr = true;
        else if (arg == "--ram-dump") dump_ram = true;
        else if (arg == "--tsyn-precedence") {
            const auto text = value();
            if (text == "410b") tsyn_precedence = 0;
            else if (text == "4101") tsyn_precedence = 1;
            else if (text == "both") tsyn_precedence = 2;
            else throw std::runtime_error(
                "--tsyn-precedence must be 410b, 4101 or both");
        }
        else if (arg.rfind("--tsyn-precedence=", 0) == 0) {
            const auto text = std::string(arg.substr(18));
            if (text == "410b") tsyn_precedence = 0;
            else if (text == "4101") tsyn_precedence = 1;
            else if (text == "both") tsyn_precedence = 2;
            else throw std::runtime_error(
                "--tsyn-precedence must be 410b, 4101 or both");
        }
        else if (arg == "--411c-unknown") {
            const auto text = value();
            if (text == "keep") unknown_411c_mode = 0;
            else if (text == "on") unknown_411c_mode = 1;
            else if (text == "off") unknown_411c_mode = 2;
            else throw std::runtime_error(
                "--411c-unknown must be keep, on or off");
        }
        else if (arg.rfind("--411c-unknown=", 0) == 0) {
            const auto text = std::string(arg.substr(15));
            if (text == "keep") unknown_411c_mode = 0;
            else if (text == "on") unknown_411c_mode = 1;
            else if (text == "off") unknown_411c_mode = 2;
            else throw std::runtime_error(
                "--411c-unknown must be keep, on or off");
        }
        else if (arg.rfind("--ram-init=", 0) == 0)
            ram_init = std::string(arg.substr(11));
        else if (arg == "--ram-init") ram_init = value();
        else if (arg.rfind("--ram-init-seed=", 0) == 0)
            ram_init_seed = static_cast<std::uint32_t>(
                std::stoul(std::string(arg.substr(16))));
        else if (arg == "--ram-init-seed")
            ram_init_seed = static_cast<std::uint32_t>(std::stoul(value()));
        else if (arg.rfind("--ext-ram-init=", 0) == 0)
            ext_ram_init = std::string(arg.substr(15));
        else if (arg == "--ext-ram-init") ext_ram_init = value();
        else if (arg.rfind("--ext-ram-init-seed=", 0) == 0)
            ext_ram_init_seed = static_cast<std::uint32_t>(
                std::stoul(std::string(arg.substr(20))));
        else if (arg == "--ext-ram-init-seed")
            ext_ram_init_seed = static_cast<std::uint32_t>(std::stoul(value()));
        else if (arg == "--status-sample-start") status_sample_start = true;
        else if (arg == "--nmi-no-retrigger") nmi_no_retrigger = true;
        else if (arg == "--nmi-retrigger-always") nmi_retrigger_always = true;
        else if (arg == "--sprite0-line") sprite0_line = std::stoi(value());
        else if (arg == "--power-on-seed") {
            power_on_seed = static_cast<std::uint32_t>(std::stoul(value()));
            seeded_power_on = true;
        }
        else if (arg == "--captures") {
            capture_offsets.clear();
            std::stringstream ss(value());
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) capture_offsets.push_back(std::stoi(item));
            }
        } else {
            std::cerr << "usage: cvt_survey --rom IMAGE --manifest TSV "
                         "--out DIR [--probe FRAMES] [--captures LIST] "
                         "[--script FILE] [--audio-out DIR] "
                         "[--volume PERCENT] "
                         "[--input-level auto|high|low] "
                         "[--input-latch on|off] [--power-on-seed N] "
                         "[--xresinip 0|1] [--align-game-start] [--chr-dump]\n";
            return 2;
        }
    }
    if (rom_path.empty() || manifest_path.empty() || out_dir.empty()) {
        std::cerr << "usage: cvt_survey --rom IMAGE --manifest TSV --out DIR "
                     "[--probe FRAMES] [--captures LIST] [--script FILE] "
                     "[--audio-out DIR] "
                     "[--volume PERCENT] "
                     "[--input-level auto|high|low] [--input-latch on|off] "
                     "[--power-on-seed N] [--xresinip 0|1] [--align-game-start] [--chr-dump]\n";
        return 2;
    }

    try {
        const auto rows = load_manifest(manifest_path);
        std::map<int,int> mapper_by_id;
        {
            std::ifstream cat(std::filesystem::path("custom_rom/work/catalog.json"));
            if (cat) {
                std::stringstream ss; ss << cat.rdbuf();
                const std::string txt = ss.str();
                // minimal parse: find "id": N ... "mapper": M pairs
                std::size_t pos = 0;
                while ((pos = txt.find("\"id\"", pos)) != std::string::npos) {
                    const auto colon = txt.find(':', pos);
                    const auto comma = txt.find(',', colon);
                    if (colon == std::string::npos || comma == std::string::npos) break;
                    const int id = std::stoi(txt.substr(colon + 1, comma - colon - 1));
                    const auto mp = txt.find("\"mapper\"", comma);
                    if (mp == std::string::npos) break;
                    const auto mc = txt.find(':', mp);
                    const auto mend = txt.find_first_of(",}", mc);
                    const int mapper = std::stoi(txt.substr(mc + 1, mend - mc - 1));
                    mapper_by_id[id] = mapper;
                    pos = mend;
                }
            }
        }
        const auto script = script_path.empty()
            ? std::vector<ScriptEntry>{}
            : load_script(script_path);
        const auto image = cvt::RomImage::load(rom_path);
        cvt::bench::Envelope emitted_envelope;
        cvt::bench::Envelope checked_envelope;
        const bool check_envelope = !envelope_path.empty();
        const bool emit_envelope = !emit_envelope_path.empty();
        if (strict_envelope && !check_envelope)
            throw std::runtime_error("--strict-envelope needs --envelope FILE");
        if (check_envelope) checked_envelope = cvt::bench::load_envelope(envelope_path);
        std::vector<cvt::bench::Exception> exceptions;
        if (!envelope_exceptions_path.empty())
            exceptions = cvt::bench::load_exceptions(envelope_exceptions_path);
        bool envelope_failed = false;
        std::filesystem::create_directories(out_dir);
        std::cout << "survey: " << rows.size() << " titles, rom=" << rom_path
                  << " probe=" << probe_frames << " frames xresinip="
                  << xresinip << "\n";
        for (const auto& row : rows) {
            std::ostringstream dir_name;
            dir_name << std::setw(3) << std::setfill('0') << row.id << "_"
                     << sanitize(row.title);
            const auto dir = std::filesystem::path(out_dir) / dir_name.str();
            std::filesystem::create_directories(dir);

            cvt::Machine machine(image.bytes(), xresinip);
            machine.bus().set_footprint_enabled(footprint);
            machine.bus().set_ram_2k(ram_2k);
            machine.bus().set_ram_page0f_alias_07(ram_page0f_alias);
            if (!low_watch_ranges_arg.empty()) {
                std::stringstream ls(low_watch_ranges_arg);
                std::string item;
                while (std::getline(ls, item, ',')) {
                    if (item.empty()) continue;
                    auto dash = item.find('-');
                    if (dash == std::string::npos)
                        throw std::runtime_error("--low-watch range needs lo-hi");
                    auto lo = static_cast<std::uint16_t>(
                        std::stoul(item.substr(0, dash), nullptr, 16));
                    auto hi = static_cast<std::uint16_t>(
                        std::stoul(item.substr(dash + 1), nullptr, 16));
                    machine.bus().add_low_watch_range(lo, hi);
                }
            }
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
            {
                cvt::SpansionFlash::PinFaults pf;
                pf.address_stuck_low = flash_addr_stuck_low;
                pf.address_stuck_high = flash_addr_stuck_high;
                pf.address_open = flash_addr_open;
                pf.data_stuck_low = flash_data_stuck_low;
                pf.data_stuck_high = flash_data_stuck_high;
                pf.data_open = flash_data_open;
                machine.bus().flash_device().set_pin_faults(pf);
                for (const auto& [addr, mask] : flash_weak_flips)
                    machine.bus().flash_device().add_weak_cell_flip(addr, mask);
                if (flash_addr_stuck_low || flash_addr_stuck_high ||
                    flash_addr_open || flash_data_stuck_low ||
                    flash_data_stuck_high || flash_data_open ||
                    !flash_weak_flips.empty())
                    machine.reset();
            }
            machine.bus().set_status_sample_start(status_sample_start);
            if (ram_mirror_0800) machine.bus().set_ram_mirror_0800(true);
            machine.bus().set_no_external_chr_ram(no_external_chr_ram);
            machine.bus().set_strict_aperture(strict_aperture);
            machine.bus().set_cpu_speed_scale(1.0 + cpu_skew_percent / 100.0);
            machine.bus().set_scanline_offset(scanline_offset);
            machine.bus().set_aperture_d5_from_write(aperture_d5_from_write);
            machine.bus().set_a000_invert(a000_invert);
            machine.bus().set_ppu_read_open_bus(ppu_read_open_bus);
            machine.bus().set_tsyn_precedence(tsyn_precedence);
            machine.bus().set_411c_unknown(unknown_411c_mode);
            if (sram_mode == "none")
                machine.bus().set_sram_mode(
                    cvt::MachineBus::SramMode::none);
            else if (sram_mode == "2k")
                machine.bus().set_sram_mode(
                    cvt::MachineBus::SramMode::size2k);
            else if (sram_mode == "4k")
                machine.bus().set_sram_mode(
                    cvt::MachineBus::SramMode::size4k);
            else if (sram_mode == "8k")
                machine.bus().set_sram_mode(
                    cvt::MachineBus::SramMode::size8k);
            if (ext_window == "ram8k")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::ram8k);
            else if (ext_window == "alias4k")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::alias4k);
            else if (ext_window == "open00")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::open00);
            else if (ext_window == "openff")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::openff);
            else if (ext_window == "openbus")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::openbus);
            else if (ext_window == "flash-alias")
                machine.bus().set_ext_window(
                    cvt::MachineBus::ExtWindow::flash_alias);
            const int mapper_code =
                row.mode == "custom" && mapper_by_id.count(row.id)
                    ? mapper_by_id[row.id] : 4;
            machine.bus().set_mapper_code(mapper_code);
            auto fill_bank = [](const std::string& spec, std::uint32_t seed,
                                auto&& setter) {
                if (spec == "00" || spec == "0" || spec == "zero") {
                    for (std::uint16_t a = 0; a < 0x1000; ++a) setter(a, 0x00);
                } else if (spec == "ff" || spec == "aa" || spec == "55") {
                    const std::uint8_t fill = spec == "ff" ? 0xFF
                        : (spec == "aa" ? 0xAA : 0x55);
                    for (std::uint16_t a = 0; a < 0x1000; ++a) setter(a, fill);
                } else if (spec.rfind("random", 0) == 0) {
                    std::uint32_t s = seed ? seed : 1;
                    if (spec.size() > 6 && spec[6] == ':')
                        s = static_cast<std::uint32_t>(
                            std::stoul(spec.substr(7)));
                    if (s == 0) s = 1;
                    for (std::uint16_t a = 0; a < 0x1000; ++a) {
                        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                        setter(a, static_cast<std::uint8_t>(s >> 24));
                    }
                }
            };
            fill_bank(ram_init, ram_init_seed, [&](std::uint16_t a,
                                                   std::uint8_t v) {
                machine.bus().set_ram_byte_for_harness(a, v);
            });
            if (!ext_ram_init.empty()) {
                // Fill the 8 KiB extension RAM storage via addresses
                // $6000-$7FFF; harness API uses the offset index.
                std::uint8_t ext[0x2000];
                std::fill(std::begin(ext), std::end(ext), 0x00);
                if (ext_ram_init == "00" || ext_ram_init == "0" ||
                    ext_ram_init == "zero") {
                    for (auto& b : ext) b = 0x00;
                } else if (ext_ram_init == "ff" || ext_ram_init == "aa" ||
                           ext_ram_init == "55") {
                    const std::uint8_t fill = ext_ram_init == "ff" ? 0xFF
                        : (ext_ram_init == "aa" ? 0xAA : 0x55);
                    for (auto& b : ext) b = fill;
                } else if (ext_ram_init.rfind("random", 0) == 0) {
                    std::uint32_t s = ext_ram_init_seed ? ext_ram_init_seed : 1;
                    if (ext_ram_init.size() > 6 && ext_ram_init[6] == ':')
                        s = static_cast<std::uint32_t>(
                            std::stoul(ext_ram_init.substr(7)));
                    if (s == 0) s = 1;
                    for (auto& b : ext) {
                        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                        b = static_cast<std::uint8_t>(s >> 24);
                    }
                }
                for (std::uint16_t a = 0; a < 0x2000; ++a)
                    machine.bus().set_external_ram_byte_for_harness(a, ext[a]);
            }
            machine.bus().ppu().set_nmi_retrigger_mode(
                nmi_no_retrigger ? 1 : (nmi_retrigger_always ? 2 : 0));
            machine.bus().ppu().set_sprite0_line(sprite0_line);
            if (check_envelope || emit_envelope)
                machine.bus().set_io_access_log_enabled(true);
            if (seeded_power_on)
                seed_power_on_memory(machine, power_on_seed);
            machine.bus().set_controller(0, 0);
            if (!reglog_path.empty())
                machine.bus().set_register_log_enabled(true);
            if (!bank_trace_path.empty())
                machine.bus().set_bank_trace_enabled(true);
            if (!chr_upload_log_path.empty())
                machine.bus().set_chr_upload_log(true);

            bool menu_ok = false;
            int launch_frame = 0;
            std::uint16_t launch_pc = 0;
            unsigned long nmi_at_launch = 0;
            std::array<std::uint64_t, 0x100> launch_opcode_counts{};
            std::string fault;
            std::vector<Capture> captures;
            struct Sample {
                int rel = 0;
                std::uint64_t frame = 0;
                std::uint16_t pc = 0;
                std::uint64_t cycles = 0;
                std::uint8_t page = 0, row = 0;
            };
            std::vector<Sample> samples;
            std::uint32_t final_frame = 0;
            std::uint64_t audio_start_cycle = 0;
            bool audio_started = false;
            std::uint16_t final_pc = 0;
            std::uint64_t final_cycles = 0;
            bool final_halted = false;
            int launch_ram_0f7f = 0;
            int launch_reg_4100 = 0;
            int launch_pressed_level = 0;
            std::uint16_t reset_vector = 0, nmi_vector = 0, irq_vector = 0;
            TimingRecord timing_rec;
            const char* pc_log_env = std::getenv("CVT_PC_LOG");
            const bool pc_log = pc_log_env && *pc_log_env;
            const bool pc_dump_env = std::getenv("CVT_PC_DUMP") != nullptr;
            if (timing || pc_log || pc_dump_env) {
                timing_rec.machine = &machine;
                timing_rec.frame_shim.assign(
                    static_cast<std::size_t>(probe_frames) + 16, 0);
                timing_rec.nmi_shim_frame.assign(
                    static_cast<std::size_t>(probe_frames) + 16, 0);
                if (pc_log) {
                    timing_rec.pc_file.open(pc_log_env,
                                            std::ios::out | std::ios::trunc);
                    if (const char* from = std::getenv("CVT_PC_FROM"))
                        timing_rec.pc_from = std::atoi(from);
                    if (const char* to = std::getenv("CVT_PC_TO"))
                        timing_rec.pc_to = std::atoi(to);
                }
                timing_rec.pc_dump = std::getenv("CVT_PC_DUMP") != nullptr;
                machine.cpu().set_trace_callback(&TimingRecord::trace_cb,
                                                 &timing_rec);
                machine.cpu().set_interrupt_callback(
                    &TimingRecord::interrupt_cb, &timing_rec);
            }
            struct FaultTrace {
                std::uint64_t frame = 0;
                std::uint16_t pc = 0;
                std::uint8_t sp = 0;
                std::uint8_t r100 = 0, r105 = 0;
                std::uint8_t r107 = 0, r108 = 0, r109 = 0;
                std::uint8_t r10a = 0, r10b = 0;
                std::uint8_t scramble = 0;
            };
            std::array<FaultTrace, 128> fault_trace{};
            std::size_t fault_count = 0, fault_next = 0;
            const auto record_fault = [&] {
                auto& e = fault_trace[fault_next];
                e.frame = machine.bus().ppu().frame();
                e.pc = machine.cpu().pc;
                e.sp = machine.cpu().sp;
                e.r100 = machine.bus().bank_register(0x4100);
                e.r105 = machine.bus().bank_register(0x4105);
                e.r107 = machine.bus().bank_register(0x4107);
                e.r108 = machine.bus().bank_register(0x4108);
                e.r109 = machine.bus().bank_register(0x4109);
                e.r10a = machine.bus().bank_register(0x410A);
                e.r10b = machine.bus().bank_register(0x410B);
                e.scramble = static_cast<std::uint8_t>(
                    (machine.bus().scramble_enabled() ? 1u : 0u) |
                    ((machine.bus().scramble_mode_code() & 3u) << 1));
                fault_next = (fault_next + 1) % fault_trace.size();
                if (fault_count < fault_trace.size()) ++fault_count;
            };
            HandoffRecord handoff;
            try {
                step_frames(machine, 120);
                {
                    const auto rgb = cvt::Renderer::render_frame(machine.bus());
                    cvt::write_bmp24(
                        (dir / "stage_00_console_selector.bmp").string(),
                        rgb, 256, 240);
                }
                if (row.mode == "original") genre(machine, row.list_index);
                press(machine, kStart, 3, 40);
                menu_ok = row_to(machine, row.record_index, row.rows_per_page);
                {
                    const auto rgb = cvt::Renderer::render_frame(machine.bus());
                    cvt::write_bmp24(
                        (dir / "stage_01_selected_before_launch.bmp").string(),
                        rgb, 256, 240);
                }
                if (!timing && (!handoff_path.empty() ||
                                no_runtime_direct_bank || ram_watch ||
                                align_game_start ||
                                !low_watch_ranges_arg.empty())) {
                    handoff.enable_low_watch = !low_watch_ranges_arg.empty();
                    handoff.machine = &machine;
                    machine.cpu().set_trace_callback(
                        &HandoffRecord::opcode_cb, &handoff);
                    machine.cpu().set_interrupt_callback(
                        &HandoffRecord::interrupt_cb, &handoff);
                }
                const char* start_hold_env = std::getenv("CVT_START_HOLD");
                const int start_hold = start_hold_env
                    ? std::max(1, std::atoi(start_hold_env)) : 20;
                press(machine, kStart, start_hold, 0);
                launch_frame = static_cast<int>(machine.bus().ppu().frame());
                launch_pc = machine.cpu().pc;
                timing_rec.launch_frame = launch_frame;
                nmi_at_launch = machine.nmi_taken();
                // Opcode census boundary: everything counted up to here is the
                // boot/menu path; the delta from here on is the game itself.
                launch_opcode_counts = machine.bus().features().opcode_counts;
                if (!audio_out_dir.empty()) {
                    audio_start_cycle = machine.total_cycles();
                    machine.set_audio_capture_enabled(true);
                    audio_started = true;
                }
                launch_ram_0f7f = machine.bus().ram(0x0F7F);
                launch_reg_4100 = machine.bus().bank_register(0x4100);
                launch_pressed_level = machine.bus().input_pressed_level();
                int timeline_origin = launch_frame;
                if (align_game_start) {
                    // Run the menu handoff (loader clear/copy/launch blob) to
                    // the first game opcode, then make the first full PPU
                    // frame after that entry the script/capture origin.  This
                    // removes the constant ~6-frame loader skew relative to a
                    // standalone FCEUX run without changing launch-frame
                    // metadata or the default (unflagged) survey timeline.
                    machine.bus().set_controller(0, 0);
                    std::uint64_t guard = 0;
                    while (!handoff.done && guard++ < 2000000ull)
                        machine.step();
                    if (!handoff.done)
                        throw std::runtime_error("align-game-start: handoff not reached");
                    timeline_origin = static_cast<int>(handoff.game_frame) + 1;
                    while (static_cast<int>(machine.bus().ppu().frame()) <
                           timeline_origin)
                        machine.step();
                    if (handoff_path.empty() && !ram_watch &&
                        low_watch_ranges_arg.empty() && !pc_log &&
                        !pc_dump_env)
                        machine.cpu().set_trace_callback(nullptr, nullptr);
                }
                const auto vector_at = [&](std::uint16_t address) {
                    return static_cast<std::uint16_t>(
                        machine.bus().read_vector(address) |
                        (static_cast<std::uint16_t>(
                            machine.bus().read_vector(
                                static_cast<std::uint16_t>(address + 1)))
                         << 8));
                };
                reset_vector = vector_at(0xFFFC);
                nmi_vector = vector_at(0xFFFA);
                irq_vector = vector_at(0xFFFE);

                std::size_t next_capture = 0;
                bool ram_watch_armed = false;
                bool ext_watch_armed = false;
                int last_frame = launch_frame;
                const bool debug = std::getenv("CVT_SURVEY_DEBUG") != nullptr;
                const int timeline_base = timeline_origin;
                for (int rel = 1; rel <= probe_frames; ++rel) {
                    machine.bus().set_controller(
                        0, script.empty() ? probe_mask(rel)
                                          : script_mask(script, rel));
                    if (ram_watch && !ram_watch_armed && rel > 4 &&
                        row.id != 276) {
                        machine.bus().set_ram_window_watch(true);
                        ram_watch_armed = true;
                    }
                    if (ext_ram_watch && !ext_watch_armed && rel > 4 &&
                        row.id != 276) {
                        machine.bus().set_ext_ram_watch(true);
                        ext_watch_armed = true;
                    }
                    const auto target = static_cast<std::uint64_t>(
                        timeline_base + rel);
                    const auto pc_before = machine.cpu().pc;
                    const auto cycles_before = machine.total_cycles();
                    bool bank_lock_set = false;
                    while (machine.bus().ppu().frame() < target &&
                           !machine.cpu().halted) {
                        record_fault();
                        (void)machine.step();
                        if (no_runtime_direct_bank && !bank_lock_set &&
                            handoff.done && mapper_code != 0 &&
                            mapper_code != 4) {
                            machine.bus().set_runtime_bank_lock(true);
                            bank_lock_set = true;
                        }
                    }
                    // One probe unit is one emulated frame.
                    const auto frame = machine.bus().ppu().frame();
                    if (debug && rel <= 3) {
                        std::cerr << "    rel=" << rel
                                  << " pc=$" << std::hex << pc_before
                                  << "->$" << machine.cpu().pc
                                  << std::dec << " frame=" << frame
                                  << " cyc+="
                                  << (machine.total_cycles() - cycles_before)
                                  << " scan=" << machine.bus().ppu().scanline()
                                  << " dot=" << machine.bus().ppu().dot()
                                  << " halted=" << machine.cpu().halted
                                  << "\n";
                    }
                    if (frame < target && machine.cpu().halted) {
                        throw std::runtime_error("CPU halted");
                    }
                    last_frame = static_cast<int>(frame);
                    if (rel % 60 == 0 || rel == 1) {
                        samples.push_back(Sample{rel, frame, machine.cpu().pc,
                                                 machine.total_cycles(),
                                                 machine.bus().ram(0x0385),
                                                 machine.bus().ram(0x03D3)});
                    }
                    if (next_capture < capture_offsets.size() &&
                        rel == capture_offsets[next_capture]) {
                        Capture cap;
                        cap.rel = rel;
                        cap.frame = frame;
                        try {
                            const auto rgb = cvt::Renderer::render_frame(
                                machine.bus());
                            cap.hash = fnv1a(rgb);
                            cap.colours = colour_count(rgb);
                            cap.transitions = tile_transition(rgb, 256, 240);
                            std::ostringstream name;
                            name << "frame_" << std::setw(4)
                                 << std::setfill('0') << rel << ".bmp";
                            cvt::write_bmp24((dir / name.str()).string(), rgb,
                                             256, 240);
                            cap.wrote = true;
                            // Byte-level instrumentation: the completed
                            // frame's sprite table plus the PPU register
                            // state the frame was rendered with.  OAM is
                            // taken from the scanline-0 snapshot because
                            // the live table may already belong to the next
                            // frame; fall back to live OAM when no history
                            // is available.
                            std::array<std::uint8_t, 256> oam{};
                            const auto* snap =
                                machine.bus().ppu().scanline_state_for_render(0);
                            for (unsigned i = 0; i < 256; ++i)
                                oam[i] = snap
                                    ? snap->oam[i]
                                    : machine.bus().ppu().oam_byte(
                                          static_cast<std::uint8_t>(i));
                            std::ostringstream oam_name;
                            oam_name << "oam_" << std::setw(4)
                                     << std::setfill('0') << rel << ".bin";
                            std::ofstream oam_out(dir / oam_name.str(),
                                                  std::ios::binary);
                            oam_out.write(
                                reinterpret_cast<const char*>(oam.data()),
                                static_cast<std::streamsize>(oam.size()));
                            cap.oam_wrote = oam_out.good();
                            // CHR address-space contents at capture time
                            // ($0000-$1FFF).  This is the byte-level
                            // counterpart of FCEUX ppu.readbyterange(0x0000,
                            // 0x2000) and decides whether a garbled glyph is
                            // wrong pattern data or wrong tilemap.
                            if (dump_ram) {
                                std::ostringstream ram_name;
                                ram_name << "ram_" << std::setw(4)
                                         << std::setfill('0') << rel << ".bin";
                                std::ofstream ram_out(dir / ram_name.str(),
                                                      std::ios::binary);
                                for (unsigned a = 0; a < 0x0800; ++a)
                                    ram_out.put(static_cast<char>(
                                        machine.bus().ram(
                                            static_cast<std::uint16_t>(a))));
                            }
                            if (dump_chr) {
                                std::ostringstream chr_name;
                                chr_name << "chr_" << std::setw(4)
                                         << std::setfill('0') << rel << ".bin";
                                std::ofstream chr_out(dir / chr_name.str(),
                                                      std::ios::binary);
                                for (unsigned off = 0; off < 0x2000; ++off) {
                                    const auto byte =
                                        machine.bus().ppu_vram_read(
                                            static_cast<std::uint16_t>(off),
                                            false, 0, true);
                                    chr_out.put(static_cast<char>(byte));
                                }
                            }
                            // Raster journal for the captured frame: every
                            // register/VRAM write the game made during
                            // visible time, with line and dot.
                            {
                                std::ostringstream ev_name;
                                ev_name << "events_" << std::setw(4)
                                        << std::setfill('0') << rel << ".csv";
                                std::ofstream ev_out(dir / ev_name.str());
                                ev_out << "line,dot,kind,address,value,aux,"
                                          "scroll_x,scroll_y\n";
                                ev_out << machine.bus().raster_events_csv();
                            }
                            // Per-line PPU state for the captured frame: this
                            // is what the renderer actually used, so a split
                            // or scroll-latch problem is visible directly.
                            {
                                std::ostringstream ln_name;
                                ln_name << "lines_" << std::setw(4)
                                        << std::setfill('0') << rel << ".csv";
                                std::ofstream ln_out(dir / ln_name.str());
                                ln_out << "frame,line,control,mask,scroll_x,scroll_y,"
                                          "video_address,video_latch,scroll_latch,"
                                          "bank_4100,bank_4105,bank_4106,ext0,"
                                          "ext1,ext2,ext3,ext4,ext5,ext6,ext7,"
                                          "ext8,ext9,ext10\n";
                                for (unsigned line = 0;
                                     line < machine.bus().ppu().total_scanlines();
                                     ++line) {
                                    const auto* st =
                                        machine.bus().ppu()
                                            .scanline_state_for_render(
                                                static_cast<std::uint16_t>(line));
                                    if (!st) continue;
                                    ln_out << frame << ',' << line << ','
                                           << unsigned(st->control)
                                           << ',' << unsigned(st->mask) << ','
                                           << unsigned(st->scroll_x) << ','
                                           << unsigned(st->scroll_y) << ','
                                           << st->video_address << ','
                                           << unsigned(st->video_latch) << ','
                                           << unsigned(st->scroll_latch) << ','
                                           << unsigned(st->bank_4100) << ','
                                           << unsigned(st->bank_4105) << ','
                                           << unsigned(st->bank_4106) << ','
                                           << unsigned(st->extended[0]) << ','
                                           << unsigned(st->extended[1]);
                                    for (unsigned e = 2; e < 11; ++e)
                                        ln_out << ',' << unsigned(
                                            st->extended[e]);
                                    ln_out << '\n';
                                }
                            }
                            // PPU palette bytes as the completed frame used
                            // them (offsets 0x00-0x1F), for byte-level
                            // comparison with FCEUX $3F00-$3F1F.
                            if (snap) {
                                std::ostringstream pal_name;
                                pal_name << "pal_" << std::setw(4)
                                         << std::setfill('0') << rel << ".bin";
                                std::ofstream pal_out(dir / pal_name.str(),
                                                      std::ios::binary);
                                static_assert(
                                    std::tuple_size_v<
                                        std::remove_cv_t<decltype(
                                            snap->palette)>> >= 256,
                                    "palette snapshot must hold 256 bytes");
                                pal_out.write(
                                    reinterpret_cast<const char*>(
                                        snap->palette.data()),
                                    snap->palette.size());
                            }
                            // Full PPU VRAM at capture time (16 KiB).  The
                            // mapped 2 KiB NT view below cannot reach the
                            // HV-mode page at $2800; this dump can.
                            {
                                std::ostringstream vr_name;
                                vr_name << "vram_" << std::setw(4)
                                        << std::setfill('0') << rel << ".bin";
                                std::ofstream vr_out(dir / vr_name.str(),
                                                     std::ios::binary);
                                const auto& vd = machine.bus().ppu().vram_data();
                                vr_out.write(
                                    reinterpret_cast<const char*>(vd.data()),
                                    static_cast<std::streamsize>(vd.size()));
                            }
                            // Nametable contents (2 KiB of mapped offsets).
                            // Comparing these with FCEUX $2000-$27FF shows
                            // whether a visible artifact is tilemap or CHR.
                            {
                                std::ostringstream nt_name;
                                nt_name << "nt_" << std::setw(4)
                                        << std::setfill('0') << rel << ".bin";
                                std::ofstream nt_out(dir / nt_name.str(),
                                                     std::ios::binary);
                                for (unsigned off = 0; off < 0x800; ++off) {
                                    const auto byte =
                                        machine.bus().ppu_vram_read(
                                            static_cast<std::uint16_t>(
                                                0x2000 + off));
                                    nt_out.put(static_cast<char>(byte));
                                }
                            }
                            std::uint64_t oam_hash = 1469598103934665603ull;
                            for (const auto byte : oam) {
                                oam_hash ^= byte;
                                oam_hash *= 1099511628211ull;
                            }
                            const auto control =
                                snap ? snap->control
                                     : machine.bus().ppu().read_register(0);
                            const auto mask =
                                snap ? snap->mask
                                     : machine.bus().ppu().read_register(1);
                            const auto bank0 = snap ? snap->bank_4100
                                                    : machine.bus().bank_register(0x4100);
                            const auto bank5 = snap ? snap->bank_4105
                                                    : machine.bus().bank_register(0x4105);
                            const auto bank6 = snap ? snap->bank_4106
                                                    : machine.bus().bank_register(0x4106);
                            std::ostringstream state;
                            state << "\"oam\": \"" << std::hex
                                  << std::setw(16) << std::setfill('0')
                                  << oam_hash << std::dec << "\""
                                  << ", \"ppu\": {\"control\": "
                                  << static_cast<unsigned>(control)
                                  << ", \"mask\": "
                                  << static_cast<unsigned>(mask)
                                  << ", \"scroll_x\": "
                                  << static_cast<unsigned>(
                                         snap ? snap->scroll_x
                                              : machine.bus().ppu().scroll_x())
                                  << ", \"scroll_y\": "
                                  << static_cast<unsigned>(
                                         snap ? snap->scroll_y
                                              : machine.bus().ppu().scroll_y())
                                  << ", \"bank4100\": "
                                  << static_cast<unsigned>(bank0)
                                  << ", \"bank4105\": "
                                  << static_cast<unsigned>(bank5)
                                  << ", \"bank4106\": "
                                  << static_cast<unsigned>(bank6) << "}";
                            std::ostringstream zp;
                            zp << "\"zp14\": " << int(machine.bus().ram(0x14))
                               << ", \"zp15\": " << int(machine.bus().ram(0x15))
                               << ", \"zp16\": " << int(machine.bus().ram(0x16));
                            cap.state = state.str() + ", " + zp.str();
                        } catch (const std::exception& error) {
                            cap.error = error.what();
                        }
                        captures.push_back(std::move(cap));
                        ++next_capture;
                    }
                    if (machine.cpu().halted) break;
                }
                if (!handoff_path.empty()) {
                    machine.cpu().set_trace_callback(nullptr, nullptr);
                    machine.cpu().set_interrupt_callback(nullptr, nullptr);
                    std::filesystem::create_directories(handoff_path);
                    std::ofstream hf(std::filesystem::path(handoff_path) /
                                         (dir_name.str() + ".json"),
                                     std::ios::trunc);
                    hf << "{\n"
                       << "  \"loader_seen\": "
                       << (handoff.loader_seen ? "true" : "false") << ",\n"
                       << "  \"loader_pc\": " << handoff.loader_pc << ",\n"
                       << "  \"loader_cycle\": " << handoff.loader_cycle
                       << ",\n"
                       << "  \"menu_stub_pc\": " << handoff.menu_stub_pc
                       << ",\n"
                       << "  \"menu_stub_cycle\": " << handoff.menu_stub_cycle
                       << ",\n"
                       << "  \"menu_target_pc\": " << handoff.menu_target_pc
                       << ",\n"
                       << "  \"blob_seen\": "
                       << (handoff.blob_seen ? "true" : "false") << ",\n"
                       << "  \"started\": "
                       << (handoff.started ? "true" : "false") << ",\n"
                       << "  \"stub_pc\": " << handoff.stub_pc << ",\n"
                       << "  \"stub_cycle\": " << handoff.stub_cycle << ",\n"
                       << "  \"stub_i\": " << (handoff.stub_i ? 1 : 0)
                       << ",\n"
                       << "  \"stub_2000\": " << unsigned(handoff.stub_2000)
                       << ",\n"
                       << "  \"stub_4017\": " << unsigned(handoff.stub_4017)
                       << ",\n"
                       << "  \"done\": " << (handoff.done ? "true" : "false")
                       << ",\n"
                       << "  \"game_pc\": " << handoff.game_pc << ",\n"
                       << "  \"handoff_slot\": " << handoff.handoff_slot << ",\n"
                       << "  \"game_cycle\": " << handoff.game_cycle << ",\n"
                       << "  \"loader_duration\": "
                       << (handoff.loader_seen && handoff.started
                               ? static_cast<long long>(handoff.stub_cycle) -
                                     static_cast<long long>(handoff.loader_cycle)
                               : 0)
                       << ",\n"
                       << "  \"handoff_duration\": "
                       << (handoff.started && handoff.done
                               ? static_cast<long long>(handoff.game_cycle) -
                                     static_cast<long long>(handoff.stub_cycle)
                               : 0)
                       << ",\n"
                       << "  \"interrupts\": [";
                    for (std::size_t i = 0; i < handoff.interrupts.size();
                         ++i) {
                        const auto& e = handoff.interrupts[i];
                        if (i) hf << ',';
                        hf << "{\"cycle\":" << e.cycle
                           << ",\"vector\":" << e.vector
                           << ",\"from_pc\":" << e.from_pc
                           << ",\"kind\":" << unsigned(e.kind)
                           << ",\"i_before\":" << (e.i_before ? 1 : 0)
                           << '}';
                    }
                    hf << "]\n}\n";
                }
                final_frame = machine.bus().ppu().frame();
                final_pc = machine.cpu().pc;
                final_cycles = machine.total_cycles();
                final_halted = machine.cpu().halted;
                (void)last_frame;
            } catch (const std::exception& error) {
                fault = error.what();
                final_frame = machine.bus().ppu().frame();
                final_pc = machine.cpu().pc;
                final_cycles = machine.total_cycles();
                final_halted = machine.cpu().halted;
                std::ostringstream trace;
                trace << "FAULT " << fault << "\n"
                      << "  reset=$" << std::hex << reset_vector
                      << " nmi=$" << nmi_vector
                      << " irq=$" << irq_vector << std::dec << "\n";
                for (std::size_t i = 0; i < fault_count; ++i) {
                    const auto index = (fault_next + fault_trace.size() -
                                        fault_count + i) %
                                       fault_trace.size();
                    const auto& e = fault_trace[index];
                    trace << "  f" << e.frame << " pc=$" << std::hex
                          << e.pc << " sp=$" << static_cast<unsigned>(e.sp)
                          << " 4100=$" << static_cast<unsigned>(e.r100)
                          << " 4105=$" << static_cast<unsigned>(e.r105)
                          << " 4107=$" << static_cast<unsigned>(e.r107)
                          << " 4108=$" << static_cast<unsigned>(e.r108)
                          << " 4109=$" << static_cast<unsigned>(e.r109)
                          << " 410A=$" << static_cast<unsigned>(e.r10a)
                          << " 410B=$" << static_cast<unsigned>(e.r10b)
                          << " scr=" << static_cast<unsigned>(e.scramble)
                          << std::dec << "\n";
                }
                std::cerr << trace.str();
                if (!fault_dump_path.empty()) {
                    auto& cpu = machine.cpu();
                    auto& bus = machine.bus();
                    std::ofstream fd(fault_dump_path);
                    fd << "fault: " << fault << "\n"
                       << "frame=" << final_frame << " pc=$" << std::hex
                       << cpu.pc << " a=$" << (unsigned)cpu.a << " x=$"
                       << (unsigned)cpu.x << " y=$" << (unsigned)cpu.y
                       << " sp=$" << (unsigned)cpu.sp << " p=$"
                       << (unsigned)cpu.status() << std::dec << "\n";
                    fd << "bank:";
                    for (unsigned r = 0x4100; r <= 0x411F; ++r)
                        fd << " $" << std::hex << (unsigned)
                           bus.bank_register(r) << std::dec;
                    fd << "\n";
                    // Fault page, three views: raw bus byte, swap45,
                    // cheertone (the two opcode-fetch transforms).
                    const auto base =
                        static_cast<std::uint16_t>(cpu.pc & 0xFF00);
                    for (std::uint16_t a = base; a < base + 0x100; ++a) {
                        if ((a & 0xF) == 0)
                            fd << std::hex << std::setw(4)
                               << std::setfill('0') << a << ":";
                        const auto b = bus.read(a);
                        const auto b45 = static_cast<std::uint8_t>(
                            (b & 0xCF) | (((b >> 4) & 1) << 5) |
                            (((b >> 5) & 1) << 4));
                        auto bct = b;
                        bct = static_cast<std::uint8_t>(
                            (bct & 0xF9) | (((bct >> 2) & 1) << 1) |
                            (((bct >> 1) & 1) << 2));
                        bct = static_cast<std::uint8_t>(
                            (bct & 0x3F) | (((b >> 6) & 1) << 7) |
                            (((b >> 7) & 1) << 6));
                        fd << ' ' << std::hex << std::setw(2)
                           << std::setfill('0') << (unsigned)b << ' '
                           << (unsigned)b45 << ' ' << (unsigned)bct;
                        if ((a & 0xF) == 0xF) fd << "\n";
                    }
                    fd << std::dec;
                    // Pages of every PC in the fault trace ring, same views.
                    std::vector<std::uint16_t> pages;
                    for (std::size_t i = 0; i < fault_count; ++i) {
                        const auto index = (fault_next + fault_trace.size() -
                                            fault_count + i) %
                                           fault_trace.size();
                        const auto page = static_cast<std::uint16_t>(
                            fault_trace[index].pc & 0xFF00);
                        if (std::find(pages.begin(), pages.end(), page) ==
                            pages.end())
                            pages.push_back(page);
                    }
                    for (const auto page : pages) {
                        if (page == base) continue;
                        for (std::uint16_t a = page; a < page + 0x100; ++a) {
                            if ((a & 0xF) == 0)
                                fd << std::hex << std::setw(4)
                                   << std::setfill('0') << a << ":";
                            const auto b = bus.read(a);
                            const auto b45 = static_cast<std::uint8_t>(
                                (b & 0xCF) | (((b >> 4) & 1) << 5) |
                                (((b >> 5) & 1) << 4));
                            auto bct = b;
                            bct = static_cast<std::uint8_t>(
                                (bct & 0xF9) | (((bct >> 2) & 1) << 1) |
                                (((bct >> 1) & 1) << 2));
                            bct = static_cast<std::uint8_t>(
                                (bct & 0x3F) | (((b >> 6) & 1) << 7) |
                                (((b >> 7) & 1) << 6));
                            fd << ' ' << std::hex << std::setw(2)
                               << std::setfill('0') << (unsigned)b << ' '
                               << (unsigned)b45 << ' ' << (unsigned)bct;
                            if ((a & 0xF) == 0xF) fd << "\n";
                        }
                        fd << std::dec;
                    }
                    fd << "stack(sp+1..sp+0x10):";
                    for (unsigned off = 1; off <= 0x10; ++off)
                        fd << " " << std::hex << std::setw(2)
                           << std::setfill('0')
                           << (unsigned)bus.ram(
                                static_cast<std::uint16_t>(cpu.sp + off));
                    fd << "\n";
                    fd << "zeropage(0x00..0x5F):" << std::dec;
                    for (unsigned off = 0x00; off <= 0x5F; ++off) {
                        if ((off & 0xF) == 0)
                            fd << "\n  $" << std::hex << std::setw(2)
                               << std::setfill('0') << off << ":";
                        fd << ' ' << std::hex << std::setw(2)
                           << std::setfill('0')
                           << (unsigned)bus.ram(off);
                    }
                    fd << "\n";
                    for (std::size_t i = 0; i < fault_count; ++i) {
                        const auto index = (fault_next + fault_trace.size() -
                                            fault_count + i) %
                                           fault_trace.size();
                        const auto& e = fault_trace[index];
                        fd << "step f" << e.frame << " pc=$" << std::hex
                           << e.pc << " sp=$"
                           << static_cast<unsigned>(e.sp)
                           << " scr=" << static_cast<unsigned>(e.scramble)
                           << std::dec << "\n";
                    }
                }
            } catch (...) {
                fault = "unknown exception";
                final_frame = machine.bus().ppu().frame();
                final_pc = machine.cpu().pc;
                final_cycles = machine.total_cycles();
                final_halted = machine.cpu().halted;
            }

            if (audio_started) {
                try {
                    const auto audio_dir =
                        std::filesystem::path(audio_out_dir) / dir_name.str();
                    std::filesystem::create_directories(audio_dir);
                    write_audio_wav(audio_dir / "audio_cvt.wav", machine,
                                    audio_start_cycle, volume_percent);
                } catch (const std::exception& error) {
                    fault = std::string("audio capture: ") + error.what();
                }
            }

            if (!bank_trace_path.empty()) {
                std::filesystem::create_directories(bank_trace_path);
                std::ofstream bt(std::filesystem::path(bank_trace_path) /
                                     (dir_name.str() + ".csv"),
                                 std::ios::trunc);
                bt << "cycle,frame,pc,address,value,p8000,pa000,pc000,pe000\n";
                for (const auto& e : machine.bus().bank_trace())
                    bt << e.cycle << ',' << e.frame << ',' << e.pc << ','
                       << e.address << ',' << unsigned(e.value) << ','
                       << e.p8000 << ',' << e.pa000 << ',' << e.pc000 << ','
                       << e.pe000 << '\n';
            }
            if (!chr_upload_log_path.empty()) {
                std::filesystem::create_directories(chr_upload_log_path);
                std::ofstream cu(
                    std::filesystem::path(chr_upload_log_path) /
                        (dir_name.str() + ".csv"),
                    std::ios::trunc);
                cu << "cycle,frame,line,dot,pc,ppu_address,value,src,dst,len\n";
                for (const auto& e : machine.bus().chr_upload_log())
                    cu << e.cycle << ',' << e.frame << ',' << e.line << ','
                       << e.dot << ',' << e.pc << ',' << e.ppu_address << ','
                       << unsigned(e.value) << ',' << e.src << ',' << e.dst
                       << ',' << e.len << '\n';
            }
            if (!reglog_path.empty()) {
                // Full PPU/bank register journal, including vblank writes
                // (the raster journal only covers visible scanlines).  One
                // file per title so a multi-title manifest keeps every log.
                std::filesystem::create_directories(reglog_path);
                std::ofstream rl(std::filesystem::path(reglog_path) /
                                     (dir_name.str() + ".csv"),
                                 std::ios::trunc);
                rl << "frame,line,dot,cpu_cycle,address,value,aux,"
                      "scroll_x,pc,scramble\n";
                for (const auto& e : machine.bus().register_log())
                    rl << e.frame << ',' << e.line << ',' << e.dot << ','
                       << e.cpu_cycle << ',' << e.address << ','
                       << unsigned(e.value) << ',' << unsigned(e.aux) << ','
                       << unsigned(e.scroll_x) << ',' << e.pc << ','
                       << unsigned(e.scramble) << '\n';
            }
            std::vector<cvt::bench::Violation> envelope_violations;
            if (check_envelope) {
                envelope_violations = cvt::bench::envelope_violations(
                    checked_envelope, machine.bus().io_access_log());
                for (const auto& v : envelope_violations) {
                    if (strict_envelope &&
                        !cvt::bench::exception_allows(exceptions, v)) {
                        std::cerr << "ENVELOPE " << row.id << " " << row.title
                                  << " " << (v.write ? "write" : "read")
                                  << " $" << std::hex << std::uppercase
                                  << std::setw(4) << std::setfill('0')
                                  << v.address << std::dec
                                  << " value=" << unsigned(v.value)
                                  << " pc=$" << std::hex << v.pc << std::dec
                                  << " frame=" << v.frame
                                  << " count=" << v.count << "\n";
                        envelope_failed = true;
                    }
                }
            }
            if (emit_envelope) {
                const auto& f = machine.bus().features();
                for (unsigned i = 0; i < 0x200; ++i) {
                    emitted_envelope.read[i] |= f.io_read[i];
                    emitted_envelope.write[i] |= f.io_write[i];
                }
                for (unsigned reg = 0; reg < 0x20; ++reg)
                    for (unsigned value = 0; value < 0x100; ++value)
                        if (f.bank_write_values[reg][value])
                            emitted_envelope.allow_value(
                                static_cast<std::uint16_t>(0x4100 + reg),
                                static_cast<std::uint8_t>(value));
                for (unsigned value = 0; value < 0x100; ++value) {
                    if (f.pcm_write_values[0][value])
                        emitted_envelope.allow_value(0x4030,
                            static_cast<std::uint8_t>(value));
                    if (f.pcm_write_values[1][value])
                        emitted_envelope.allow_value(0x4031,
                            static_cast<std::uint8_t>(value));
                    if (f.pcm_write_values[2][value])
                        emitted_envelope.allow_value(0x4035,
                            static_cast<std::uint8_t>(value));
                }
            }
            if (footprint)
                write_footprint_json(dir / "footprint.json", row.id,
                                     row.title, machine.bus());
            std::ofstream meta(dir / "meta.txt");
            meta << "{\n"
                 << "  \"id\": " << row.id << ",\n"
                 << "  \"title\": \"" << json_escape(row.title) << "\",\n"
                 << "  \"mode\": \"" << json_escape(row.mode) << "\",\n"
                 << "  \"list_index\": " << row.list_index << ",\n"
                 << "  \"record_index\": " << row.record_index << ",\n"
                 << "  \"rows_per_page\": " << row.rows_per_page << ",\n"
                 << "  \"probe\": " << probe_frames << ",\n"
                 << "  \"power_on_seed\": "
                 << (seeded_power_on ? std::to_string(power_on_seed) : "null")
                 << ",\n"
                 << "  \"ext_window\": \"" << ext_window << "\",\n"
                 << "  \"flips\": {\"sram\": \"" << sram_mode
                 << "\", \"ram_page0f_alias_07\": "
                 << (ram_page0f_alias ? "true" : "false")
                 << ", \"ram_decode\": \""
                 << cvt::BoardMemory::ram_decode_name(
                        machine.bus().ram_decode())
                 << "\", \"low_ram_mirrors_1000\": "
                 << (machine.bus().low_ram_mirrors_1000() ? "true" : "false")
                 << ", \"aperture_d5_from_write\": "
                 << (aperture_d5_from_write ? "true" : "false")
                 << ", \"a000_invert\": "
                 << (a000_invert ? "true" : "false")
                 << ", \"ppu_read_open_bus\": "
                 << (ppu_read_open_bus ? "true" : "false")
                 << ", \"tsyn_precedence\": " << tsyn_precedence
                 << ", \"411c_unknown\": " << unknown_411c_mode << "},\n"
                 << "  \"menu_ok\": " << (menu_ok ? "true" : "false") << ",\n"
                 << "  \"launch_frame\": " << launch_frame << ",\n"
                 << "  \"launch_pc\": " << launch_pc << ",\n"
                 << "  \"launch_ram_0f7f\": " << launch_ram_0f7f << ",\n"
                 << "  \"launch_reg_4100\": " << launch_reg_4100 << ",\n"
                 << "  \"launch_pressed_level\": " << launch_pressed_level
                 << ",\n"
                 << "  \"final_ram_0f7f\": " << int(machine.bus().ram(0x0F7F))
                 << ",\n"
                 << "  \"final_reg_4100\": "
                 << int(machine.bus().bank_register(0x4100)) << ",\n"
                 << "  \"nmi_count\": " << machine.bus().nmi_count() << ",\n"
                 << "  \"blocked_bank_writes\": [";
            {
                const auto& bw = machine.bus().blocked_bank_writes();
                for (std::size_t i = 0; i < bw.size() && i < 20; ++i) {
                    if (i) meta << ',';
                    meta << "{\"cycle\":" << bw[i].cycle
                         << ",\"frame\":" << bw[i].frame
                         << ",\"pc\":" << bw[i].pc
                         << ",\"address\":" << bw[i].address
                         << ",\"value\":" << unsigned(bw[i].value) << '}';
                }
            }
            meta << "],\n"
                 << "  \"strict_aperture_fail\": "
                 << ((strict_aperture && !machine.bus().aperture_violations().empty())
                         ? "true" : "false") << ",\n"
                 << "  \"aperture_violations\": [";
            {
                const auto& av = machine.bus().aperture_violations();
                for (std::size_t i = 0; i < av.size() && i < 20; ++i) {
                    if (i) meta << ',';
                    meta << "{\"cycle\":" << av[i].cycle
                         << ",\"pc\":" << av[i].pc
                         << ",\"address\":" << av[i].address
                         << ",\"value\":" << unsigned(av[i].value) << '}';
                }
            }
            meta << "],\n"
                 << "  \"nmi_taken\": " << machine.nmi_taken() << ",\n"
                 << "  \"nmi_at_launch\": " << nmi_at_launch << ",\n"
                 << "  \"nmi_after_launch\": "
                 << (machine.nmi_taken() - nmi_at_launch) << ",\n"

                 << "  \"final_pressed_level\": "
                 << int(machine.bus().input_pressed_level()) << ",\n"
                 << "  \"model_warnings\": " << machine.bus().model_warning_count() << ",\n"
                 << "  \"ram_window_violations\": [";
            {
                const auto& rv = machine.bus().ram_window_violations();
                for (std::size_t i = 0; i < rv.size() && i < 20; ++i) {
                    if (i) meta << ',';
                    meta << "{\"cycle\":" << rv[i].cycle
                         << ",\"frame\":" << rv[i].frame
                         << ",\"pc\":" << rv[i].pc
                         << ",\"address\":" << rv[i].address
                         << ",\"value\":" << unsigned(rv[i].value)
                         << ",\"write\":" << (rv[i].write ? "true" : "false")
                         << '}';
                }
            }
            meta << "],\n"
                 << "  \"ext_ram_accesses\": [";
            {
                const auto& ea = machine.bus().ext_ram_accesses();
                for (std::size_t i = 0; i < ea.size() && i < 40; ++i) {
                    if (i) meta << ',';
                    meta << "{\"frame\":" << ea[i].frame
                         << ",\"pc\":" << ea[i].pc
                         << ",\"address\":" << ea[i].address
                         << ",\"value\":" << unsigned(ea[i].value)
                         << ",\"write\":" << (ea[i].write ? "true" : "false")
                         << '}';
                }
            }
            meta << "],\n"
                 << "  \"low_watch_violations\": [";
            {
                const auto& lv = machine.bus().low_watch_violations();
                for (std::size_t i = 0; i < lv.size(); ++i) {
                    const auto& v = lv[i];
                    meta << (i ? ", " : "")
                         << "{\"frame\": " << v.frame
                         << ", \"pc\": " << v.pc
                         << ", \"address\": " << v.address
                         << ", \"value\": " << unsigned(v.value) << "}";
                }
            }
            meta << "],\n"
                 << "  \"ext_ram_watch_reads\": "
                 << machine.bus().ext_ram_watch_reads()
                 << ", \"ext_ram_watch_writes\": "
                 << machine.bus().ext_ram_watch_writes()
                 << ",\n  \"timing\": {";
            {
                std::uint64_t max_frame = 0;
                std::size_t max_idx = 0;
                for (std::size_t i = 0; i < timing_rec.frame_shim.size(); ++i) {
                    if (timing_rec.frame_shim[i] > max_frame) {
                        max_frame = timing_rec.frame_shim[i];
                        max_idx = i;
                    }
                }
                std::uint64_t max_nmi_shim = 0;
                std::size_t max_nmi_idx = 0;
                for (std::size_t i = 0;
                     i < timing_rec.nmi_shim_frame.size(); ++i) {
                    if (timing_rec.nmi_shim_frame[i] > max_nmi_shim) {
                        max_nmi_shim = timing_rec.nmi_shim_frame[i];
                        max_nmi_idx = i;
                    }
                }
                const auto lines = machine.bus().ppu().total_scanlines();
                const std::uint64_t vblank =
                    lines > 241 ? (lines - 241) * 341ull / 3ull : 0;
                meta << "\"shim_cycles\": " << timing_rec.shim_cycles
                     << ", \"shim_calls\": " << timing_rec.shim_calls
                     << ", \"shim_max_call\": " << timing_rec.shim_max_call
                     << ", \"shim_max_frame_cycles\": " << max_frame
                     << ", \"shim_max_frame_index\": " << max_idx
                     << ", \"nmi_cycles\": " << timing_rec.nmi_total
                     << ", \"nmi_calls\": " << timing_rec.nmi_calls
                     << ", \"nmi_max_cycles\": " << timing_rec.nmi_max
                     << ", \"nmi_unterminated\": "
                     << timing_rec.nmi_unterminated
                     << ", \"nmi_shim_cycles\": "
                     << timing_rec.nmi_shim_cycles
                     << ", \"nmi_shim_max_frame_cycles\": "
                     << max_nmi_shim
                     << ", \"nmi_shim_max_frame_index\": " << max_nmi_idx
                     << ", \"vblank_cycles\": " << vblank << '}';
            }
            meta << ",\n"
                 << "  \"model_warning_log\": [";
            {
                const auto& warnings = machine.bus().model_warning_log();
                for (std::size_t i = 0; i < warnings.size(); ++i) {
                    const auto& w = warnings[i];
                    meta << (i ? ", " : "")
                         << "{\"frame\": " << w.frame
                         << ", \"line\": " << w.line
                         << ", \"dot\": " << w.dot
                         << ", \"address\": " << w.address
                         << ", \"value\": " << unsigned(w.value)
                         << ", \"write\": " << (w.write ? "true" : "false")
                         << ", \"pc\": " << w.pc << "}";
                }
            }
            meta << "],\n"
                 << "  \"envelope_violations\": "
                 << cvt::bench::violations_json(envelope_violations) << ",\n"
                 << "  \"pcm_fetches\": "
                 << machine.bus().pcm_fetches() << ",\n"
                 << "  \"pcm_program_bus_fetches\": "
                 << machine.bus().pcm_program_bus_fetches() << ",\n"
                 << "  \"external_chr_writes\": "
                 << machine.bus().external_chr_write_count() << ",\n"
                 << "  \"flash_device_write_cycles\": "
                 << machine.bus().flash_device_write_cycles() << ",\n"
                 << "  \"flash_timing_risk_events\": "
                 << machine.bus().flash_timing_risk_events() << ",\n"
                 << "  \"flash_timing\": {\"access_ns\": "
                 << machine.bus().flash_device().timing().access_ns
                 << ", \"page_access_ns\": "
                 << machine.bus().flash_device().timing().page_access_ns
                 << "},\n"
                 << "  \"features\": {\n"
                 << "    \"ppu_read\": " << feature_addresses(machine.bus().features().ppu_read, 0x2000) << ",\n"
                 << "    \"ppu_write\": " << feature_addresses(machine.bus().features().ppu_write, 0x2000) << ",\n"
                 << "    \"io_read\": " << feature_addresses(machine.bus().features().io_read, 0x4000) << ",\n"
                 << "    \"io_write\": " << feature_addresses(machine.bus().features().io_write, 0x4000) << ",\n"
                 << "    \"cpu_ram_read\": " << feature_addresses(machine.bus().features().cpu_ram_read_addresses, 0x0000) << ",\n"
                 << "    \"cpu_ram_write\": " << feature_addresses(machine.bus().features().cpu_ram_write_addresses, 0x0000) << ",\n"
                 << "    \"ext_ram_read_addresses\": " << feature_addresses(machine.bus().features().ext_ram_read_addresses, 0x6000) << ",\n"
                 << "    \"ext_ram_write_addresses\": " << feature_addresses(machine.bus().features().ext_ram_write_addresses, 0x6000) << ",\n"
                 << "    \"status_read_with_display_off\": "
                 << (machine.bus().features().status_read_with_display_off ? "true" : "false") << ",\n"
                 << "    \"opcode_fetch_from_ram\": "
                 << (machine.bus().features().opcode_fetch_from_ram ? "true" : "false") << ",\n"
                 << "    \"opcode_fetch_from_flash\": "
                 << (machine.bus().features().opcode_fetch_from_flash ? "true" : "false") << ",\n"
                 << "    \"opcode_counts\": " << feature_opcode_histograms(machine.bus().features().opcode_counts) << ",\n"
                 << "    \"opcode_counts_ingame\": " << feature_opcode_histograms([&]{ std::array<std::uint64_t,0x100> d{}; for (unsigned i=0;i<0x100;++i) d[i] = machine.bus().features().opcode_counts[i] - launch_opcode_counts[i]; return d; }()) << ",\n"
                 << "    \"scanline_irq_assertions\": " << machine.bus().features().scanline_irq_assertions << ",\n"
                 << "    \"clock_irq_assertions\": " << machine.bus().features().clock_irq_assertions << ",\n"
                 << "    \"pcm_irq_assertions\": " << machine.bus().features().pcm_irq_assertions << ",\n"
                 << "    \"write_value_histograms\": {\n"
                 << "      \"$2000-$2007\": " << feature_write_histograms(machine.bus().features().ppu_write_values, 0x2000) << ",\n"
                 << "      \"$2010-$201A\": " << feature_write_histograms(machine.bus().features().extended_write_values, 0x2010) << ",\n"
                 << "      \"$4015-$4017\": " << feature_write_histograms(machine.bus().features().apu_write_values, 0x4015) << ",\n"
                 << "      \"$4100-$411F\": " << feature_write_histograms(machine.bus().features().bank_write_values, 0x4100) << "\n"
                 << "    },\n"
                 << "    \"ext_ram_read\": " << (machine.bus().features().ext_ram_read ? "true" : "false") << ",\n"
                 << "    \"ext_ram_write\": " << (machine.bus().features().ext_ram_write ? "true" : "false") << ",\n"
                 << "    \"legacy_mapper_write\": " << (machine.bus().features().legacy_mapper_write ? "true" : "false") << ",\n"
                 << "    \"a131_write\": " << (machine.bus().features().a131_write ? "true" : "false") << "\n"
                 << "  },\n"
                 << "  \"handoff_slot\": " << handoff.handoff_slot << ",\n"
                 << "  \"handoff_done\": "
                 << (handoff.done ? "true" : "false") << ",\n"
                 << "  \"handoff_game_pc\": " << handoff.game_pc << ",\n"
                 << "  \"fault\": ";
            if (fault.empty()) meta << "null,\n";
            else meta << "\"" << json_escape(fault) << "\",\n";
            meta << "  \"final_frame\": " << final_frame << ",\n"
                 << "  \"final_pc\": " << final_pc << ",\n"
                 << "  \"final_cycles\": " << final_cycles << ",\n"
                 << "  \"final_halted\": " << (final_halted ? "true" : "false")
                 << ",\n"
                 << "  \"samples\": [";
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const auto& sm = samples[i];
                if (i) meta << ',';
                meta << "\n    {\"rel\": " << sm.rel
                     << ", \"frame\": " << sm.frame
                     << ", \"pc\": \"" << std::hex << std::setw(4)
                     << std::setfill('0') << sm.pc << std::dec << "\""
                     << ", \"cycles\": " << sm.cycles
                     << ", \"page\": " << int(sm.page)
                     << ", \"row\": " << int(sm.row) << "}";
            }
            meta << "\n  ],\n"
                 << "  \"captures\": [";
            for (std::size_t i = 0; i < captures.size(); ++i) {
                const auto& cap = captures[i];
                if (i) meta << ',';
                meta << "\n    {\"rel\": " << cap.rel
                     << ", \"frame\": " << cap.frame
                     << ", \"hash\": \"" << std::hex << std::setw(16)
                     << std::setfill('0') << cap.hash << std::dec << "\""
                     << ", \"colours\": " << cap.colours
                     << ", \"transitions\": " << std::fixed
                     << std::setprecision(4) << cap.transitions
                     << ", \"wrote\": " << (cap.wrote ? "true" : "false")
                     << ", \"oam_wrote\": "
                     << (cap.oam_wrote ? "true" : "false")
                     << (cap.state.empty() ? "" : ", " + cap.state)
                     << ", \"error\": ";
                if (cap.error.empty()) meta << "null}";
                else meta << "\"" << json_escape(cap.error) << "\"}";
            }
            meta << "\n  ]\n}\n";

            std::cout << std::setw(3) << std::setfill('0') << row.id << " "
                      << row.title << " menu=" << (menu_ok ? "ok" : "MISS")
                      << " launch=" << launch_frame << "/$" << std::hex
                      << std::uppercase << launch_pc << std::dec
                      << std::nouppercase << " final=" << final_frame
                      << "/$" << std::hex << std::uppercase << final_pc
                      << std::dec << std::nouppercase
                      << " cyc=" << final_cycles
                      << (final_halted ? " HALTED" : "")
                      << (fault.empty() ? "" : " FAULT=" + fault)
                      << std::endl;
        }
        if (emit_envelope) {
            cvt::bench::write_envelope(emit_envelope_path, emitted_envelope);
            std::cerr << "wrote envelope " << emit_envelope_path << "\n";
        }
        return envelope_failed ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "cvt_survey: " << error.what() << '\n';
        return 1;
    }
}
