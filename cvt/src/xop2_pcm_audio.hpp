#pragma once

#include "audio_event.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace cvt {

// Direct 8-bit PCM DAC path on VT18 XOP2. DMA sample fetching is a separate
// MachineBus function and is deliberately not modeled by this class.
class Xop2PcmAudio final {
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
    std::vector<AudioEvent> events_;
    std::size_t event_index_{0};
    std::uint8_t control_{0};
    std::uint8_t dac_{0x80};
};

} // namespace cvt
