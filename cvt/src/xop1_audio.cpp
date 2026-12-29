#include "xop1_audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace cvt {
namespace {
constexpr double kCpuHz = 1789772.5;
constexpr double kFrequencyBase = 111860.0;
constexpr std::array<double,32> kSl120{
    72,2024,152,8,312,24,632,40,1272,56,472,72,104,88,112,104,
    88,120,184,136,376,152,760,168,1528,184,568,200,120,216,248,232
};
constexpr std::array<double,32> kSl100{
    90,2530,190,10,390,30,790,50,1590,70,590,90,130,110,250,130,
    110,150,230,170,470,190,950,210,1910,230,710,250,150,270,310,290
};
// A9 p.43 duty table, indexed directly by D7:D6 (xDY2:xDY1):
//   00 -> 1/8, 01 -> 1/2, 10 -> 1/4, 11 -> 3/4.
constexpr std::array<double,4> kDuty{0.125,0.5,0.25,0.75};
}

void Xop1Synth::trigger(Channel& channel, double time_seconds) noexcept {
    const auto reg1 = channel.regs[1];
    // A9 p.42: xFT[10:8] live in bits 2:0 of the coarse-tune register
    // ($4003/$4007/$400B/$400F = regs[3]); regs[2] supplies xFT[7:0].
    const unsigned ft = static_cast<unsigned>(((channel.regs[3] & 7) << 8) |
                                              channel.regs[2]) & 0x7FF;
    channel.frequency = kFrequencyBase / std::max(8u, ft);
    channel.sweep_frequency = channel.frequency;
    channel.start = time_seconds;
    channel.phase = 0.0;
    channel.active = true;
    const auto sweep_time = (reg1 >> 4) & 7;
    channel.sweep_next = (reg1 & 0x80)
        ? time_seconds + 0.00833 * std::max(1u, static_cast<unsigned>(sweep_time))
        : 0.0;
}

void Xop1Synth::write(double time_seconds, std::uint16_t address,
                      std::uint8_t value) noexcept {
    if (address == 0x4015) {
        // A9 p.45: $4015 starts/stops each generator.  A bit going 0 -> 1 is
        // the note start, so a channel whose registers were written while it
        // was stopped begins with a full envelope and the full xSL duration
        // counted from this write.  The rhythm/frequency writes below also
        // retrigger, which keeps NES-lineage players (that enable once and
        // then write $4003 per note) working.
        const auto previous = enable_;
        enable_ = value;
        for (unsigned i = 0; i < 4; ++i) {
            const auto bit = static_cast<std::uint8_t>(1u << i);
            if ((value & bit) != 0 && (previous & bit) == 0)
                trigger(channels_[i], time_seconds);
        }
        return;
    }
    if (address == 0x4011) {
        dws_level_ = value & 0x7F;
        return;
    }
    if (address == 0x4030) {
        dws_control_ = value;
        return;
    }
    if (address == 0x4017) {
        constexpr auto bit = 0x80;
        bclk2_100_ = (value & bit) != 0;
        return;
    }
    if (address < 0x4000 || address > 0x400F) return;
    // A9 p.42 lists no register at $4009 or $400D.  Reject them instead of
    // letting the generic channel layout store them in regs[1], where they
    // would act as A/B auto-tune fields on channels C and D.
    if (address == 0x4009 || address == 0x400D) return;

    unsigned channel_index = (address - 0x4000) / 4;
    auto& channel = channels_[channel_index];
    const auto base = static_cast<std::uint16_t>(0x4000 + channel_index * 4);
    channel.regs[address - base] = value;

    if (address == base + 3) {
        // NES-lineage retrigger: a frequency write restarts the note even if
        // $4015 stays enabled.  The A9 note start is the $4015 edge above.
        trigger(channel, time_seconds);
    }
}

double Xop1Synth::envelope(const Channel& channel,
                           double time_seconds) const noexcept {
    if (&channel == &channels_[2]) return 1.0; // 3EL is beat length, not volume
    const auto reg0 = channel.regs[0];
    const auto iw = (reg0 >> 4) & 1;
    const auto wi = reg0 & 0x0F;
    if (iw) {
        // T1 A9 p.43: level = full scale * xWI/15.
        return wi / 15.0;
    }
    const double span = 0.00416 * wi;
    if (span <= 0.0) return 0.0;
    return std::max(0.0, 1.0 - (time_seconds - channel.start) / span);
}

bool Xop1Synth::active(Channel& channel, double time_seconds,
                        unsigned channel_index) noexcept {
    if (!channel.active) return false;
    if (channel_index == 2) {
        if (channel.regs[0] & 0x80) return true;
        const double bclk1 = bclk2_100_ ? 200.0 : 250.0;
        const double duration = static_cast<double>(channel.regs[0] & 0x7F) / bclk1;
        if (time_seconds - channel.start > duration) {
            channel.active = false;
            return false;
        }
        return true;
    }
    const auto sc = (channel.regs[0] >> 5) & 1;
    const auto sl = (channel.regs[3] >> 3) & 0x1F;
    const auto& table = bclk2_100_ ? kSl100 : kSl120;
    if (!sc && (time_seconds - channel.start) * 1000.0 > table[sl]) {
        channel.active = false;
        return false;
    }
    return true;
}

