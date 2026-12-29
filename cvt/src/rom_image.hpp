#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace cvt {

class RomImage {
public:
    static RomImage load(const std::filesystem::path& path);

    [[nodiscard]] const std::vector<std::uint8_t>& bytes() const noexcept {
        return bytes_;
    }
    [[nodiscard]] std::size_t size() const noexcept { return bytes_.size(); }
    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
    std::vector<std::uint8_t> bytes_;
};

} // namespace cvt
