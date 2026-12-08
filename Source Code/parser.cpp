// parser.cpp
// reads the assembly program and the data file
//
// the program is read two times:
//   pass 1: find the labels and save their addresses
//   pass 2: turn every line into an Instruction
// a label used in BEQ or CALL becomes an offset = label address - (PC + 1)
 
#include "parser.h"
 
#include <cctype>
#include <map>
#include <sstream>
 
using namespace std;
 
// ------------------------------------------------------------ helpers
 
// "add" -> "ADD"
string toUpper(string s) {
    for (size_t i = 0; i < s.size(); i++)
        s[i] = toupper((unsigned char)s[i]);
    return s;
}
 
// removes spaces at the start and the end
string trim(const string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == string::npos)
        return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}
 
// removes everything after # or ;
string removeComment(const string& s) {
    size_t pos = s.find_first_of("#;");
    if (pos == string::npos)
        return s;
    return s.substr(0, pos);
}
 
// keeps only one space between words, and no space before a comma
// "ADD   R1,R2,  R3" -> "ADD R1,R2, R3"   (only used to show the text)
string tidySpaces(const string& s) {
    string result = "";
    bool space = false;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == ' ' || c == '\t') {
            space = true;
        } else {
            if (space && result != "" && c != ',')
                result += ' ';
            result += c;
            space = false;
        }
    }
    return result;
}
 
// "LOAD R1, 4(R2)" -> LOAD  R1  4  R2
vector<string> splitWords(string s) {
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] == ',' || s[i] == '(' || s[i] == ')')
            s[i] = ' ';
 
    vector<string> words;
    istringstream in(s);
    string word;
    while (in >> word)
        words.push_back(word);
    return words;
}
 
// reads a number like 12, -3 or 0x1F
bool readNumber(const string& word, long& value) {
    if (word == "")
        return false;
    try {
        size_t used = 0;
        value = stol(word, &used, 0);  // 0 = it also understands hex (0x...)
        return used == word.size();         // the whole word must be the number
    } catch (...) {
        return false;                       // not a number at all
    }
}
 
// reads a register R0 .. R7
bool readRegister(const string& word, int& reg) {
    string w = toUpper(word);
    if (w.size() != 2 || w[0] != 'R')
        return false;
    if (w[1] < '0' || w[1] > '7')
        return false;
    reg = w[1] - '0';  // '3' -> 3
    return true;
}
 
// a label starts with a letter or _, then letters, digits, _ or .
bool isValidLabel(const string& s) {
    if (s == "")
        return false;
    if (!isalpha((unsigned char)s[0]) && s[0] != '_')
        return false;
    for (size_t i = 0; i < s.size(); i++)
        if (!isalnum((unsigned char)s[i]) && s[i] != '_' && s[i] != '.')
            return false;
    return true;
}
 
// the target of BEQ / CALL: a number, or a label
bool readTarget(const string& word, const map<string, int>& labels,
                       int pc, long& offset) {
    if (readNumber(word, offset))
        return true;
    string label = toUpper(word);
    if (labels.count(label) == 0)
        return false;                         // unknown label
    offset = labels.at(label) - (pc + 1);
    return true;
}
 
// error message with the line number
string lineError(int lineNumber, const string& message) {
    return "line " + to_string(lineNumber) + ": " + message;
}
 
// ------------------------------------------------------------ the program
 
// one line that has an instruction in it
struct SourceLine {
    string text;  // the instruction (without the label)
    int lineNumber;
};
 