double Xop1Synth::sample(double time_seconds,
                         double delta_seconds) noexcept {
    double output = 0.0;
    for (unsigned i=0;i<4;++i) {
        if (!(enable_ & (1u << i))) continue;
        auto& channel = channels_[i];
        if (!active(channel,time_seconds,i)) continue;
        const auto reg1 = channel.regs[1];
        if ((reg1 & 0x80) && channel.sweep_next != 0.0 &&
            time_seconds >= channel.sweep_next) {
            const auto amount = reg1 & 7;
            const double sign = (reg1 & 0x08) ? -1.0 : 1.0;
            channel.sweep_frequency *=
                1.0 + sign * std::ldexp(1.0,-static_cast<int>(amount));
            channel.sweep_frequency =
                std::clamp(channel.sweep_frequency,8.0,kFrequencyBase/8.0);
            const auto sweep_time = (reg1 >> 4) & 7;
            channel.sweep_next = time_seconds +
                0.00833 * std::max(1u, static_cast<unsigned>(sweep_time));
        }
        const double frequency = (reg1 & 0x80)
            ? channel.sweep_frequency : channel.frequency;
        const double env = envelope(channel,time_seconds);

        if (i == 2) {
            channel.phase += frequency * delta_seconds;
            if (channel.phase >= 1.0) channel.phase -= 1.0;
            output += channel.phase < 0.5 ? 1.0 : -1.0;
        } else if (i == 3) {
            const auto bf = channel.regs[2] & 0x0F;
            const double noise_frequency = kFrequencyBase / (bf + 1.0);
            channel.phase += noise_frequency * delta_seconds;
            if (channel.phase >= 1.0) {
                channel.phase -= 1.0;
                const unsigned tap = (channel.regs[2] & 0x80) ? 6 : 1;
                const auto feedback = (noise_lfsr_ ^ (noise_lfsr_ >> tap)) & 1;
                noise_lfsr_ = static_cast<std::uint16_t>(
                    (noise_lfsr_ >> 1) | (feedback << 14));
                noise_lfsr_ &= 0x7FFF;
            }
            output += env * ((noise_lfsr_ & 1) ? 1.0 : -1.0);
        } else {
            channel.phase += frequency * delta_seconds;
            if (channel.phase >= 1.0) channel.phase -= 1.0;
            const auto duty_index = (channel.regs[0] >> 6) & 3;
            output += env * (channel.phase < kDuty[duty_index] ? 1.0 : -1.0);
        }
    }
    // DWS uses the XOP1 7-bit DAC (family DPCM behavior); center 0x40 for
    // host audio.  A9 p.44/p.45: DP=0 selects DWS and $4015.D4 starts/stops
    // it; DA1 and OP1L still gate the XOP1 output stage.
    if ((enable_ & 0x10) != 0 && (dws_control_ & 0x54) == 0)
        output += (static_cast<double>(dws_level_) - 64.0) / 64.0;
    return std::clamp(output * 0.22,-1.0,1.0);
}

void Xop1Audio::push(const AudioEvent& event) {
    if ((event.address >= 0x4000 && event.address <= 0x4017) ||
        event.address == 0x4030) {
        auto timed = event;
        if (timed.time_seconds < 0.0) timed.time_seconds = timed.cycle / kCpuHz;
        events_.push_back(timed);
    }
}

void Xop1Audio::push(std::uint64_t cycle, std::uint16_t address,
                     std::uint8_t value) {
    push(AudioEvent{cycle,address,value,static_cast<double>(cycle)/kCpuHz});
}

std::vector<std::int16_t> Xop1Audio::render(
        std::size_t sample_count, std::uint64_t start_cycle) {
    return render_seconds(sample_count,static_cast<double>(start_cycle)/kCpuHz);
}

std::vector<std::int16_t> Xop1Audio::render_seconds(
        std::size_t sample_count, double start_time_seconds) {
    std::vector<std::int16_t> output(sample_count);
    constexpr double delta_seconds = 1.0 / kSampleRate;
    for (std::size_t i=0; i<sample_count; ++i) {
        const double time = start_time_seconds + static_cast<double>(i)*delta_seconds;
        while (event_index_ < events_.size() &&
               events_[event_index_].time_seconds <= time) {
            const auto& event = events_[event_index_++];
            if (event.address == 0x4030) output_control_ = event.value;
            synth_.write(time,event.address,event.value);
        }
        const double sample_value = synth_.sample(time,delta_seconds);
        const bool output_enabled = (output_control_ & 0x44) == 0;
        output[i] = output_enabled ? static_cast<std::int16_t>(
            std::clamp(sample_value,-1.0,1.0)*32767.0) : 0;
    }
    if (event_index_ > 4096) {
        events_.erase(events_.begin(),events_.begin()+
                      static_cast<std::ptrdiff_t>(event_index_));
        event_index_=0;
    }
    return output;
}

} // namespace cvt
