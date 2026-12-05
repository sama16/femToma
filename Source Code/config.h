// config.h - hardware organization of the simulated processor
#pragma once
#include "isa.h"
#include <string>

struct UnitConfig {
    int numRS = 1;       // reservation stations (= functional units) of this class
    int execCycles = 1;  // cycles spent in the execute stage
};

struct HwConfig {
    UnitConfig unit[NUM_UNIT_TYPES];
    int robSize = 8;
    int storeMemCycles = 2;   // a STORE writes memory during commit, taking this many cycles
    int cdbCount = 1;         // results that can be written per cycle (single CDB)
    long maxCycles = 100000;  // safety stop for infinite loops

    HwConfig() {
        // Defaults from the project description
        unit[(int)UnitType::LOAD]    = {2, 2 + 2};  // 2 address + 2 memory read
        unit[(int)UnitType::STORE]   = {1, 2};      // 2 address (+2 memory write at commit)
        unit[(int)UnitType::BEQ]     = {2, 1};
        unit[(int)UnitType::CALLRET] = {1, 1};
        unit[(int)UnitType::ADDSUB]  = {2, 2};
        unit[(int)UnitType::NOR]     = {1, 1};
        unit[(int)UnitType::MUL]     = {1, 12};
    }
};

// BONUS #3 (variable hardware organization) - owned by Person B.
// Reads a config file and overrides the defaults above. See config.cpp.
bool loadConfigFile(const std::string& path, HwConfig& cfg, std::string& err);
