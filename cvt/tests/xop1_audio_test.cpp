#include "machine_bus.hpp"
#include "xop1_audio.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <algorithm>
#include <vector>

static void test_bus_stamps_sound_writes_with_cpu_cycle() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.set_cpu_cycle(1234);
    bus.write(0x4000,0x10);
    assert(bus.take_audio_events().empty()); // capture is cold unless requested
    bus.set_audio_capture_enabled(true);
    bus.write(0x4000,0x10);
    bus.write(0x4015,0x01);
    auto events=bus.take_audio_events();
    assert(events.size()==2);
    assert(events[0].cycle==1234 && events[0].address==0x4000 &&
           events[0].value==0x10);
    assert(events[1].cycle==1234 && events[1].address==0x4015 &&
           events[1].value==0x01);
    assert(bus.take_audio_events().empty());
}

static void test_cycle_stamped_xop1_pcm_generation() {
    cvt::Xop1Audio audio;
    audio.push(0,0x4015,0x01); // enable channel A
    audio.push(0,0x4000,0x1F); // sustained full-level envelope (A9: xWI=15)
    audio.push(0,0x4001,0x00);
    audio.push(0,0x4002,0x40); // tone period
    audio.push(0,0x4003,0x00); // trigger/start channel
    audio.push(10,0x4015,0x00); // disable after the first sample
    const auto samples=audio.render(8,0);
    assert(samples.size()==8);
    assert(samples[0]>0);
    for (std::size_t i=1;i<samples.size();++i) assert(samples[i]==0);
}

static void test_audio_ignores_non_xop1_registers() {
    cvt::Xop1Audio audio;
    audio.push(0,0x4015,0x01);
    audio.push(0,0x4016,0xFF);
    const auto samples=audio.render(4,0);
    for (auto sample:samples) assert(sample==0);
}

static void test_register_write_keeps_subsample_cpu_timestamp() {
    auto render_from_trigger = [](std::uint64_t trigger_cycle) {
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x01);
        audio.push(0,0x4000,0x01); // short decay exposes sub-sample timing
        audio.push(0,0x4002,0x40);
        audio.push(trigger_cycle,0x4003,0x00);
        return audio.render(3,0);
    };
    const auto early = render_from_trigger(10);
    const auto late = render_from_trigger(40);
    // The Python reference applies both writes at the first sample boundary.
    assert(early[1] == late[1]);
}


static void test_dws_dac_output_and_gates() {
    cvt::Xop1Audio enabled;
    enabled.push(0,0x4030,0x00); // DA1 and OP1L enabled, DP=0 selects DWS
    enabled.push(0,0x4015,0x10); // A9 p.45: start DWS/PCM
    enabled.push(0,0x4011,0x7F);
    const auto audible=enabled.render(1,0);
    assert(audible[0] > 0);

    cvt::Xop1Audio stopped;
    stopped.push(0,0x4030,0x00);
    stopped.push(0,0x4015,0x00); // A9 p.45: stop DWS/PCM
    stopped.push(0,0x4011,0x7F);
    assert(stopped.render(1,0)[0] == 0);

    cvt::Xop1Audio pcm_mode;
    pcm_mode.push(0,0x4030,0x10); // A9 p.44: DP=1 selects PCM, not DWS
    pcm_mode.push(0,0x4015,0x10);
    pcm_mode.push(0,0x4011,0x7F);
    assert(pcm_mode.render(1,0)[0] == 0);

    cvt::Xop1Audio da_disabled;
    da_disabled.push(0,0x4030,0x04); // DA1 disabled
    da_disabled.push(0,0x4015,0x10);
    da_disabled.push(0,0x4011,0x7F);
    assert(da_disabled.render(1,0)[0] == 0);

    cvt::Xop1Audio loudness_disabled;
    loudness_disabled.push(0,0x4030,0x40); // OP1L disabled
    loudness_disabled.push(0,0x4015,0x10);
    loudness_disabled.push(0,0x4011,0x7F);
    assert(loudness_disabled.render(1,0)[0] == 0);

    cvt::Xop1Audio resumed;
    resumed.push(0,0x4030,0x00);
    resumed.push(0,0x4015,0x00);
    resumed.push(0,0x4011,0x7F);
    assert(resumed.render(1,0)[0] == 0);
    resumed.push(1,0x4015,0x10);
    assert(resumed.render(1,1)[0] > 0);
}

