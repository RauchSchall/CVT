#pragma once
// Original-ROM access envelope for $4000-$41FF (O1) and the diagnostic
// violation report used by cvt_survey.  Header-only so the survey and its
// unit test share one implementation.
#include "machine_bus.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cvt::bench {

struct Envelope {
    std::array<bool, 0x200> read{};
    std::array<bool, 0x200> write{};
    std::array<std::array<bool, 0x100>, 0x20> bank_values{};
    std::array<std::array<bool, 0x100>, 3> pcm_values{};

    [[nodiscard]] static bool value_tracked(std::uint16_t address) noexcept {
        return (address >= 0x4100 && address <= 0x411F) ||
               address == 0x4030 || address == 0x4031 || address == 0x4035;
    }
    [[nodiscard]] bool value_allowed(std::uint16_t address,
                                     std::uint8_t value) const noexcept {
        if (address >= 0x4100 && address <= 0x411F)
            return bank_values[address - 0x4100][value];
        if (address == 0x4030) return pcm_values[0][value];
        if (address == 0x4031) return pcm_values[1][value];
        if (address == 0x4035) return pcm_values[2][value];
        return true;
    }
    void allow_value(std::uint16_t address, std::uint8_t value) noexcept {
        if (address >= 0x4100 && address <= 0x411F)
            bank_values[address - 0x4100][value] = true;
        else if (address == 0x4030) pcm_values[0][value] = true;
        else if (address == 0x4031) pcm_values[1][value] = true;
        else if (address == 0x4035) pcm_values[2][value] = true;
    }
};

struct Violation {
    std::uint16_t address{0};
    bool write{false};
    std::uint8_t value{0};
    std::uint16_t pc{0};
    std::uint64_t frame{0};
    std::uint64_t count{0};
};

struct Exception {
    std::uint16_t address{0};
    bool write{false};
    int value{-1}; // optional; -1 means any value for this address/kind
    std::string reason;
    std::string source;
};

inline std::string hex4(std::uint16_t value) {
    std::ostringstream out;
    out << std::uppercase << std::hex << std::setw(4) << std::setfill('0')
        << value;
    return out.str();
}

inline void write_envelope(const std::string& path, const Envelope& env) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write envelope: " + path);
    out << "{\n  \"schema\": \"vt18.original_envelope.v1\",\n"
           "  \"addresses\": {\n";
    bool first = true;
    for (unsigned address = 0x4000; address <= 0x41FF; ++address) {
        const auto offset = address - 0x4000;
        if (!env.read[offset] && !env.write[offset]) continue;
        if (!first) out << ",\n";
        first = false;
        out << "    \"" << hex4(static_cast<std::uint16_t>(address))
            << "\": {\"read\": " << (env.read[offset] ? "true" : "false")
            << ", \"write\": " << (env.write[offset] ? "true" : "false")
            << "}";
    }
    out << "\n  },\n  \"values\": {\n";
    first = true;
    for (unsigned address = 0x4000; address <= 0x41FF; ++address) {
        if (!Envelope::value_tracked(static_cast<std::uint16_t>(address)))
            continue;
        bool any = false;
        for (unsigned value = 0; value < 0x100; ++value)
            any |= env.value_allowed(static_cast<std::uint16_t>(address),
                                     static_cast<std::uint8_t>(value));
        if (!any) continue;
        if (!first) out << ",\n";
        first = false;
        out << "    \"" << hex4(static_cast<std::uint16_t>(address))
            << "\": [";
        bool first_value = true;
        for (unsigned value = 0; value < 0x100; ++value) {
            if (!env.value_allowed(static_cast<std::uint16_t>(address),
                                   static_cast<std::uint8_t>(value)))
                continue;
            if (!first_value) out << ", ";
            first_value = false;
            out << value;
        }
        out << "]";
    }
    out << "\n  }\n}\n";
}

