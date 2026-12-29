#include "xop2_audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace cvt {

void Xop2Audio::push(const AudioEvent& event) {
    if ((event.address >= 0x4020 && event.address <= 0x402F) ||
        event.address == 0x4030 || event.address == 0x4035 ||
        event.address == 0x4017) {
        auto timed = event;
        if (timed.time_seconds < 0.0) timed.time_seconds = timed.cycle / kCpuHz;
        events_.push_back(timed);
    }
}

void Xop2Audio::push(std::uint64_t cycle, std::uint16_t address,
                     std::uint8_t value) {
    push(AudioEvent{cycle,address,value,static_cast<double>(cycle)/kCpuHz});
}

std::vector<std::int16_t> Xop2Audio::render(
        std::size_t sample_count, std::uint64_t start_cycle) {
    return render_seconds(sample_count,static_cast<double>(start_cycle)/kCpuHz);
}

std::vector<std::int16_t> Xop2Audio::render_seconds(
        std::size_t sample_count, double start_time_seconds) {
    std::vector<std::int16_t> output(sample_count);
    constexpr double delta_seconds = 1.0 / kSampleRate;
    for (std::size_t i=0; i<sample_count; ++i) {
        const double time = start_time_seconds + static_cast<double>(i)*delta_seconds;
        while (event_index_ < events_.size() && events_[event_index_].time_seconds <= time) {
            const auto& event = events_[event_index_++];
            if (event.address == 0x4030) {
                output_control_ = event.value;
                synth_.write(time,event.address,event.value);
            } else if (event.address == 0x4035) {
                synth_.write(time,0x4015,event.value);
            } else if (event.address >= 0x4020 && event.address <= 0x402F) {
                synth_.write(time,static_cast<std::uint16_t>(event.address-0x20),event.value);
            } else {
                synth_.write(time,event.address,event.value);
            }
        }
        const double value = synth_.sample(time,delta_seconds);
        const bool enabled = (output_control_ & 0x08) != 0 && (output_control_ & 0x80) == 0;
        output[i] = enabled ? static_cast<std::int16_t>(std::clamp(value,-1.0,1.0)*32767.0) : 0;
    }
    if (event_index_ > 4096) {
        events_.erase(events_.begin(),events_.begin()+static_cast<std::ptrdiff_t>(event_index_));
        event_index_=0;
    }
    return output;
}

} // namespace cvt
