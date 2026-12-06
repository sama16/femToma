// parser.cpp - a simple two-pass assembler
//
//   Pass 1: find every label and remember its address.
//   Pass 2: turn every line into an Instruction. A label used by BEQ or
//           CALL becomes an offset:  offset = labelAddress - (PC + 1)
#include "parser.h"

#include <cctype>
#include <map>
#include <sstream>

// ------------------------------------------------------------ text helpers

static std::string toUpper(std::string s) {
    for (size_t i = 0; i < s.size(); i++) s[i] = (char)toupper((unsigned char)s[i]);
    return s;
}

static std::string trim(const std::string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

static std::string removeComment(const std::string& s) {
    size_t pos = s.find_first_of("#;");
    if (pos == std::string::npos) return s;
    return s.substr(0, pos);
}

// "ADD   R1,R2,  R3" -> "ADD R1,R2, R3" (just tidies spaces for display)
static std::string tidySpaces(const std::string& s) {
    std::string result;
    bool sawSpace = false;
    for (char c : s) {
        if (c == ' ' || c == '\t') {
            sawSpace = true;
            continue;
        }
        if (sawSpace && !result.empty() && c != ',') result += ' ';
        sawSpace = false;
        result += c;
    }
    return result;
}

// Split "LOAD R1, 4(R2)" into words: LOAD R1 4 R2
static std::vector<std::string> splitWords(std::string s) {
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] == ',' || s[i] == '(' || s[i] == ')') s[i] = ' ';
    std::istringstream in(s);
    std::vector<std::string> words;
    std::string w;
    while (in >> w) words.push_back(w);
    return words;
}

// Reads a number like 12, -3 or 0x1F. Returns false if it is not a number.
static bool readNumber(const std::string& word, long& value) {
    if (word.empty()) return false;
    try {
        size_t used = 0;
        value = std::stol(word, &used, 0);  // base 0 understands decimal and 0x hex
        return used == word.size();
    } catch (...) {
        return false;
    }
}

// Reads a register name R0..R7 (any case)
static bool readRegister(const std::string& word, int& reg) {
    std::string w = toUpper(word);
    if (w.size() != 2 || w[0] != 'R' || w[1] < '0' || w[1] > '7') return false;
    reg = w[1] - '0';
    return true;
}

static bool isValidLabel(const std::string& s) {
    if (s.empty()) return false;
    if (!isalpha((unsigned char)s[0]) && s[0] != '_') return false;
    for (char c : s)
        if (!isalnum((unsigned char)c) && c != '_' && c != '.') return false;
    return true;
}

// A target is either a number (the offset itself) or a label.
static bool readTarget(const std::string& word, const std::map<std::string, int>& labels, int pc,
                       long& offset) {
    if (readNumber(word, offset)) return true;
    std::map<std::string, int>::const_iterator it = labels.find(toUpper(word));
    if (it == labels.end()) return false;
    offset = it->second - (pc + 1);
    return true;
}

// ------------------------------------------------------------ the assembler

struct SourceLine {
    std::string text;  // instruction text without its label
    int lineNumber;
};

