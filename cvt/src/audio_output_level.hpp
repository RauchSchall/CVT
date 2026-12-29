#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace cvt {

// Models the console's external output-level control after the VT18 DACs
// have been mixed. It is not a VT18 register; $411E is the separate ADC.
inline constexpr std::uint32_t kDefaultOutputVolumePercent = 100;
inline constexpr std::uint32_t kMaxOutputVolumePercent = 400;

[[nodiscard]] inline std::int16_t scaled_output_sample(
        std::int16_t sample, std::uint32_t volume_percent) {
    if (volume_percent > kMaxOutputVolumePercent)
        throw std::out_of_range("output volume must be between 0 and 400 percent");
    const auto scaled = std::lround(static_cast<double>(sample) *
                                    volume_percent / 100.0);
    return static_cast<std::int16_t>(
        std::clamp<long>(scaled, -32768, 32767));
}

inline void apply_output_volume(std::span<std::int16_t> samples,
                                std::uint32_t volume_percent) {
    if (volume_percent > kMaxOutputVolumePercent)
        throw std::out_of_range("output volume must be between 0 and 400 percent");
    for (auto& sample : samples)
        sample = scaled_output_sample(sample, volume_percent);
}

// Mix the two DAC streams and the centred PCM stream into interleaved
// stereo and apply the output level.  XOP1 is the left DAC, XOP2 the
// right; the PCM menu theme is a single centred stream sent to both
// sides.  Returns the number of output samples whose scaled value had to
// be clamped (the --volume clip counter).  This is the one mix used by
// both the live output path and the WAV dump.
[[nodiscard]] inline std::uint64_t mix_dacs_to_stereo(
        std::span<const std::int16_t> left_dac,
        std::span<const std::int16_t> right_dac,
        std::span<const std::int16_t> pcm,
        std::span<std::int16_t> stereo,
        std::uint32_t volume_percent) {
    if (volume_percent > kMaxOutputVolumePercent)
        throw std::out_of_range("output volume must be between 0 and 400 percent");
    const auto frames = stereo.size() / 2;
    std::uint64_t clipped = 0;
    for (std::size_t i = 0; i < frames; ++i) {
        const auto centred = static_cast<int>(pcm[i]);
        const auto left = std::clamp(
            static_cast<int>(left_dac[i]) + centred, -32768, 32767);
        const auto right = std::clamp(
            centred + static_cast<int>(right_dac[i]), -32768, 32767);
        const int mixed[2] = {left, right};
        for (unsigned ch = 0; ch < 2; ++ch) {
            const auto scaled = std::lround(
                static_cast<double>(mixed[ch]) * volume_percent / 100.0);
            if (scaled > 32767 || scaled < -32768) ++clipped;
            stereo[i * 2 + ch] = static_cast<std::int16_t>(
                std::clamp<long>(scaled, -32768, 32767));
        }
    }
    return clipped;
}

} // namespace cvt
