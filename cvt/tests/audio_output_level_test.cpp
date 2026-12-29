#include "audio_output_level.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <stdexcept>

int main() {
    {
        std::array<std::int16_t, 4> samples{1200, -1200, 32767, -32768};
        cvt::apply_output_volume(samples, 0);
        assert((samples == std::array<std::int16_t, 4>{0, 0, 0, 0}));
    }
    {
        std::array<std::int16_t, 4> samples{1200, -1200, 32767, -32768};
        cvt::apply_output_volume(samples, 50);
        assert((samples == std::array<std::int16_t, 4>{600, -600, 16384, -16384}));
    }
    {
        std::array<std::int16_t, 4> samples{1200, -1200, 20000, -20000};
        cvt::apply_output_volume(samples, 200);
        assert((samples == std::array<std::int16_t, 4>{2400, -2400, 32767, -32768}));
    }
    {
        std::array<std::int16_t, 1> samples{1};
        bool rejected = false;
        try {
            cvt::apply_output_volume(samples, 401);
        } catch (const std::out_of_range&) {
            rejected = true;
        }
        assert(rejected);
    }
    {
        // XOP1 is the left DAC, XOP2 the right, the PCM stream is centred.
        const std::array<std::int16_t, 2> left{1000, 20000};
        const std::array<std::int16_t, 2> right{2000, -20000};
        const std::array<std::int16_t, 2> pcm{500, 1000};
        std::array<std::int16_t, 4> stereo{};
        const auto clipped = cvt::mix_dacs_to_stereo(
            left, right, pcm, stereo, 100);
        assert(clipped == 0);
        assert((stereo == std::array<std::int16_t, 4>{
                              1500, 2500, 21000, -19000}));
    }
    {
        const std::array<std::int16_t, 2> left{1000, 20000};
        const std::array<std::int16_t, 2> right{2000, -20000};
        const std::array<std::int16_t, 2> pcm{500, 1000};
        std::array<std::int16_t, 4> stereo{};
        const auto clipped = cvt::mix_dacs_to_stereo(
            left, right, pcm, stereo, 200);
        assert(clipped == 2); // 42000 and -38000 after scaling
        assert((stereo == std::array<std::int16_t, 4>{
                              3000, 5000, 32767, -32768}));
    }
}