bool parseProgram(const std::string& text, int start, Program& program, std::string& error) {
    program = Program();
    program.start = start;

    std::map<std::string, int> labels;  // LABEL -> address
    std::vector<SourceLine> lines;      // lines that hold an instruction

    // ---------------- Pass 1: labels ----------------
    std::istringstream in(text);
    std::string raw;
    int lineNumber = 0;
    while (std::getline(in, raw)) {
        lineNumber++;
        std::string s = trim(removeComment(raw));

        // Peel off every "label:" at the start of the line
        size_t colon = s.find(':');
        while (colon != std::string::npos) {
            std::string label = trim(s.substr(0, colon));
            if (!isValidLabel(label)) {
                error = "line " + std::to_string(lineNumber) + ": invalid label '" + label + "'";
                return false;
            }
            if (labels.count(toUpper(label))) {
                error = "line " + std::to_string(lineNumber) + ": duplicate label '" + label + "'";
                return false;
            }
            labels[toUpper(label)] = start + (int)lines.size();  // address of the next instruction
            s = trim(s.substr(colon + 1));
            colon = s.find(':');
        }

        if (!s.empty()) {
            SourceLine line;
            line.text = s;
            line.lineNumber = lineNumber;
            lines.push_back(line);
        }
    }

    if (start + (int)lines.size() > 65536) {
        error = "program does not fit in memory from the given start address";
        return false;
    }

    // ---------------- Pass 2: instructions ----------------
    for (size_t i = 0; i < lines.size(); i++) {
        int pc = start + (int)i;
        std::vector<std::string> w = splitWords(lines[i].text);
        std::string name = toUpper(w[0]);
        int args = (int)w.size() - 1;  // number of operands
        std::string problem;           // set when this line has an error

        Instruction ins;
        ins.line = lines[i].lineNumber;

        if (name == "LOAD" || name == "STORE") {
            ins.op = (name == "LOAD") ? OP_LOAD : OP_STORE;
            long offset = 0;
            bool ok;
            if (args == 3)  // LOAD R1, 4(R2)
                ok = readRegister(w[1], ins.rA) && readNumber(w[2], offset) && readRegister(w[3], ins.rB);
            else if (args == 2)  // LOAD R1, (R2)   means offset 0
                ok = readRegister(w[1], ins.rA) && readRegister(w[2], ins.rB);
            else
                ok = false;

            if (!ok)
                problem = "expected " + name + " rA, offset(rB)";
            else if (offset < -16 || offset > 15)
                problem = "offset must be in [-16, 15] (5-bit signed)";
            ins.imm = (int)offset;

        } else if (name == "BEQ") {
            ins.op = OP_BEQ;
            long offset = 0;
            if (args != 3 || !readRegister(w[1], ins.rA) || !readRegister(w[2], ins.rB))
                problem = "expected BEQ rA, rB, label|offset";
            else if (!readTarget(w[3], labels, pc, offset))
                problem = "unknown label '" + w[3] + "'";
            else if (offset < -64 || offset > 63)
                problem = "branch offset out of 7-bit range [-64, 63]";
            ins.imm = (int)offset;

        } else if (name == "CALL") {
            ins.op = OP_CALL;
            long offset = 0;
            if (args != 1)
                problem = "expected CALL label";
            else if (!readTarget(w[1], labels, pc, offset))
                problem = "unknown label '" + w[1] + "'";
            else if (offset < -64 || offset > 63)
                problem = "call offset out of 7-bit range [-64, 63]";
            ins.imm = (int)offset;

        } else if (name == "RET") {
            ins.op = OP_RET;
            if (args != 0) problem = "RET takes no operands";

        } else if (name == "ADD" || name == "SUB" || name == "NOR" || name == "MUL") {
            if (name == "ADD") ins.op = OP_ADD;
            if (name == "SUB") ins.op = OP_SUB;
            if (name == "NOR") ins.op = OP_NOR;
            if (name == "MUL") ins.op = OP_MUL;
            if (args != 3 || !readRegister(w[1], ins.rA) || !readRegister(w[2], ins.rB) ||
                !readRegister(w[3], ins.rC))
                problem = "expected " + name + " rA, rB, rC";

        } else {
            problem = "unknown instruction '" + w[0] + "'";
        }

        if (!problem.empty()) {
            error = "line " + std::to_string(lines[i].lineNumber) + ": " + problem + "  [" +
                    lines[i].text + "]";
            return false;
        }
        program.code.push_back(ins);
        program.source.push_back(tidySpaces(lines[i].text));
    }
    return true;
}

bool parseData(const std::string& text, std::vector<DataItem>& data, std::string& error) {
    data.clear();
    std::istringstream in(text);
    std::string raw;
    int lineNumber = 0;
    while (std::getline(in, raw)) {
        lineNumber++;
        std::string s = trim(removeComment(raw));
        if (s.empty()) continue;
        for (size_t i = 0; i < s.size(); i++)
            if (s[i] == ':' || s[i] == ',' || s[i] == '=') s[i] = ' ';

        std::istringstream words(s);
        std::string a, v, extra;
        long address, value;
        if (!(words >> a >> v) || (words >> extra) || !readNumber(a, address) || !readNumber(v, value)) {
            error = "data line " + std::to_string(lineNumber) + ": expected 'address value'";
            return false;
        }
        if (address < 0 || address > 0xFFFF) {
            error = "data line " + std::to_string(lineNumber) + ": address out of range";
            return false;
        }
        if (value < -32768 || value > 65535) {
            error = "data line " + std::to_string(lineNumber) + ": value does not fit in 16 bits";
            return false;
        }
        DataItem item;
        item.address = (uint16_t)address;
        item.value = to16((int)value);
        data.push_back(item);
    }
    return true;
}
