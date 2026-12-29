#pragma once

#include <SDL.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace cvt {
class MachineBus;

class SdlVideoOutput final {
public:
    SdlVideoOutput();
    ~SdlVideoOutput();

    SdlVideoOutput(const SdlVideoOutput&) = delete;
    SdlVideoOutput& operator=(const SdlVideoOutput&) = delete;

    [[nodiscard]] bool available() const noexcept { return texture_ != nullptr; }
    // Native VT18 rate; the presentation loop runs no faster than this.
    [[nodiscard]] double native_rate() const noexcept { return 60.0988; }
    // Desktop refresh rate in Hz, or 0 when the host cannot report it.
    [[nodiscard]] double refresh_rate() const noexcept { return refresh_rate_; }
    [[nodiscard]] const std::string& error() const noexcept { return error_; }
    void present(std::span<const std::uint8_t> rgb);
    [[nodiscard]] bool poll_events(MachineBus& bus);

private:
    SDL_Window* window_{nullptr};
    SDL_Renderer* renderer_{nullptr};
    SDL_Texture* texture_{nullptr};
    bool initialized_{false};
    bool quit_requested_{false};
    double refresh_rate_{0.0};
    // Track key edges ourselves.  SDL_GetKeyboardState can keep a button
    // latched if a key-up is lost (window focus changes, alt-tab, some
    // Wayland/X11 setups), which looks like a permanently held Start.
    std::array<bool, SDL_NUM_SCANCODES> keys_{};
    // A key-down is latched for one controller sample so a very short tap
    // cannot fall entirely between two polls.
    std::array<bool, SDL_NUM_SCANCODES> pressed_{};
    std::string error_{};
};

} // namespace cvt
