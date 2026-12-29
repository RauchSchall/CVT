#pragma once

#include "audio_event.hpp"
#include "xop1_audio.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace cvt {

// XOP2's $4020-$402F generator shares the XOP1 register model; $4030 gates
// its output and $4035 maps to the channel-enable register.
class Xop2Audio final {
public:
    void push(const AudioEvent& event);
    void push(std::uint64_t cycle, std::uint16_t address, std::uint8_t value);
    [[nodiscard]] std::vector<std::int16_t> render(
        std::size_t sample_count, std::uint64_t start_cycle);
    [[nodiscard]] std::vector<std::int16_t> render_seconds(
        std::size_t sample_count, double start_time_seconds);
    [[nodiscard]] std::size_t pending_events() const noexcept {
        return events_.size() - event_index_;
    }

private:
    static constexpr double kCpuHz = 1789772.5;
    static constexpr double kSampleRate = 44100.0;
    Xop1Synth synth_;
    std::vector<AudioEvent> events_;
    std::size_t event_index_{0};
    std::uint8_t output_control_{0};
};

} // namespace cvt
