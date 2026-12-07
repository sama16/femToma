// config.cpp - bonus #3: variable hardware organization
//
// Reads a text file that changes the hardware, for example:
//
//     # comment
//     ROB      8
//     LOAD     rs=2 cycles=4
//     STORE    rs=1 cycles=2 mem=2
//     BEQ      rs=2 cycles=1
//     CALLRET  rs=1 cycles=1
//     ADDSUB   rs=2 cycles=2
//     NOR      rs=1 cycles=1
//     MUL      rs=1 cycles=12
//
//   rs     = number of reservation stations of that unit
//   cycles = execution cycles of that unit
//   mem    = (STORE only) cycles to write memory during commit
//
// Any line can be left out: it keeps its default value from config.h.
#include "config.h"

#include <cctype>
#include <fstream>
#include <sstream>

// "addsub" -> "ADDSUB"
static std::string upper(std::string s) {
    for (size_t i = 0; i < s.size(); i++) s[i] = (char)toupper((unsigned char)s[i]);
    return s;
}

// Reads a whole number >= 1. Returns false if the text is not one.
static bool readCount(const std::string& text, int& value) {
    try {
        size_t used = 0;
        value = std::stoi(text, &used);
        return used == text.size() && value >= 1;
    } catch (...) {
        return false;
    }
}

// Which unit has this name? Returns -1 if none.
static int unitByName(const std::string& name) {
    for (int u = 0; u < NUM_UNITS; u++)
        if (upper(unitName((Unit)u)) == name) return u;
    return -1;
}

bool loadConfigFile(const std::string& path, HwConfig& config, std::string& error) {
    std::ifstream file(path);
    if (!file) {
        error = "cannot open " + path;
        return false;
    }

    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        lineNumber++;
        std::string where = "config line " + std::to_string(lineNumber) + ": ";

        // remove a comment
        size_t hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);

        std::istringstream words(line);
        std::string name;
        if (!(words >> name)) continue;  // empty line
        name = upper(name);

        // ROB 8
        if (name == "ROB") {
            std::string size;
            if (!(words >> size) || !readCount(size, config.robSize)) {
                error = where + "expected ROB <size>, size >= 1";
                return false;
            }
            continue;
        }

        // LOAD rs=2 cycles=4
        int unit = unitByName(name);
        if (unit == -1) {
            error = where + "unknown unit '" + name +
                    "' (use ROB, LOAD, STORE, BEQ, CALLRET, ADDSUB, NOR, MUL)";
            return false;
        }

        std::string setting;
        while (words >> setting) {
            size_t equals = setting.find('=');
            if (equals == std::string::npos) {
                error = where + "expected key=value, got '" + setting + "'";
                return false;
            }
            std::string key = setting.substr(0, equals);
            std::string value = setting.substr(equals + 1);

            int number;
            if (!readCount(value, number)) {
                error = where + "'" + key + "' must be a whole number >= 1";
                return false;
            }

            if (key == "rs")
                config.units[unit].stations = number;
            else if (key == "cycles")
                config.units[unit].execCycles = number;
            else if (key == "mem" && unit == UNIT_STORE)
                config.storeMemCycles = number;
            else {
                error = where + "unknown setting '" + key + "' (use rs, cycles, or mem for STORE)";
                return false;
            }
        }
    }
    return true;
}
