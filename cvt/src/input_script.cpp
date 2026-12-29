#include "input_script.hpp"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace cvt {
namespace {

constexpr std::uint8_t kA = 0x01, kB = 0x02, kSelect = 0x04, kStart = 0x08;
constexpr std::uint8_t kUp = 0x10, kDown = 0x20, kLeft = 0x40, kRight = 0x80;

[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error("input script: " + message);
}

std::uint8_t button_bit(const std::string& name) {
    if (name == "a") return kA;
    if (name == "b") return kB;
    if (name == "select") return kSelect;
    if (name == "start") return kStart;
    if (name == "up") return kUp;
    if (name == "down") return kDown;
    if (name == "left") return kLeft;
    if (name == "right") return kRight;
    fail("unknown button '" + name + "'");
}

std::uint8_t buttons_from_string(const std::string& text) {
    std::uint8_t mask = 0;
    std::string token;
    for (char c : text) {
        if (c == ',' || std::isspace(static_cast<unsigned char>(c))) {
            if (!token.empty()) {
                mask = static_cast<std::uint8_t>(mask | button_bit(token));
                token.clear();
            }
        } else {
            token.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(c))));
        }
    }
    if (!token.empty())
        mask = static_cast<std::uint8_t>(mask | button_bit(token));
    return mask;
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    void whitespace() {
        while (pos_ < text_.size() &&
               std::isspace(static_cast<unsigned char>(text_[pos_])))
            ++pos_;
    }

    bool consume(char c) {
        whitespace();
        if (pos_ < text_.size() && text_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    void expect(char c, const char* what) {
        whitespace();
        if (pos_ >= text_.size() || text_[pos_] != c)
            fail(std::string("expected ") + what);
        ++pos_;
    }

    char peek() {
        whitespace();
        if (pos_ >= text_.size())
            fail("unexpected end of input");
        return text_[pos_];
    }

    std::string string() {
        whitespace();
        if (pos_ >= text_.size() || text_[pos_] != '"')
            fail("expected a string");
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size())
                fail("unterminated escape");
            const char e = text_[pos_++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            default: fail("unsupported JSON escape");
            }
        }
        fail("unterminated string");
    }

    std::uint32_t integer() {
        whitespace();
        if (pos_ >= text_.size() ||
            !std::isdigit(static_cast<unsigned char>(text_[pos_])))
            fail("expected a non-negative integer");
        std::uint64_t value = 0;
        while (pos_ < text_.size() &&
               std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
            value = value * 10 + static_cast<unsigned>(text_[pos_] - '0');
            if (value > 0xFFFFFFFFull)
                fail("integer is out of range");
            ++pos_;
        }
        return static_cast<std::uint32_t>(value);
    }

    void end() {
        whitespace();
        if (pos_ != text_.size())
            fail("trailing data after JSON value");
    }

private:
    std::string_view text_;
    std::size_t pos_{0};
};

InputScript::Event parse_event(Parser& p) {
    p.expect('{', "'{'");
    bool have_start = false, have_end = false, have_buttons = false;
    InputScript::Event event;
    if (p.consume('}')) fail("event object is empty");
    for (;;) {
        const std::string key = p.string();
        p.expect(':', "':'");
        if (key == "start") {
            if (have_start) fail("duplicate start");
            event.start = p.integer();
            have_start = true;
        } else if (key == "end") {
            if (have_end) fail("duplicate end");
            event.end = p.integer();
            have_end = true;
        } else if (key == "buttons") {
            if (have_buttons) fail("duplicate buttons");
            have_buttons = true;
            if (p.consume('[')) {
                if (p.consume(']')) {
                    event.mask = 0;
                } else {
                    for (;;) {
                        const auto name = p.string();
                        event.mask = static_cast<std::uint8_t>(
                            event.mask | button_bit(name));
                        if (p.consume(']')) break;
                        p.expect(',', "','");
                    }
                }
            } else {
                event.mask = buttons_from_string(p.string());
            }
        } else {
            fail("unknown event field '" + key + "'");
        }
        if (p.consume('}')) break;
        p.expect(',', "','");
    }
    if (!have_start || !have_end || !have_buttons)
        fail("event requires start, end, and buttons");
    if (event.end <= event.start)
        fail("event range end must be greater than start");
    return event;
}

std::vector<InputScript::Event> parse_events(Parser& p) {
    std::vector<InputScript::Event> events;
    p.expect('[', "'['");
    if (p.consume(']')) return events;
    for (;;) {
        events.push_back(parse_event(p));
        if (p.consume(']')) break;
        p.expect(',', "','");
    }
    return events;
}

} // namespace

InputScript InputScript::parse(std::string_view text) {
    Parser p(text);
    std::vector<Event> events;
    if (p.peek() == '[') {
        events = parse_events(p);
    } else {
        p.expect('{', "'{' or '['");
        bool have_events = false;
        if (p.peek() == '}') fail("top-level object is empty");
        for (;;) {
            const auto key = p.string();
            p.expect(':', "':'");
            if (key != "events") fail("unknown top-level field '" + key + "'");
            if (have_events) fail("duplicate events");
            events = parse_events(p);
            have_events = true;
            if (p.consume('}')) break;
            p.expect(',', "','");
        }
        if (!have_events) fail("events field is missing");
    }
    p.end();
    return InputScript(std::move(events));
}

InputScript InputScript::load(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open input script: " + path);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return parse(buffer.str());
}

std::uint8_t InputScript::mask_at(std::uint32_t frame) const noexcept {
    std::uint8_t mask = 0;
    for (const auto& event : events_) {
        if (frame >= event.start && frame < event.end)
            mask = static_cast<std::uint8_t>(mask | event.mask);
    }
    return mask;
}

} // namespace cvt
