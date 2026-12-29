#pragma once

#include "audio_event.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace cvt {

class Xop1Synth final {
public:
    Xop1Synth() noexcept = default;
    void write(double time_seconds, std::uint16_t address,
               std::uint8_t value) noexcept;
    [[nodiscard]] double sample(double time_seconds,
                                double delta_seconds) noexcept;

private:
    struct Channel {
        std::array<std::uint8_t,4> regs{};
        double phase{0.0}, start{0.0}, frequency{0.0};
        bool active{false};
        double sweep_frequency{0.0}, sweep_next{0.0};
    };
    [[nodiscard]] double envelope(const Channel& channel,
                                  double time_seconds) const noexcept;
    [[nodiscard]] bool active(Channel& channel, double time_seconds,
                              unsigned channel_index) noexcept;
    void trigger(Channel& channel, double time_seconds) noexcept;

    std::array<Channel,4> channels_{};
    std::uint8_t enable_{0}, dws_control_{0}, dws_level_{64};
    bool bclk2_100_{false};
    bool c3en_continuous_{false}, bclk_from_d6_{false};
    // A9 p.43 envelope.  Channel C is a square wave; the A9 register map gives
    // it no waveform selector, so the 1/2-duty square is the only printed
    // choice.  Noise frequency (111860/(BF+1)) and the NES LFSR taps are
    // inferred because A9 prints neither.
    std::uint16_t noise_lfsr_{1};
};

class Xop1Audio final {
public:
    Xop1Audio() noexcept = default;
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
