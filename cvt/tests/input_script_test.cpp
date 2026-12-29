#include "input_script.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect_invalid(const std::string& text) {
    bool threw = false;
    try {
        (void)cvt::InputScript::parse(text);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);
}

} // namespace

int main() {
    {
        const auto script = cvt::InputScript::parse(
            R"([{"start":100,"end":104,"buttons":["start"]},)"
            R"({"start":102,"end":106,"buttons":"select,up"}])");
        assert(script.mask_at(99) == 0);
        assert(script.mask_at(100) == 0x08);
        assert(script.mask_at(103) == (0x08 | 0x04 | 0x10));
        assert(script.mask_at(105) == (0x04 | 0x10));
        assert(script.mask_at(106) == 0);
    }
    {
        const auto script = cvt::InputScript::parse(
            R"({"events":[{"start":0,"end":2,"buttons":"A B left right"}]})");
        assert(script.mask_at(0) == (0x01 | 0x02 | 0x40 | 0x80));
    }
    {
        const auto script = cvt::InputScript::parse(
            R"([{"start":7,"end":9,"buttons":[]}])");
        assert(script.mask_at(8) == 0);
    }
    {
        const auto path = std::string("cvt_input_script_test.json");
        {
            std::ofstream out(path);
            out << R"([{"start":3,"end":5,"buttons":"start"}])";
        }
        const auto script = cvt::InputScript::load(path);
        assert(script.mask_at(3) == 0x08);
        std::remove(path.c_str());
    }

    expect_invalid(R"([{"start":3,"end":3,"buttons":"start"}])");
    expect_invalid(R"([{"start":3,"end":4,"buttons":"turbo"}])");
    expect_invalid(R"([{"start":3,"end":4,"buttons":"start","extra":1}])");
    expect_invalid(R"([{"start":3,"buttons":"start"}])");
    expect_invalid(R"({"other":[]})");

    std::cout << "input_script_test passed\n";
    return 0;
}
