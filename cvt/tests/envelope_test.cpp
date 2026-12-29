#include "cpu6502.hpp"
#include "envelope.hpp"
#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    constexpr std::size_t bank3c = 0x3Cu * 0x2000u;
    // LDA #$18; STA $4030; LDA $411C
    const std::uint8_t program[] = {
        0xA9, 0x18, 0x8D, 0x30, 0x40, 0xAD, 0x1C, 0x41,
    };
    for (std::size_t i = 0; i < sizeof(program); ++i)
        flash[bank3c + i] = program[i];
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;

    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05); // plain opcode fetch for this tiny program
    bus.set_io_access_log_enabled(true);
    cvt::Cpu6502<cvt::MachineBus> cpu(bus);
    cpu.reset();
    (void)cpu.step(); // LDA #$18
    (void)cpu.step(); // STA $4030
    (void)cpu.step(); // LDA $411C

    cvt::bench::Envelope empty;
    const auto violations = cvt::bench::envelope_violations(
        empty, bus.io_access_log());
    assert(violations.size() == 2);
    bool saw_4030 = false, saw_411c = false;
    for (const auto& v : violations) {
        if (v.address == 0x4030) {
            assert(v.write);
            assert(v.value == 0x18);
            saw_4030 = true;
        }
        if (v.address == 0x411C) {
            assert(!v.write);
            saw_411c = true;
        }
    }
    assert(saw_4030 && saw_411c);

    // The emitted envelope is readable again.
    cvt::bench::Envelope env;
    env.write[0x4030 - 0x4000] = true;
    env.allow_value(0x4030, 0x18);
    env.read[0x411C - 0x4000] = true;
    const auto path = "/tmp/opencode/envelope_test.json";
    cvt::bench::write_envelope(path, env);
    const auto loaded = cvt::bench::load_envelope(path);
    assert(loaded.write[0x4030 - 0x4000]);
    assert(loaded.value_allowed(0x4030, 0x18));
    assert(loaded.read[0x411C - 0x4000]);
    assert(!loaded.value_allowed(0x4030, 0x19));

    std::cout << "VT18 envelope tests passed\n";
    return 0;
}
