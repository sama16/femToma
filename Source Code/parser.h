// parser.h - assembly program parser (with labels) and data-file parser
#pragma once
#include "isa.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Program {
    std::vector<Instr> code;   // code[i] lives at address start + i
    uint16_t start = 0;        // starting address (word address)
    std::vector<std::string> source;  // original text of each instruction (for display)
};

using DataInit = std::vector<std::pair<uint16_t, uint16_t>>;  // (address, value)

// Parses assembly text. Supports:
//   - labels ("loop:"), alone on a line or before an instruction
//   - comments starting with '#' or ';'
//   - case-insensitive mnemonics/registers, decimal / 0x-hex / negative numbers
//   - BEQ and CALL targets given as a label or as a numeric offset
// Returns false and fills err on the first error.
bool parseProgram(const std::string& text, uint16_t start, Program& out, std::string& err);

// Parses a data file. One item per line: "address value", "address: value"
// or "address, value". Comments with '#' or ';'.
bool parseData(const std::string& text, DataInit& out, std::string& err);
