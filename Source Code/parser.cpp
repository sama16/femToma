// parser.cpp - two-pass assembler for the femTomas ISA
//   pass 1: strip comments, collect labels and their addresses
//   pass 2: decode every instruction, resolving label operands to offsets
#include "parser.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>

namespace {

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string stripComment(const std::string& s) {
    size_t p = s.find_first_of("#;");
    return p == std::string::npos ? s : s.substr(0, p);
}

// Split on whitespace and the punctuation used in operands: , ( )
std::vector<std::string> tokenize(const std::string& s) {
    std::string t = s;
    for (char& c : t)
        if (c == ',' || c == '(' || c == ')') c = ' ';
    std::istringstream in(t);
    std::vector<std::string> toks;
    std::string w;
    while (in >> w) toks.push_back(w);
    return toks;
}

bool parseNumber(const std::string& tok, long& v) {
    if (tok.empty()) return false;
    try {
        size_t used = 0;
        v = std::stol(tok, &used, 0);  // base 0: accepts 12, -3, 0x1F
        return used == tok.size();
    } catch (...) {
        return false;
    }
}

bool parseReg(const std::string& tok, int& r) {
    std::string t = upper(tok);
    if (t.size() != 2 || t[0] != 'R' || t[1] < '0' || t[1] > '7') return false;
    r = t[1] - '0';
    return true;
}

bool validLabel(const std::string& s) {
    if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    return std::all_of(s.begin(), s.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.';
    });
}

std::string collapseSpaces(const std::string& s) {
    std::string r;
    bool sp = false;
    for (char c : s) {
        if (c == ' ' || c == '\t') { sp = true; continue; }
        if (sp && !r.empty() && c != ',') r += ' ';
        sp = false;
        r += c;
    }
    return r;
}

struct Line {
    std::string text;  // instruction text (label removed)
    int lineNo;
};

}  // namespace

bool parseProgram(const std::string& text, uint16_t start, Program& out, std::string& err) {
    out = Program{};
    out.start = start;

    std::map<std::string, int> labels;  // label (upper-case) -> absolute address
    std::vector<Line> lines;

    // ---------- pass 1: labels ----------
    std::istringstream in(text);
    std::string raw;
    int lineNo = 0;
    while (std::getline(in, raw)) {
        ++lineNo;
        std::string s = trim(stripComment(raw));
        // a line may hold several labels: "a: b: ADD ..."
        size_t colon;
        while ((colon = s.find(':')) != std::string::npos) {
            std::string lab = trim(s.substr(0, colon));
            if (!validLabel(lab)) {
                err = "line " + std::to_string(lineNo) + ": invalid label '" + lab + "'";
                return false;
            }
            std::string key = upper(lab);
            if (labels.count(key)) {
                err = "line " + std::to_string(lineNo) + ": duplicate label '" + lab + "'";
                return false;
            }
            labels[key] = start + static_cast<int>(lines.size());
            s = trim(s.substr(colon + 1));
        }
        if (!s.empty()) lines.push_back({s, lineNo});
    }

    if (start + lines.size() > 65536) {
        err = "program does not fit in memory from the given start address";
        return false;
    }

    // ---------- pass 2: decode ----------
    for (size_t i = 0; i < lines.size(); ++i) {
        const int pc = start + static_cast<int>(i);
        const Line& L = lines[i];
        auto fail = [&](const std::string& msg) {
            err = "line " + std::to_string(L.lineNo) + ": " + msg + "  [" + L.text + "]";
            return false;
        };

        std::vector<std::string> t = tokenize(L.text);
        std::string m = upper(t[0]);
        Instr ins;
        ins.line = L.lineNo;

        auto needArgs = [&](size_t n) { return t.size() == n + 1; };

        // Resolve a branch/call target: label -> PC-relative offset, or plain number
        auto target = [&](const std::string& tok, long& off) {
            if (parseNumber(tok, off)) return true;
            auto it = labels.find(upper(tok));
            if (it == labels.end()) return false;
            off = it->second - (pc + 1);
            return true;
        };

        if (m == "LOAD" || m == "STORE") {
            ins.op = (m == "LOAD") ? Op::LOAD : Op::STORE;
            long off = 0;
            if (needArgs(3)) {  // LOAD rA, off(rB)
                if (!parseReg(t[1], ins.rA) || !parseNumber(t[2], off) || !parseReg(t[3], ins.rB))
                    return fail("expected " + m + " rA, offset(rB)");
            } else if (needArgs(2)) {  // LOAD rA, (rB)  -> offset 0
                if (!parseReg(t[1], ins.rA) || !parseReg(t[2], ins.rB))
                    return fail("expected " + m + " rA, offset(rB)");
            } else {
                return fail("expected " + m + " rA, offset(rB)");
            }
            if (off < -16 || off > 15) return fail("offset must be in [-16, 15] (5-bit signed)");
            ins.imm = static_cast<int>(off);
        } else if (m == "BEQ") {
            ins.op = Op::BEQ;
            long off = 0;
            if (!needArgs(3) || !parseReg(t[1], ins.rA) || !parseReg(t[2], ins.rB))
                return fail("expected BEQ rA, rB, label|offset");
            if (!target(t[3], off)) return fail("unknown label '" + t[3] + "'");
            if (off < -64 || off > 63) return fail("branch offset out of 7-bit range [-64, 63]");
            ins.imm = static_cast<int>(off);
        } else if (m == "CALL") {
            ins.op = Op::CALL;
            long off = 0;
            if (!needArgs(1)) return fail("expected CALL label");
            if (!target(t[1], off)) return fail("unknown label '" + t[1] + "'");
            if (off < -64 || off > 63) return fail("call offset out of 7-bit range [-64, 63]");
            ins.imm = static_cast<int>(off);
        } else if (m == "RET") {
            ins.op = Op::RET;
            if (!needArgs(0)) return fail("RET takes no operands");
        } else if (m == "ADD" || m == "SUB" || m == "NOR" || m == "MUL") {
            ins.op = m == "ADD" ? Op::ADD : m == "SUB" ? Op::SUB : m == "NOR" ? Op::NOR : Op::MUL;
            if (!needArgs(3) || !parseReg(t[1], ins.rA) || !parseReg(t[2], ins.rB) ||
                !parseReg(t[3], ins.rC))
                return fail("expected " + m + " rA, rB, rC");
        } else {
            return fail("unknown instruction '" + t[0] + "'");
        }

        out.code.push_back(ins);
        out.source.push_back(collapseSpaces(L.text));  // original text, for display
    }
    return true;
}

bool parseData(const std::string& text, DataInit& out, std::string& err) {
    out.clear();
    std::istringstream in(text);
    std::string raw;
    int lineNo = 0;
    while (std::getline(in, raw)) {
        ++lineNo;
        std::string s = trim(stripComment(raw));
        if (s.empty()) continue;
        for (char& c : s)
            if (c == ':' || c == ',' || c == '=') c = ' ';
        std::istringstream ls(s);
        std::string a, v, extra;
        long addr, val;
        if (!(ls >> a >> v) || (ls >> extra) || !parseNumber(a, addr) || !parseNumber(v, val)) {
            err = "data line " + std::to_string(lineNo) + ": expected 'address value'";
            return false;
        }
        if (addr < 0 || addr > 0xFFFF) {
            err = "data line " + std::to_string(lineNo) + ": address out of range";
            return false;
        }
        if (val < -32768 || val > 65535) {
            err = "data line " + std::to_string(lineNo) + ": value does not fit in 16 bits";
            return false;
        }
        out.push_back({static_cast<uint16_t>(addr), u16(static_cast<int>(val))});
    }
    return true;
}
