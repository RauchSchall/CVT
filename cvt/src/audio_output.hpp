#pragma once

#include <SDL.h>

#include <cstdint>
#include <span>
#include <string>

namespace cvt {

class SdlAudioOutput final {
public:
    // enabled=false leaves the device closed: no SDL audio subsystem init,
    // no device open, so no host audio latency and no capture overhead.
    explicit SdlAudioOutput(bool enabled = true);
    ~SdlAudioOutput();

    SdlAudioOutput(const SdlAudioOutput&) = delete;
    SdlAudioOutput& operator=(const SdlAudioOutput&) = delete;

    [[nodiscard]] bool available() const noexcept { return device_ != 0; }
    [[nodiscard]] const std::string& error() const noexcept { return error_; }
    // Interleaved XOP1-left / XOP2-right signed 16-bit samples.
    void queue(std::span<const std::int16_t> samples);

private:
    SDL_AudioDeviceID device_{0};
    bool initialized_{false};
    bool enabled_{true};
    std::string error_{};
};

} // namespace cvt
