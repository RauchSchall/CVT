#pragma once

#include <cstdint>
#include <ostream>

namespace cvt {

// JSON instruction stream. The CPU callback is null in normal mode, so this
// writer and its formatting work are absent from the hot path.
class InstructionTrace final {
public:
    explicit InstructionTrace(std::ostream& output) : output_(output) {
        output_ << "[";
    }

    ~InstructionTrace() { finish(); }

    InstructionTrace(const InstructionTrace&) = delete;
    InstructionTrace& operator=(const InstructionTrace&) = delete;

    void append(std::uint16_t pc, std::uint8_t opcode, std::uint8_t cycles) {
        if (!first_) output_ << ",";
        output_ << "{\"pc\":" << pc
                << ",\"opcode\":" << static_cast<unsigned>(opcode)
                << ",\"cycles\":" << static_cast<unsigned>(cycles) << "}";
        first_ = false;
    }

    void finish() {
        if (finished_) return;
        output_ << "]\n";
        output_.flush();
        finished_ = true;
    }

    static void callback(void* context, std::uint16_t pc,
                         std::uint8_t opcode, std::uint8_t cycles) {
        static_cast<InstructionTrace*>(context)->append(pc, opcode, cycles);
    }

private:
    std::ostream& output_;
    bool first_{true};
    bool finished_{false};
};

} // namespace cvt
