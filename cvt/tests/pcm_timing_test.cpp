#include "machine_bus.hpp"
#include "program_memory.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cmath>
#include <iostream>
#include <vector>

static void test_pcm_timing_status_and_irq() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.write(0x4030,0x18); // raw PCM mode on XOP2
    bus.write(0x4010,0x80); // end IRQ enabled, rate index 0
    bus.write(0x4013,0x01); // DL=1: 16*1 + 1 bytes (PCML=0)
    bus.write(0x4015,0x10); // start DWS/PCM
    assert((bus.read(0x4015)&0x10)!=0);
    bus.tick(7000);
    assert((bus.read(0x4015)&0x10)!=0);
    bus.tick(1000);
    assert((bus.read(0x4015)&0x10)==0);
    assert((bus.read(0x4015)&0x80)!=0);
    assert(bus.irq_line_level());
    bus.write(0x4015,0x00); // acknowledge/stop
    assert((bus.read(0x4015)&0x80)==0);
    assert(!bus.irq_line_level());
}

static void test_pcm_repeat_and_clock_irq() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.write(0x4030,0x10); // raw PCM mode
    bus.write(0x4010,0x40); // repeat
    bus.write(0x4013,0x01);
    bus.write(0x4015,0x10);
    bus.tick(7000);
    assert((bus.read(0x4015)&0x10)!=0);
    assert((bus.read(0x4015)&0x80)==0);

    bus.write(0x4017,0x00); // D6=0 enables clock IRQ
    bus.tick(30000);
    assert((bus.read(0x4015)&0x40)!=0);
    bus.write(0x4017,0x40); // D6=1 disables and acknowledges
    assert((bus.read(0x4015)&0x40)==0);
}

static void test_direct_pcm_register_writes_are_captured() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.set_audio_capture_enabled(true);
    bus.set_cpu_cycle(123);
    bus.write(0x4030,0x18);
    bus.set_cpu_cycle(124);
    bus.write(0x4031,0xA5);
    const auto events=bus.take_audio_events();
    assert(events.size()==2);
    assert(events[0].cycle==123 && events[0].address==0x4030 && events[0].value==0x18);
    assert(events[1].cycle==124 && events[1].address==0x4031 && events[1].value==0xA5);
}

static std::uint8_t run_one_pcm_sample(std::vector<std::uint8_t>& flash,
                                       bool pcm_bank, std::uint8_t pcm_bank_a12,
                                       std::uint8_t relative_a13) {
    cvt::MachineBus bus(flash);
    bus.set_audio_capture_enabled(true);
    if (pcm_bank) {
        bus.write(0x411C,0x02); // PCMBEN
        bus.write(0x4125,pcm_bank_a12);
        bus.write(0x4127,relative_a13);
    }
    bus.write(0x4030,0x18); // PCM mode and XOP2 DA enabled
    bus.write(0x4010,0x00); // rate 0 = 4.2 kHz
    bus.write(0x4012,0x00); // start C000
    bus.write(0x4013,0x00); // one byte when PCML=0
    bus.write(0x4015,0x10);
    bus.tick(500);
    const auto events=bus.take_audio_events();
    const auto it=std::find_if(events.begin(),events.end(),[](const auto& e){
        return e.address==0x4031;
    });
    assert(it!=events.end());
    assert(it->cycle>=425 && it->cycle<=426);
    return it->value;
}

static void test_pcm_dma_reads_program_flash() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::ProgramMemory map(flash);
    const auto source=map.physical_address(0xC000);
    flash[source]=0x36;
    assert(run_one_pcm_sample(flash,false,0,0)==0x36);
}

static void test_pcm_dma_high_and_relative_banks() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0x3000]=0xA7; // Non-overlapping PCM and relative bank bits
    assert(run_one_pcm_sample(flash,true,0x01,0x01)==0xA7);
    flash[0x4000]=0xD3; // $4125.A13 + $4127.A13 must carry into A14
    assert(run_one_pcm_sample(flash,true,0x02,0x01)==0xD3);
}


