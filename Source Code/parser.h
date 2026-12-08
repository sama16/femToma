// parser.h
// reads the assembly program and the data file

#pragma once
#include "isa.h"
#include <cstdint>
#include <string>
#include <vector>

// the whole program after it is read
struct Program {
    std::vector<Instruction> code;    // the instructions
    std::vector<std::string> source;  // the text of each instruction (for the tables)
    int start = 0;                    // address of the first instruction
};

// one memory value from the data file
struct DataItem {
    uint16_t address;
    uint16_t value;
};

// reads the program text, for example:
//   loop:  ADD R1, R2, R3    # comment
//          LOAD R1, 4(R2)
//          BEQ R1, R0, loop
// returns false and puts a message in error if something is wrong
bool parseProgram(const std::string& text, int start, Program& program, std::string& error);

// reads the data file: one "address value" on each line
bool parseData(const std::string& text, std::vector<DataItem>& data, std::string& error);
