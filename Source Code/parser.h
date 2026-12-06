// parser.h - reads assembly programs and data files
#pragma once
#include "isa.h"
#include <cstdint>
#include <string>
#include <vector>

// A whole program, ready to simulate
struct Program {
    std::vector<Instruction> code;    // code[i] is stored at address start + i
    std::vector<std::string> source;  // the original text of each instruction
    int start = 0;                    // starting address
};

// One value to put in memory before the program starts
struct DataItem {
    uint16_t address;
    uint16_t value;
};

// Assembly syntax accepted:
//   loop:  ADD R1, R2, R3     # comment     (labels and # or ; comments)
//          LOAD R1, -2(R3)                  (numbers: 12, -3, 0x1F)
//          BEQ R1, R0, loop                 (label or number as target)
// Returns false and sets 'error' if something is wrong.
bool parseProgram(const std::string& text, int start, Program& program, std::string& error);

// Data file: one "address value" pair per line (":" or "," also allowed)
bool parseData(const std::string& text, std::vector<DataItem>& data, std::string& error);
