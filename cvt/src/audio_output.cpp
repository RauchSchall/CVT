#include "audio_output.hpp"

#include <stdexcept>

namespace cvt {

SdlAudioOutput::SdlAudioOutput(bool enabled) : enabled_(enabled) {
    if (!enabled_) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        error_ = SDL_GetError();
        return;
    }
    initialized_ = true;

    SDL_AudioSpec wanted{};
    wanted.freq = 44100;
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 2;
    wanted.samples = 512;
    wanted.callback = nullptr;

    SDL_AudioSpec obtained{};
    device_ = SDL_OpenAudioDevice(nullptr, 0, &wanted, &obtained, 0);
    if (device_ == 0) {
        error_ = SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        initialized_ = false;
        return;
    }
    SDL_PauseAudioDevice(device_, 0);
}

SdlAudioOutput::~SdlAudioOutput() {
    if (device_ != 0) SDL_CloseAudioDevice(device_);
    if (initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void SdlAudioOutput::queue(std::span<const std::int16_t> samples) {
    if (device_ == 0 || samples.empty()) return;
    if (SDL_QueueAudio(device_, samples.data(),
                       static_cast<Uint32>(samples.size_bytes())) != 0)
        throw std::runtime_error(std::string("SDL audio queue failed: ") +
                                 SDL_GetError());

    // Never let a suspended/misbehaving host audio sink freeze the emulator.
    // Give the device a short drain window; if it still cannot consume, drop
    // the queued audio instead of blocking the CPU/render loop.
    constexpr Uint32 max_queued_bytes = 8192;
    Uint32 waited_ms = 0;
    while (SDL_GetQueuedAudioSize(device_) > max_queued_bytes &&
           waited_ms < 100) {
        SDL_Delay(1);
        ++waited_ms;
    }
    if (SDL_GetQueuedAudioSize(device_) > max_queued_bytes)
        SDL_ClearQueuedAudio(device_);
}

} // namespace cvt