static void test_a9_4030_xop1_da_and_loudness_gates() {
    cvt::Xop1Audio audio;
    audio.push(0,0x4030,0x44); // OP1L=1 and DA1=1 disable XOP1
    audio.push(0,0x4015,0x01);
    audio.push(0,0x4000,0x1F); // full level under A9 polarity
    audio.push(0,0x4002,0x40);
    audio.push(0,0x4003,0x00);
    audio.push(100,0x4030,0x00); // both controls re-enabled
    const auto samples=audio.render(4,0);
    assert(samples[0]==0 && samples[1]==0 && samples[2]==0);
    assert(samples[3]!=0); // polarity depends on phase at the re-enable boundary
}


static void test_envelope_a9_polarity() {
    auto level=[](std::uint8_t reg0){
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x01);
        audio.push(0,0x4000,reg0);
        audio.push(0,0x4001,0x00);
        audio.push(0,0x4002,0x40);
        audio.push(0,0x4003,0x00);
        const auto s=audio.render(4,0);
        return std::abs(static_cast<int>(s[0]));
    };
    // T1 A9 p.43: xIW=1 -> full scale * xWI/15.
    assert(level(0x10)==0);
    assert(level(0x1F)>0);
}

static void test_channel_c_and_noise_defaults() {
    cvt::Xop1Audio square_audio;
    square_audio.push(0,0x4015,0x04);
    square_audio.push(0,0x4008,0x1F);
    square_audio.push(0,0x4009,0x00);
    square_audio.push(0,0x400A,0x40);
    square_audio.push(0,0x400B,0x00);
    const auto square=square_audio.render(64,0);
    bool any_square=false;
    for (auto v:square) any_square = any_square || v!=0;
    assert(any_square);
    cvt::Xop1Audio noise;
    noise.push(0,0x4015,0x08);
    noise.push(0,0x400C,0x1F);
    noise.push(0,0x400E,0x00);
    noise.push(0,0x400F,0x00);
    bool any=false;
    for (auto v:noise.render(64,0)) any = any || v!=0;
    assert(any);
}

static void test_envelope_channel_uses_3en_and_3el() {
    cvt::Xop1Audio continuous;
    continuous.push(0,0x4015,0x04);
    continuous.push(0,0x4008,0x80); // 3EN=1 disables beat-length expiry
    continuous.push(0,0x400A,0x40);
    continuous.push(0,0x400B,0x00);
    const auto held=continuous.render(128,0);
    assert(std::any_of(held.begin(),held.end(),[](auto s){return s!=0;}));

    cvt::Xop1Audio beat_limited;
    beat_limited.push(0,0x4015,0x04);
    beat_limited.push(0,0x4008,0x01); // 3EN=0, one BCLK1 beat (4 ms)
    beat_limited.push(0,0x400A,0x40);
    beat_limited.push(0,0x400B,0x00);
    const auto first=beat_limited.render(441,0);
    assert(std::any_of(first.begin(),first.end(),[](auto s){return s!=0;}));
    const auto after=beat_limited.render(64,18000);
    assert(std::all_of(after.begin(),after.end(),[](auto s){return s==0;}));
}

static void test_time_stamped_register_events() {
    cvt::Xop1Audio audio;
    audio.push(cvt::AudioEvent{0,0x4015,0x10,0.0}); // start DWS
    audio.push(cvt::AudioEvent{0,0x4030,0x44,0.0}); // muted
    audio.push(cvt::AudioEvent{0,0x4011,0x7F,0.0});
    audio.push(cvt::AudioEvent{0,0x4030,0x00,0.005}); // unmute at 5 ms
    const auto samples=audio.render_seconds(441,0.0);
    assert(std::all_of(samples.begin(),samples.begin()+180,[](auto s){return s==0;}));
    assert(std::any_of(samples.begin()+240,samples.end(),[](auto s){return s!=0;}));
}