bool parseProgram(const string& text, int start, Program& program, string& error) {
    program = Program();
    program.start = start;
 
    map<string, int> labels;  // label -> address
    vector<SourceLine> lines;      // the lines that have an instruction
 
    // ---------- pass 1: labels ----------
    istringstream in(text);
    string raw;
    int lineNumber = 0;
 
    while (getline(in, raw)) {
        lineNumber++;
        string s = trim(removeComment(raw));
 
        // take every "label:" off the start of the line
        while (s.find(':') != string::npos) {
            size_t colon = s.find(':');
            string label = trim(s.substr(0, colon));
 
            if (!isValidLabel(label)) {
                error = lineError(lineNumber, "invalid label '" + label + "'");
                return false;
            }
            if (labels.count(toUpper(label)) > 0) {
                error = lineError(lineNumber, "duplicate label '" + label + "'");
                return false;
            }
 
            labels[toUpper(label)] = start + lines.size();  // address of the next instruction
            s = trim(s.substr(colon + 1));
        }
 
        if (s != "") {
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
 
    // ---------- pass 2: instructions ----------
    for (size_t i = 0; i < lines.size(); i++) {
        int pc = start + i;
        vector<string> w = splitWords(lines[i].text);
        if (w.size() == 0) {  // the line was only , ( or )
            error = lineError(lines[i].lineNumber, "unknown instruction '" + lines[i].text + "'");
            return false;
        }
        string name = toUpper(w[0]);
        int args = w.size() - 1;  // how many operands
        string problem = "";
        long offset = 0;
 
        Instruction ins;
        ins.line = lines[i].lineNumber;
 
        if (name == "LOAD" || name == "STORE") {
            // LOAD R1, 4(R2)   or   LOAD R1, (R2) which means offset 0
            if (name == "LOAD")
                ins.op = OP_LOAD;
            else
                ins.op = OP_STORE;
 
            bool ok = false;
            if (args == 3)
                ok = readRegister(w[1], ins.rA) && readNumber(w[2], offset) && readRegister(w[3], ins.rB);
            if (args == 2)
                ok = readRegister(w[1], ins.rA) && readRegister(w[2], ins.rB);
 
            if (!ok)
                problem = "expected " + name + " rA, offset(rB)";
            else if (offset < -16 || offset > 15)
                problem = "offset must be in [-16, 15] (5-bit signed)";
 
        } else if (name == "BEQ") {
            // BEQ R1, R2, label
            ins.op = OP_BEQ;
            if (args != 3 || !readRegister(w[1], ins.rA) || !readRegister(w[2], ins.rB))
                problem = "expected BEQ rA, rB, label|offset";
            else if (!readTarget(w[3], labels, pc, offset))
                problem = "unknown label '" + w[3] + "'";
            else if (offset < -64 || offset > 63)
                problem = "branch offset out of 7-bit range [-64, 63]";
 
        } else if (name == "CALL") {
            // CALL label
            ins.op = OP_CALL;
            if (args != 1)
                problem = "expected CALL label";
            else if (!readTarget(w[1], labels, pc, offset))
                problem = "unknown label '" + w[1] + "'";
            else if (offset < -64 || offset > 63)
                problem = "call offset out of 7-bit range [-64, 63]";
 
        } else if (name == "RET") {
            // RET
            ins.op = OP_RET;
            if (args != 0)
                problem = "RET takes no operands";
 
        } else if (name == "ADD" || name == "SUB" || name == "NOR" || name == "MUL") {
            // ADD R1, R2, R3
            if (name == "ADD") ins.op = OP_ADD;
            if (name == "SUB") ins.op = OP_SUB;
            if (name == "NOR") ins.op = OP_NOR;
            if (name == "MUL") ins.op = OP_MUL;
            bool ok = args == 3 && readRegister(w[1], ins.rA) && readRegister(w[2], ins.rB) &&
                      readRegister(w[3], ins.rC);
            if (!ok)
                problem = "expected " + name + " rA, rB, rC";
 
        } else {
            problem = "unknown instruction '" + w[0] + "'";
        }
 
        if (problem != "") {
            error = lineError(lines[i].lineNumber, problem + "  [" + lines[i].text + "]");
            return false;
        }
 
        ins.imm = offset;
        program.code.push_back(ins);
        program.source.push_back(tidySpaces(lines[i].text));
    }
    return true;
}
 
// ------------------------------------------------------------ the data file
 
// every line is "address value", for example "100 5"   (":" "," "=" also allowed)
bool parseData(const string& text, vector<DataItem>& data, string& error) {
    data.clear();
    istringstream in(text);
    string raw;
    int lineNumber = 0;
 
    while (getline(in, raw)) {
        lineNumber++;
        string s = trim(removeComment(raw));
        if (s == "")
            continue;  // empty line
 
        for (size_t i = 0; i < s.size(); i++)
            if (s[i] == ':' || s[i] == ',' || s[i] == '=')
                s[i] = ' ';
 
        string where = "data line " + to_string(lineNumber) + ": ";
 
        // exactly two words, and both are numbers
        istringstream words(s);
        string a, v, extra;
        long address, value;
        bool ok = (words >> a >> v) && !(words >> extra) && readNumber(a, address) && readNumber(v, value);
        if (!ok) {
            error = where + "expected 'address value'";
            return false;
        }
        if (address < 0 || address > 65535) {
            error = where + "address out of range";
            return false;
        }
        if (value < -32768 || value > 65535) {
            error = where + "value does not fit in 16 bits";
            return false;
        }
 
        DataItem item;
        item.address = address;
        item.value = to16(value);
        data.push_back(item);
    }
    return true;
}