#include "rom_image.hpp"

#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace cvt {

RomImage RomImage::load(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw std::runtime_error("cannot open ROM image: " + path.string());
    }

    const auto end = input.tellg();
    if (end <= 0) {
        throw std::runtime_error("ROM image is empty or its size cannot be read: " +
                                 path.string());
    }
    if (static_cast<unsigned long long>(end) >
        static_cast<unsigned long long>(std::numeric_limits<std::size_t>::max())) {
        throw std::runtime_error("ROM image is too large for this process");
    }

    RomImage image;
    image.path_ = path;
    image.bytes_.resize(static_cast<std::size_t>(end));
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(image.bytes_.data()),
               static_cast<std::streamsize>(image.bytes_.size()));
    if (!input || static_cast<std::size_t>(input.gcount()) != image.bytes_.size()) {
        throw std::runtime_error("short read while loading ROM image: " +
                                 path.string());
    }
    return image;
}

} // namespace cvt
