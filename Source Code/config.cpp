// config.cpp - BONUS #3: variable hardware organization
//
// OWNER: Person B  (see docs/WORK_SPLIT.md)
//
// TODO(Person B): implement loadConfigFile so the user can override, from a text file:
//   - number of reservation stations for each unit class   (cfg.unit[t].numRS)
//   - execution cycles for each unit class                  (cfg.unit[t].execCycles)
//   - number of ROB entries                                 (cfg.robSize)
//   - store memory-write cycles at commit                   (cfg.storeMemCycles)
//
// Suggested file format (see Test/sample.cfg):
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
// Rules to validate: every count/cycle value >= 1, ROB size >= 1.
// The simulator core already sizes its RS pools and ROB from HwConfig, so
// nothing else has to change once this function fills cfg correctly.
#include "config.h"

bool loadConfigFile(const std::string& path, HwConfig& cfg, std::string& err) {
    (void)path;
    (void)cfg;
    err = "--config is not implemented yet (bonus #3, Person B)";
    return false;
}
