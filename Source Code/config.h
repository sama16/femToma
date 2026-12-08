// config.h - the hardware of the simulated processor
//
// For every kind of unit: how many reservation stations it has,
// and how many cycles it needs to execute.
#pragma once
#include "isa.h"
#include <string>

struct UnitConfig {
    int stations;    // number of reservation stations
    int execCycles;  // cycles in the EXECUTE stage
};

struct HwConfig {
    UnitConfig units[NUM_UNITS];  // one entry per unit (LOAD, STORE, BEQ, ...)
    int robSize = 8;              // reorder buffer entries
    int storeMemCycles = 2;       // a STORE needs 2 cycles to write memory at commit
    long maxCycles = 100000;      // stop if a program loops forever

    // the default hardware, from the project description
    HwConfig() {
        units[UNIT_LOAD].stations = 2;     units[UNIT_LOAD].execCycles = 4;     // 2 address + 2 memory
        units[UNIT_STORE].stations = 1;    units[UNIT_STORE].execCycles = 2;    // 2 address
        units[UNIT_BEQ].stations = 2;      units[UNIT_BEQ].execCycles = 1;
        units[UNIT_CALLRET].stations = 1;  units[UNIT_CALLRET].execCycles = 1;
        units[UNIT_ADDSUB].stations = 2;   units[UNIT_ADDSUB].execCycles = 2;
        units[UNIT_NOR].stations = 1;      units[UNIT_NOR].execCycles = 1;
        units[UNIT_MUL].stations = 1;      units[UNIT_MUL].execCycles = 12;
    }
};

// Bonus #3: read a file that changes the hardware (see config.cpp)
bool loadConfigFile(const std::string& path, HwConfig& config, std::string& error);
