#include "sdl_video.hpp"

#include "machine_bus.hpp"

#include <stdexcept>

namespace cvt {

SdlVideoOutput::SdlVideoOutput() {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        error_ = SDL_GetError();
        return;
    }
    initialized_ = true;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    window_ = SDL_CreateWindow("CVT - VT18",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        768, 720, SDL_WINDOW_RESIZABLE);
    if (!window_) {
        error_ = SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        initialized_ = false;
        return;
    }
    SDL_SetWindowMinimumSize(window_, 256, 240);
    renderer_ = SDL_CreateRenderer(
        window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_)
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) {
        error_ = SDL_GetError();
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        initialized_ = false;
        return;
    }
#if SDL_VERSION_ATLEAST(2, 0, 18)
    // Request vsync even on the software fallback; the main loop also
    // frame-limits, so a host that cannot honour this still runs at 60 Hz.
    SDL_RenderSetVSync(renderer_, 1);
#endif
    SDL_RenderSetLogicalSize(renderer_, 256, 240);
    // A VT18 frame is 1/60.0988 s.  Presenting faster than the host refresh
    // makes the compositor drop or delay whole frames, which shows up as a
    // periodic hitch in smooth scrolling.  Pace to the desktop rate when it
    // is at or below the native rate.
    SDL_DisplayMode mode{};
    const int display = SDL_GetWindowDisplayIndex(window_);
    if (display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0 &&
        mode.refresh_rate > 0)
        refresh_rate_ = static_cast<double>(mode.refresh_rate);
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB24,
                                 SDL_TEXTUREACCESS_STREAMING, 256, 240);
    if (!texture_) {
        error_ = SDL_GetError();
        SDL_DestroyRenderer(renderer_);
        SDL_DestroyWindow(window_);
        renderer_ = nullptr;
        window_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        initialized_ = false;
    }
}

SdlVideoOutput::~SdlVideoOutput() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    if (initialized_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void SdlVideoOutput::present(std::span<const std::uint8_t> rgb) {
    if (!texture_) return;
    constexpr std::size_t frame_bytes = 256u * 240u * 3u;
    if (rgb.size() != frame_bytes)
        throw std::invalid_argument("SDL video frame must be 256x240 RGB24");
    if (SDL_UpdateTexture(texture_, nullptr, rgb.data(), 256 * 3) != 0)
        throw std::runtime_error(std::string("SDL texture update failed: ") +
                                 SDL_GetError());
    if (SDL_RenderClear(renderer_) != 0 ||
        SDL_RenderCopy(renderer_, texture_, nullptr, nullptr) != 0)
        throw std::runtime_error(std::string("SDL frame render failed: ") +
                                 SDL_GetError());
    SDL_RenderPresent(renderer_);
}

bool SdlVideoOutput::poll_events(MachineBus& bus) {
    if (!texture_) return true;
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_QUIT:
            quit_requested_ = true;
            break;
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_CLOSE)
                quit_requested_ = true;
            else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                keys_.fill(false);
                pressed_.fill(false);
            }
            break;
        case SDL_KEYDOWN:
            if (event.key.keysym.scancode < SDL_NUM_SCANCODES) {
                keys_[event.key.keysym.scancode] = true;
                pressed_[event.key.keysym.scancode] = true;
            }
            break;
        case SDL_KEYUP:
            if (event.key.keysym.scancode < SDL_NUM_SCANCODES)
                keys_[event.key.keysym.scancode] = false;
            break;
        default:
            break;
        }
    }
    const auto& keys = keys_;
    if (keys[SDL_SCANCODE_ESCAPE]) quit_requested_ = true;

    const auto mask = [keys, this](SDL_Scancode a, SDL_Scancode b,
                             SDL_Scancode select, SDL_Scancode start,
                             SDL_Scancode up, SDL_Scancode down,
                             SDL_Scancode left, SDL_Scancode right) {
        const auto is_down = [this, keys](SDL_Scancode s) {
            return keys[s] || pressed_[s];
        };
        return static_cast<std::uint8_t>(
            (is_down(a) ? 0x01 : 0) | (is_down(b) ? 0x02 : 0) |
            (is_down(select) ? 0x04 : 0) | (is_down(start) ? 0x08 : 0) |
            (is_down(up) ? 0x10 : 0) | (is_down(down) ? 0x20 : 0) |
            (is_down(left) ? 0x40 : 0) | (is_down(right) ? 0x80 : 0));
    };
    bus.set_controller(0, mask(SDL_SCANCODE_Z, SDL_SCANCODE_X,
        SDL_SCANCODE_SPACE, SDL_SCANCODE_RETURN,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT));
    bus.set_controller(1, mask(SDL_SCANCODE_G, SDL_SCANCODE_H,
        SDL_SCANCODE_T, SDL_SCANCODE_Y,
        SDL_SCANCODE_I, SDL_SCANCODE_K,
        SDL_SCANCODE_J, SDL_SCANCODE_L));
    pressed_.fill(false);
    return !quit_requested_;
}

} // namespace cvt