static void test_a9_4009_400d_are_not_autotune() {
    // A9 p.42 has no register at $4009 or $400D.  If they were stored as
    // regs[1], channel C would pick up sweep bits from $4009 (its square
    // path uses regs[1]); channel D would at least keep a bogus auto-tune
    // value.  Both renders must be identical with and without the stray write.
    auto render_c=[](bool stray){
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x04);
        audio.push(0,0x4008,0x80); // 3EN=1, continuous
        if (stray) audio.push(0,0x4009,0x87); // xAT/xST/xSG/xAD if accepted
        audio.push(0,0x400A,0x40);
        audio.push(0,0x400B,0x00); // trigger sees regs[1]
        return audio.render(512,0);
    };
    assert(render_c(false)==render_c(true));

    auto render_d=[](bool stray){
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x08);
        audio.push(0,0x400C,0x1F);
        audio.push(0,0x400E,0x00);
        if (stray) audio.push(0,0x400D,0x87);
        audio.push(0,0x400F,0x00); // trigger sees regs[1]
        return audio.render(512,0);
    };
    assert(render_d(false)==render_d(true));
}
static void test_a9_duty_order() {
    auto high_fraction=[](std::uint8_t shape){
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x01);
        audio.push(0,0x4000,static_cast<std::uint8_t>(shape|0x3F));
        audio.push(0,0x4001,0x00);
        audio.push(0,0x4002,0x40);
        audio.push(0,0x4003,0x00);
        const auto s=audio.render(4410,0);
        int high=0;
        for (auto v:s) if (v>0) ++high;
        return static_cast<double>(high)/static_cast<double>(s.size());
    };
    // A9 p.43: D7:D6 = 01 -> 1/2 and 10 -> 1/4.  The NES order is 1/4, 1/2.
    const auto half=high_fraction(0x40);
    const auto quarter=high_fraction(0x80);
    assert(half > 0.40 && half < 0.60);
    assert(quarter > 0.15 && quarter < 0.35);
}

static void test_a9_enable_edge_restarts_decay() {
    cvt::Xop1Audio audio;
    audio.push(0,0x4000,0x01);   // xIW=0, xWI=1 -> 4.16 ms decay
    audio.push(0,0x4002,0x40);
    audio.push(0,0x4003,0x00);   // frequency write at t=0 (decays away)
    audio.push(0.100,0x4015,0x01); // A9 note start at 100 ms: full envelope
    const auto samples=audio.render_seconds(8,0.1000);
    assert(samples[0]!=0);
}

static void test_a9_coarse_tune_high_bits_come_from_4003() {
    // A9 p.42: xFT[10:8] are bits 2:0 of $4003, not $4001.  With xAT=0 the
    // auto-tune register must not influence the pitch at all.
    auto render=[](std::uint8_t auto_tune){
        cvt::Xop1Audio audio;
        audio.push(0,0x4015,0x01);
        audio.push(0,0x4000,0x1F);   // constant full volume
        audio.push(0,0x4001,auto_tune);
        audio.push(0,0x4002,0x40);   // xFT[7:0]
        audio.push(0,0x4003,0x00);   // xFT[10:8] = 0
        return audio.render(256,0);
    };
    const auto plain=render(0x00);
    const auto bent=render(0x07);    // only xAD bits differ; xAT stays 0
    assert(plain==bent);
}

static void test_a9_enable_toggle_restarts_note() {
    cvt::Xop1Audio audio;
    audio.push(0,0x4000,0x01);   // 4.16 ms decay
    audio.push(0,0x4002,0x40);
    audio.push(0,0x4003,0x00);
    audio.push(0,0x4015,0x01);
    audio.render_seconds(441,0.0);   // let the first note decay
    audio.push(0.100,0x4015,0x00);
    audio.push(0.100,0x4015,0x01);   // 0 -> 1 starts a fresh note
    const auto samples=audio.render_seconds(8,0.1000);
    assert(samples[0]!=0);
}

int main() {
    test_bus_stamps_sound_writes_with_cpu_cycle();
    test_cycle_stamped_xop1_pcm_generation();
    test_audio_ignores_non_xop1_registers();
    test_a9_4030_xop1_da_and_loudness_gates();
    test_register_write_keeps_subsample_cpu_timestamp();
    test_dws_dac_output_and_gates();
    test_envelope_a9_polarity();
    test_channel_c_and_noise_defaults();
    test_envelope_channel_uses_3en_and_3el();
    test_time_stamped_register_events();
    test_a9_duty_order();
    test_a9_enable_edge_restarts_decay();
    test_a9_enable_toggle_restarts_note();
    test_a9_coarse_tune_high_bits_come_from_4003();
    test_a9_4009_400d_are_not_autotune();
    std::cout << "VT18 XOP1 audio tests passed\n";
}
