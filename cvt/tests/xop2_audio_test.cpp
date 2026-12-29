#include "xop2_audio.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>

static void test_xop2_rhythm_a_output_and_gate() {
    cvt::Xop2Audio enabled;
    enabled.push(0,0x4030,0x08); // DA2 enabled, OP2L enabled
    enabled.push(0,0x4035,0x01); // enable Rhythm A
    enabled.push(0,0x4020,0x1F); // A9 constant envelope, full scale
    enabled.push(0,0x4022,0x40);
    enabled.push(0,0x4023,0x00); // trigger
    const auto samples=enabled.render(8,0);
    assert(std::any_of(samples.begin(),samples.end(),[](auto s){return s!=0;}));

    cvt::Xop2Audio da_disabled;
    da_disabled.push(0,0x4030,0x00); // DA2 disabled
    da_disabled.push(0,0x4035,0x01);
    da_disabled.push(0,0x4020,0x1F);
    da_disabled.push(0,0x4022,0x40);
    da_disabled.push(0,0x4023,0x00);
    const auto silent_da=da_disabled.render(8,0);
    assert(std::all_of(silent_da.begin(),silent_da.end(),[](auto s){return s==0;}));

    cvt::Xop2Audio loudness_disabled;
    loudness_disabled.push(0,0x4030,0x88); // DA2 enabled, OP2L disabled
    loudness_disabled.push(0,0x4035,0x01);
    loudness_disabled.push(0,0x4020,0x1F);
    loudness_disabled.push(0,0x4022,0x40);
    loudness_disabled.push(0,0x4023,0x00);
    const auto silent_loudness=loudness_disabled.render(8,0);
    assert(std::all_of(silent_loudness.begin(),silent_loudness.end(),[](auto s){return s==0;}));
}

int main() {
    test_xop2_rhythm_a_output_and_gate();
    std::cout << "VT18 XOP2 audio tests passed\n";
}
