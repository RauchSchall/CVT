#include "frame_capture.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <vector>

int main() {
    assert(cvt::should_write_final_frame(true, false, false));
    assert(!cvt::should_write_final_frame(true, true, false));
    assert(!cvt::should_write_final_frame(true, false, true));
    assert(!cvt::should_write_final_frame(false, false, false));

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
                      ("cvt_frame_capture_" + std::to_string(stamp) + ".bmp");
    const std::vector<std::uint8_t> rgb = {
        255, 0, 0, 0, 255, 0,
        0, 0, 255, 255, 255, 255,
    };
    cvt::write_bmp24(path.string(), rgb, 2, 2);

    std::ifstream in(path, std::ios::binary);
    assert(in);
    const std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    assert(bytes.size() == 70);
    assert(bytes[0] == 'B' && bytes[1] == 'M');
    assert(bytes[2] == 70 && bytes[3] == 0 && bytes[4] == 0 && bytes[5] == 0);
    assert(bytes[10] == 54 && bytes[11] == 0 && bytes[12] == 0 && bytes[13] == 0);
    assert(bytes[18] == 2 && bytes[22] == 2);
    assert(bytes[28] == 24);

    // Bottom-up BMP: first row is the bottom source row (blue, white).
    assert(bytes[54] == 255 && bytes[55] == 0 && bytes[56] == 0);
    assert(bytes[57] == 255 && bytes[58] == 255 && bytes[59] == 255);
    assert(bytes[60] == 0 && bytes[61] == 0);
    // Top row (red, green), BGR order.
    assert(bytes[62] == 0 && bytes[63] == 0 && bytes[64] == 255);
    assert(bytes[65] == 0 && bytes[66] == 255 && bytes[67] == 0);

    std::filesystem::remove(path);
    std::cout << "frame_capture_test passed\n";
    return 0;
}
