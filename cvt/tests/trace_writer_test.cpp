#include "trace_writer.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>

int main() {
    std::ostringstream output;
    {
        cvt::InstructionTrace trace(output);
        cvt::InstructionTrace::callback(&trace, 0x8000, 0xA9, 2);
        cvt::InstructionTrace::callback(&trace, 0x8002, 0x4C, 3);
    }
    const std::string expected =
        "[{\"pc\":32768,\"opcode\":169,\"cycles\":2},"
        "{\"pc\":32770,\"opcode\":76,\"cycles\":3}]\n";
    assert(output.str() == expected);
    std::cout << "JSON instruction trace tests passed\n";
}
