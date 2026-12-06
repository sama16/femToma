// config.h - the hardware organization of the simulated processor
#pragma once
#include "isa.h"
#include <string>

struct UnitConfig {
    int stations;    // number of reservation stations (= functional units)
    int execCycles;  // cycles spent in the EXECUTE stage
};

struct HwConfig {
    UnitConfig units[NUM_UNITS];
    int robSize = 8;           // reorder buffer entries
    int storeMemCycles = 2;    // a STORE writes memory during COMMIT, taking 2 cycles
    int cdbCount = 1;          // results that can be written per cycle (one CDB)
    long maxCycles = 100000;   // safety stop for infinite loops

    // Default values from the project description
    HwConfig() {
        units[UNIT_LOAD]    = {2, 4};   // 2 (address) + 2 (read memory)
        units[UNIT_STORE]   = {1, 2};   // 2 (address); memory write happens at commit
        units[UNIT_BEQ]     = {2, 1};
        units[UNIT_CALLRET] = {1, 1};
        units[UNIT_ADDSUB]  = {2, 2};
        units[UNIT_NOR]     = {1, 1};
        units[UNIT_MUL]     = {1, 12};
    }
};

// Optional (bonus #3): read a config file that overrides the defaults.
bool loadConfigFile(const std::string& path, HwConfig& config, std::string& error);
