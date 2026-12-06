// config.cpp - OPTIONAL bonus #3: variable hardware organization
//
// TODO (optional): fill in loadConfigFile so the user can override, from a file:
//   config.units[u].stations, config.units[u].execCycles, config.robSize,
//   config.storeMemCycles
//
// Suggested file format (see Test/sample.cfg):
//     ROB      8
//     LOAD     rs=2 cycles=4
//     STORE    rs=1 cycles=2 mem=2
//     ...
// The simulator already sizes its stations and ROB from HwConfig, so nothing
// else needs to change once this function fills 'config' correctly.
#include "config.h"

bool loadConfigFile(const std::string& path, HwConfig& config, std::string& error) {
    (void)path;
    (void)config;
    error = "--config is not implemented yet (optional bonus #3)";
    return false;
}
