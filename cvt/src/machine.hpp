#pragma once

#include "audio_event.hpp"
#include "cpu6502.hpp"
#include "machine_bus.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace cvt {

class Machine final {
public:
    explicit Machine(std::span<const std::uint8_t> flash, int xresinip = 0)
        : bus_(flash, xresinip), cpu_(bus_) {
        // Fixed vt18-240 model.  These were the former "vt18_240menu"
        // preset; the image is the only supported machine, so the preset is
        // now the constructor and there is no profile switch.
        // A9 p.23: D7 is the vertical mirror and D6 the horizontal mirror.
        // A9 p.33: $2002.D7 is the live VSYN/blanking indicator.  It is not
        // a read-to-clear latch; reading $2002 only resets the $2005/$2006
        // command sequence.
        cpu_.reset();
    }

    void reset() {
        bus_.reset();
        cpu_.reset();
        total_cycles_ = 0;
    }

    [[nodiscard]] std::uint32_t step() {
        bus_.set_cpu_cycle(total_cycles_);
        bus_.set_cpu_pc(cpu_.pc);
        auto cycles = cpu_.step();
        bus_.tick(cycles);
        // PCM/DWS fetches are discovered during the bus time advance. Apply
        // their family-inferred stalls before allowing the next CPU opcode.
        for (;;) {
            const auto stall = bus_.take_dma_stall() +
                               bus_.take_flash_wait_cycles();
            if (stall == 0) break;
            cycles += stall;
            bus_.tick(stall);
        }
        if (bus_.take_nmi()) { cpu_.nmi(); ++nmi_taken_; }
        total_cycles_ += cycles;
        return cycles;
    }

    [[nodiscard]] std::uint64_t run_frames(std::uint64_t frames) {
        const auto target = bus_.ppu().frame() + frames;
        while (bus_.ppu().frame() < target && !cpu_.halted) (void)step();
        return bus_.ppu().frame();
    }

    [[nodiscard]] Cpu6502<MachineBus>& cpu() noexcept { return cpu_; }
    [[nodiscard]] const Cpu6502<MachineBus>& cpu() const noexcept { return cpu_; }
    [[nodiscard]] MachineBus& bus() noexcept { return bus_; }
    [[nodiscard]] const MachineBus& bus() const noexcept { return bus_; }
    void set_audio_capture_enabled(bool enabled) noexcept {
        bus_.set_audio_capture_enabled(enabled);
    }
    [[nodiscard]] std::vector<AudioEvent> take_audio_events() noexcept {
        return bus_.take_audio_events();
    }
    [[nodiscard]] unsigned long nmi_taken() const noexcept { return nmi_taken_; }
    [[nodiscard]] std::uint64_t total_cycles() const noexcept {
        return total_cycles_;
    }

private:
    MachineBus bus_;
    Cpu6502<MachineBus> cpu_;
    std::uint64_t total_cycles_{0};
    unsigned long nmi_taken_{0};
};

} // namespace cvt
