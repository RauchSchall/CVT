#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cvt {

// Deterministic frame-indexed controller input. The JSON is a list of
// {start, end, buttons} ranges. end is
// exclusive and overlapping ranges are ORed.  Button names are the eight
// host buttons A, B, Select, Start, Up, Down, Left, Right.
class InputScript final {
public:
    struct Event {
        std::uint32_t start{0};
        std::uint32_t end{0};
        std::uint8_t mask{0};
    };

    InputScript() = default;

    [[nodiscard]] static InputScript parse(std::string_view text);
    [[nodiscard]] static InputScript load(const std::string& path);
    [[nodiscard]] std::uint8_t mask_at(std::uint32_t frame) const noexcept;
    [[nodiscard]] bool empty() const noexcept { return events_.empty(); }

private:
    explicit InputScript(std::vector<Event> events) : events_(std::move(events)) {}
    std::vector<Event> events_;
};

} // namespace cvt