static void test_pcml_length_selection() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus default_length(flash);
    default_length.write(0x4030,0x10); // raw PCM, PCML=0
    default_length.write(0x4010,0x00);
    default_length.write(0x4013,0xFF); // 4081 bytes at default PCML=0
    default_length.write(0x4015,0x10);
    default_length.tick(1740000);
    assert((default_length.read(0x4015)&0x10)==0);

    cvt::MachineBus extended_length(flash);
    extended_length.write(0x4030,0x30); // DP=1, PCML=1, 4096-byte maximum
    extended_length.write(0x4010,0x00);
    extended_length.write(0x4013,0xFF);
    extended_length.write(0x4015,0x10);
    extended_length.tick(1740000);
    assert((extended_length.read(0x4015)&0x10)!=0);
}


static void test_dws_dpcm_decoder_and_bit_rate() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::ProgramMemory map(flash);
    flash[map.physical_address(0xC000)] = 0x01; // LSB-first: +2, then seven -2
    cvt::MachineBus bus(flash);
    bus.set_audio_capture_enabled(true);
    bus.write(0x4030,0x00); // DWS -> XOP1
    bus.write(0x4011,0x40); // IA=64
    bus.write(0x4010,0x00); // 4.2 kbit/s
    bus.write(0x4012,0x00);
    bus.write(0x4013,0x00); // one byte, eight DPCM bits
    bus.write(0x4015,0x10);
    bus.tick(3000); // seven bits have elapsed, byte counter still active
    assert((bus.read(0x4015)&0x10)!=0);
    auto events=bus.take_audio_events();
    bus.tick(500); // eighth bit completes the byte
    assert((bus.read(0x4015)&0x10)==0);
    const auto tail=bus.take_audio_events();
    events.insert(events.end(),tail.begin(),tail.end());
    std::vector<std::uint8_t> levels;
    for(const auto& event:events)
        if(event.address==0x4011 && event.cycle>0) levels.push_back(event.value);
    const std::vector<std::uint8_t> expected{66,64,62,60,58,56,54,52};
    assert(levels==expected);
}


static void test_dws_enable_write_does_not_restart_active_sample() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::ProgramMemory map(flash);
    flash[map.physical_address(0xC000)] = 0x01;
    cvt::MachineBus bus(flash);
    bus.write(0x4011,0x40);
    bus.write(0x4010,0x00);
    bus.write(0x4012,0x00);
    bus.write(0x4013,0x00);
    bus.write(0x4015,0x10);
    bus.tick(500); // first delta bit has played
    assert((bus.read(0x4015)&0x10)!=0);
    bus.write(0x4015,0x10); // channel-enable update must not restart it
    bus.tick(3000);
    assert((bus.read(0x4015)&0x10)==0);
}

static void test_xop1_xop2_status_flags_and_lengths() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.write(0x4000,0x20); // Rhythm A continuous
    bus.write(0x4003,0x00);
    bus.write(0x4015,0x01);
    assert((bus.read(0x4015)&0x01)!=0);
    bus.tick(200000);
    assert((bus.read(0x4015)&0x01)!=0);
    bus.write(0x4015,0x00);
    assert((bus.read(0x4015)&0x01)==0);

    bus.write(0x4008,0x0A); // 3EN=0, 3EL=10 BCLK1 beats
    bus.write(0x4015,0x04);
    assert((bus.read(0x4015)&0x04)!=0);
    bus.tick(80000); // 10 / 250 Hz = 40 ms
    assert((bus.read(0x4015)&0x04)==0);

    bus.write(0x4020,0x20); // XOP2 Rhythm A continuous
    bus.write(0x4023,0x00);
    bus.write(0x4035,0x01);
    assert((bus.read(0x4035)&0x01)!=0);
    bus.tick(200000);
    assert((bus.read(0x4035)&0x01)!=0);
    bus.write(0x4035,0x00);
    assert((bus.read(0x4035)&0x01)==0);

    bus.write(0x4028,0x0A); // XOP2 envelope, 10 BCLK1 beats
    bus.write(0x4035,0x04);
    assert((bus.read(0x4035)&0x04)!=0);
    bus.tick(80000);
    assert((bus.read(0x4035)&0x04)==0);
}


