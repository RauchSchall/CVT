#include "xop2_pcm_audio.hpp"

#include <cassert>
#include <iostream>

static void test_direct_pcm_dac_and_output_gates() {
    cvt::Xop2PcmAudio audio;
    audio.push(0, 0x4030, 0x18); // DP=PCM, DA2 enabled, OP2L enabled
    audio.push(0, 0x4031, 0x00);
    auto samples = audio.render(3, 0);
    assert(samples[0] == -32768 && samples[1] == -32768 && samples[2] == -32768);

    audio.push(100, 0x4031, 0x80);
    samples = audio.render(3, 100);
    assert(samples[0] == 0 && samples[1] == 0 && samples[2] == 0);

    audio.push(200, 0x4030, 0x10); // DA2 disabled
    audio.push(200, 0x4031, 0xFF);
    samples = audio.render(2, 200);
    assert(samples[0] == 0 && samples[1] == 0);

    audio.push(300, 0x4030, 0x98); // OP2L disables output
    samples = audio.render(2, 300);
    assert(samples[0] == 0 && samples[1] == 0);

    audio.push(400, 0x4030, 0x08); // DP=0 selects DWS, not PCM
    samples = audio.render(2, 400);
    assert(samples[0] == 0 && samples[1] == 0);
}

static void test_write_takes_effect_at_sample_boundary() {
    cvt::Xop2PcmAudio audio;
    audio.push(0, 0x4030, 0x18);
    audio.push(50, 0x4031, 0xFF);
    const auto samples = audio.render(3, 0);
    assert(samples[0] == 0 && samples[1] == 0);
    assert(samples[2] == 32512);
}

int main() {
    test_direct_pcm_dac_and_output_gates();
    test_write_takes_effect_at_sample_boundary();
    std::cout << "VT18 XOP2 direct PCM tests passed\n";
}