inline std::string read_all(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot read envelope: " + path);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

inline Envelope load_envelope(const std::string& path) {
    const auto text = read_all(path);
    Envelope env;
    for (unsigned address = 0x4000; address <= 0x41FF; ++address) {
        const auto key = "\"" + hex4(static_cast<std::uint16_t>(address)) +
                         "\": {\"read\": ";
        const auto at = text.find(key);
        if (at == std::string::npos) continue;
        const auto read_at = at + key.size();
        env.read[address - 0x4000] = text.compare(read_at, 4, "true") == 0;
        const auto write_key = "\"write\": ";
        const auto write_at = text.find(write_key, read_at);
        env.write[address - 0x4000] =
            text.compare(write_at + std::string(write_key).size(), 4, "true") == 0;
    }
    for (unsigned address = 0x4000; address <= 0x41FF; ++address) {
        if (!Envelope::value_tracked(static_cast<std::uint16_t>(address)))
            continue;
        const auto key = "\"" + hex4(static_cast<std::uint16_t>(address)) +
                         "\": [";
        const auto at = text.find(key);
        if (at == std::string::npos) continue;
        auto pos = at + key.size();
        while (pos < text.size() && text[pos] != ']') {
            while (pos < text.size() &&
                   (text[pos] == ' ' || text[pos] == '\n' ||
                    text[pos] == '\r' || text[pos] == ','))
                ++pos;
            if (pos >= text.size() || text[pos] == ']') break;
            unsigned value = 0;
            while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9')
                value = value * 10 + static_cast<unsigned>(text[pos++] - '0');
            env.allow_value(static_cast<std::uint16_t>(address),
                            static_cast<std::uint8_t>(value & 0xFF));
        }
    }
    return env;
}

inline std::vector<Violation> envelope_violations(
        const Envelope& env, const std::map<std::uint32_t,
        MachineBus::IoAccessStat>& log) {
    std::vector<Violation> out;
    for (const auto& [key, stat] : log) {
        const auto address = static_cast<std::uint16_t>(key >> 9);
        const bool write = ((key >> 8) & 1u) != 0;
        const auto value = stat.first_value;
        bool bad = write ? !env.write[address - 0x4000]
                         : !env.read[address - 0x4000];
        if (!bad && write && Envelope::value_tracked(address))
            bad = !env.value_allowed(address, value);
        if (!bad) continue;
        out.push_back({address, write, value, stat.first_pc,
                       stat.first_frame, stat.count});
    }
    return out;
}

inline std::string json_string(const std::string& text) {
    std::ostringstream out;
    out << '"';
    for (const char c : text) {
        if (c == '"' || c == '\\') out << '\\' << c;
        else if (c == '\n') out << "\\n";
        else out << c;
    }
    out << '"';
    return out.str();
}

inline std::string violations_json(const std::vector<Violation>& rows) {
    std::ostringstream out;
    out << '[';
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& v = rows[i];
        if (i) out << ", ";
        out << "{\"address\": " << v.address
            << ", \"kind\": \"" << (v.write ? "write" : "read") << "\""
            << ", \"value\": " << unsigned(v.value)
            << ", \"first_pc\": " << v.pc
            << ", \"first_frame\": " << v.frame
            << ", \"count\": " << v.count << "}";
    }
    out << ']';
    return out.str();
}

inline std::vector<Exception> load_exceptions(const std::string& path) {
    std::vector<Exception> out;
    const auto text = read_all(path);
    std::size_t pos = 0;
    while ((pos = text.find("\"address\"", pos)) != std::string::npos) {
        const auto addr_colon = text.find(':', pos);
        const auto addr_end = text.find(',', addr_colon);
        if (addr_colon == std::string::npos || addr_end == std::string::npos)
            break;
        Exception e;
        try {
            e.address = static_cast<std::uint16_t>(
                std::stoul(text.substr(addr_colon + 1,
                                       addr_end - addr_colon - 1), nullptr, 0));
        } catch (...) {
            break;
        }
        const auto kind_at = text.find("\"kind\"", addr_end);
        const auto kind_colon = text.find(':', kind_at);
        const auto kind_end = text.find(',', kind_colon);
        const auto kind = text.substr(kind_colon + 1,
                                      kind_end - kind_colon - 1);
        e.write = kind.find("write") != std::string::npos;
        const auto value_at = text.find("\"value\"", kind_end);
        const auto reason_at = text.find("\"reason\"", kind_end);
        if (value_at != std::string::npos && value_at < reason_at) {
            const auto value_colon = text.find(':', value_at);
            const auto value_end = text.find(',', value_colon);
            try {
                e.value = std::stoi(text.substr(value_colon + 1,
                                               value_end - value_colon - 1),
                                    nullptr, 0);
            } catch (...) {
                e.value = -1;
            }
        }
        const auto reason_colon = text.find(':', reason_at);
        const auto reason_q1 = text.find('"', reason_colon);
        const auto reason_q2 = text.find('"', reason_q1 + 1);
        if (reason_q1 != std::string::npos && reason_q2 != std::string::npos)
            e.reason = text.substr(reason_q1 + 1, reason_q2 - reason_q1 - 1);
        const auto source_at = text.find("\"source\"", reason_q2);
        const auto source_colon = text.find(':', source_at);
        const auto source_q1 = text.find('"', source_colon);
        const auto source_q2 = text.find('"', source_q1 + 1);
        if (source_q1 != std::string::npos && source_q2 != std::string::npos)
            e.source = text.substr(source_q1 + 1, source_q2 - source_q1 - 1);
        out.push_back(std::move(e));
        pos = source_q2 == std::string::npos ? text.size() : source_q2 + 1;
    }
    return out;
}

inline bool exception_allows(const std::vector<Exception>& exceptions,
                             const Violation& violation) {
    for (const auto& e : exceptions)
        if (e.address == violation.address && e.write == violation.write &&
            (e.value < 0 || e.value == violation.value))
            return true;
    return false;
}

} // namespace cvt::bench