static void test_elapsed_audio_time_tracks_cpu5m() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.tick(1000);
    const double base=1000.0/1789772.5;
    assert(std::abs(bus.elapsed_seconds()-base)<1e-12);
    bus.write(0x411C,0x80); // CPU5M takes effect after this instruction
    bus.tick(4);             // current instruction remains at 1.8 MHz
    bus.tick(1000);           // subsequent cycles run at 5 MHz
    const double expected=1004.0/1789772.5+1000.0/5000000.0;
    assert(std::abs(bus.elapsed_seconds()-expected)<1e-12);

    bus.set_audio_capture_enabled(true);
    bus.write(0x4011,0x55);
    const auto events=bus.take_audio_events();
    assert(events.size()==1);
    assert(std::abs(events[0].time_seconds-bus.elapsed_seconds())<1e-12);
}

static void test_pcm_rate_uses_elapsed_time_in_cpu5m_mode() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0x80);
    cvt::MachineBus bus(flash);
    bus.set_audio_capture_enabled(true);
    bus.write(0x411C,0x80);
    bus.tick(1); // finish the mode-switch instruction at the old clock
    bus.write(0x4030,0x18); // DP=1, DA2 enabled
    bus.write(0x4010,0x00); // 4200 Hz
    bus.write(0x4012,0x00);
    bus.write(0x4013,0x00); // one byte
    bus.write(0x4015,0x10); // start raw PCM
    const double start=bus.elapsed_seconds();
    (void)bus.take_audio_events();
    bus.tick(1190); // just short of one 4200 Hz period at 5 MHz
    assert(bus.take_audio_events().empty());
    bus.tick(1);
    const auto events=bus.take_audio_events();
    assert(events.size()==1 && events[0].address==0x4031);
    assert(std::abs(events[0].time_seconds-(start+1.0/4200.0))<1e-12);
}

static void test_dws_and_pcm_byte_fetch_stalls() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0x80);
    cvt::MachineBus bus(flash);
    bus.write(0x4030,0x18); // raw PCM, DA2 enabled
    bus.write(0x4010,0x00); // 4200 Hz
    bus.write(0x4012,0x00);
    bus.write(0x4013,0x00); // one byte
    bus.write(0x4015,0x10);
    bus.tick(500);
    assert(bus.take_dma_stall()==4);

    bus.write(0x4030,0x08); // DWS, DA2 enabled
    bus.write(0x4010,0x00);
    bus.write(0x4012,0x00);
    bus.write(0x4013,0x00); // one byte / eight output bits
    bus.write(0x4015,0x10);
    bus.tick(4000);
    assert(bus.take_dma_stall()==4);
}
int main() {
    test_pcm_timing_status_and_irq();
    test_pcm_repeat_and_clock_irq();
    test_direct_pcm_register_writes_are_captured();
    test_pcm_dma_reads_program_flash();
    test_pcm_dma_high_and_relative_banks();
    test_pcml_length_selection();
    test_dws_dpcm_decoder_and_bit_rate();
    test_dws_enable_write_does_not_restart_active_sample();
    test_xop1_xop2_status_flags_and_lengths();
    test_elapsed_audio_time_tracks_cpu5m();
    test_pcm_rate_uses_elapsed_time_in_cpu5m_mode();
    test_dws_and_pcm_byte_fetch_stalls();
    std::cout << "VT18 PCM timing and DMA tests passed\n";
}
