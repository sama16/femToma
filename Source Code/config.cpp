// config.cpp - bonus #3: change the hardware with a text file
//
// Example file (Test/sample.cfg):
//     # comment
//     ROB      8
//     LOAD     rs=2 cycles=4
//     STORE    rs=1 cycles=2 mem=2
//     MUL      rs=1 cycles=12
//
//   rs     = number of reservation stations
//   cycles = execution cycles
//   mem    = (STORE only) cycles to write memory at commit
//
// A unit that is not in the file keeps its default value.
#include "config.h"

#include <fstream>
#include <sstream>

using namespace std;

// "load" -> "LOAD"
string makeUpper(string s) {
    for (int i = 0; i < (int)s.size(); i++) {
        s[i] = toupper(s[i]);
    }
    return s;
}

// reads a whole number that is at least 1 (returns false if it is not)
bool readPositive(const string& text, int& number) {
    istringstream in(text);
    string extra;
    if (!(in >> number)) {
        return false;  // not a number
    }
    if (in >> extra) {
        return false;  // something after the number, like "4x"
    }
    return number >= 1;
}

// the unit with this name, or -1 if there is none
int findUnit(const string& name) {
    if (name == "LOAD") return UNIT_LOAD;
    if (name == "STORE") return UNIT_STORE;
    if (name == "BEQ") return UNIT_BEQ;
    if (name == "CALLRET") return UNIT_CALLRET;
    if (name == "ADDSUB") return UNIT_ADDSUB;
    if (name == "NOR") return UNIT_NOR;
    if (name == "MUL") return UNIT_MUL;
    return -1;
}

bool loadConfigFile(const string& path, HwConfig& config, string& error) {
    ifstream file(path);
    if (!file) {
        error = "cannot open " + path;
        return false;
    }

    string line;
    int lineNumber = 0;

    while (getline(file, line)) {
        lineNumber = lineNumber + 1;
        string where = "config line " + to_string(lineNumber) + ": ";

        // remove a comment
        int hash = line.find('#');
        if (hash != -1) {
            line = line.substr(0, hash);
        }

        // the first word: ROB or a unit name
        istringstream words(line);
        string name;
        if (!(words >> name)) {
            continue;  // empty line
        }
        name = makeUpper(name);

        // "ROB 8"
        if (name == "ROB") {
            string size;
            words >> size;
            if (!readPositive(size, config.robSize)) {
                error = where + "expected ROB <size>, size >= 1";
                return false;
            }
            continue;
        }

        // "LOAD rs=2 cycles=4"
        int unit = findUnit(name);
        if (unit == -1) {
            error = where + "unknown unit '" + name + "' (use ROB, LOAD, STORE, BEQ, CALLRET, ADDSUB, NOR, MUL)";
            return false;
        }

        string setting;
        while (words >> setting) {
            // split "cycles=4" into "cycles" and "4"
            int equals = setting.find('=');
            if (equals == -1) {
                error = where + "expected key=value, got '" + setting + "'";
                return false;
            }
            string key = setting.substr(0, equals);
            string value = setting.substr(equals + 1);

            int number;
            if (!readPositive(value, number)) {
                error = where + "'" + key + "' must be a whole number >= 1";
                return false;
            }

            if (key == "rs") {
                config.units[unit].stations = number;
            } else if (key == "cycles") {
                config.units[unit].execCycles = number;
            } else if (key == "mem" && unit == UNIT_STORE) {
                config.storeMemCycles = number;
            } else {
                error = where + "unknown setting '" + key + "' (use rs, cycles, or mem for STORE)";
                return false;
            }
        }
    }
    return true;
}
