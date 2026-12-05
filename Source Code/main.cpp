// main.cpp - femTomas command-line front end
//
// Usage:
//   femtomas <program.asm | -> [--start N] [--data file.dat] [--config file.cfg]
//            [--trace] [--step] [--max-cycles N]
//
//   program.asm  assembly program ("-" reads it from standard input)
//   --start N    starting address of the program (default 0)
//   --data F     initial memory contents, one "address value" per line
//   --config F   hardware organization (bonus #3)
//   --trace      print reservation stations / ROB / registers every cycle
//   --step       like --trace but waits for Enter after every cycle
#include "config.h"
#include "parser.h"
#include "tomasulo.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool readFile(const std::string& path, std::string& out) {
    if (path == "-") {
        std::ostringstream ss;
        ss << std::cin.rdbuf();
        out = ss.str();
        return true;
    }
    std::ifstream f(path);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

void usage() {
    std::cerr << "Usage: femtomas <program.asm | -> [--start N] [--data file.dat]\n"
                 "                [--config file.cfg] [--trace] [--step] [--max-cycles N]\n";
}

std::string cell(long v) { return v < 0 ? "-" : std::to_string(v); }

void printTimingTable(const Simulator& sim, bool committedOnly) {
    const Program& p = sim.program();
    std::cout << std::left << std::setw(4) << "#" << std::setw(6) << "PC" << std::setw(24) << "Instruction"
              << std::right << std::setw(7) << "Issue" << std::setw(11) << "ExecStart" << std::setw(9)
              << "ExecEnd" << std::setw(7) << "Write" << std::setw(8) << "Commit" << "\n";
    std::cout << std::string(76, '-') << "\n";
    int n = 0;
    for (const auto& d : sim.history()) {
        if (committedOnly == d.flushed) continue;
        std::cout << std::left << std::setw(4) << ++n << std::setw(6) << d.pc << std::setw(24)
                  << p.source[d.staticIdx] << std::right << std::setw(7) << cell(d.issue)
                  << std::setw(11) << cell(d.execStart) << std::setw(9) << cell(d.execEnd) << std::setw(7)
                  << cell(d.write) << std::setw(8) << (d.flushed ? "flushed" : cell(d.commit)) << "\n";
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }

    std::string progPath, dataPath, cfgPath;
    long start = 0, maxCycles = -1;
    bool trace = false, stepMode = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* what) -> std::string {
            if (i + 1 >= argc) { std::cerr << "missing value for " << what << "\n"; std::exit(1); }
            return argv[++i];
        };
        if (a == "--start") start = std::stol(next("--start"), nullptr, 0);
        else if (a == "--data") dataPath = next("--data");
        else if (a == "--config") cfgPath = next("--config");
        else if (a == "--trace") trace = true;
        else if (a == "--step") trace = stepMode = true;
        else if (a == "--max-cycles") maxCycles = std::stol(next("--max-cycles"));
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else if (progPath.empty()) progPath = a;
        else { std::cerr << "unexpected argument: " << a << "\n"; usage(); return 1; }
    }
    if (progPath.empty()) { usage(); return 1; }
    if (start < 0 || start > 0xFFFF) { std::cerr << "start address out of range\n"; return 1; }

    std::string text, err;
    if (!readFile(progPath, text)) { std::cerr << "cannot read " << progPath << "\n"; return 1; }
    Program prog;
    if (!parseProgram(text, static_cast<uint16_t>(start), prog, err)) {
        std::cerr << "Assembly error: " << err << "\n";
        return 1;
    }

    DataInit data;
    if (!dataPath.empty()) {
        std::string dtext;
        if (!readFile(dataPath, dtext)) { std::cerr << "cannot read " << dataPath << "\n"; return 1; }
        if (!parseData(dtext, data, err)) { std::cerr << "Data error: " << err << "\n"; return 1; }
    }

    HwConfig cfg;
    if (!cfgPath.empty() && !loadConfigFile(cfgPath, cfg, err)) {
        std::cerr << "Config error: " << err << "\n";
        return 1;
    }
    if (maxCycles > 0) cfg.maxCycles = maxCycles;

    std::cout << "femTomas - Tomasulo simulator (" << prog.code.size() << " instructions, start address "
              << prog.start << ")\n\n";

    Simulator sim(prog, cfg, data);
    while (!sim.step()) {
        if (trace) sim.printState(std::cout);
        if (stepMode) {
            std::cout << "[Enter = next cycle, q = run to end] " << std::flush;
            std::string line;
            if (!std::getline(std::cin, line) || line == "q") stepMode = false;
        }
    }
    if (trace) sim.printState(std::cout);

    const Stats& s = sim.stats();
    std::cout << "Instruction timing (committed instructions, in program order):\n";
    printTimingTable(sim, true);
    if (s.flushed > 0) {
        std::cout << "\nSquashed (wrong-path) instructions:\n";
        printTimingTable(sim, false);
    }

    std::cout << "\nPerformance\n-----------\n";
    if (sim.hitCycleLimit()) std::cout << "WARNING: stopped at the cycle limit (" << cfg.maxCycles << ")\n";
    std::cout << "Total execution time : " << s.cycles << " cycles\n";
    std::cout << "Instructions committed: " << s.committed << "\n";
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "IPC                   : " << (s.cycles ? double(s.committed) / s.cycles : 0.0) << "\n";
    std::cout << "Conditional branches  : " << s.branches << "\n";
    std::cout << "Mispredictions        : " << s.mispredicts << "\n";
    std::cout << std::setprecision(2);
    if (s.branches)
        std::cout << "Misprediction rate    : " << 100.0 * s.mispredicts / s.branches << " %\n";
    else
        std::cout << "Misprediction rate    : N/A (no branches)\n";

    std::cout << "\nFinal registers: ";
    for (int r = 0; r < NUM_REGS; ++r) std::cout << "R" << r << "=" << s16(sim.reg(r)) << " ";
    std::cout << "\nMemory (initialised or written locations):\n";
    for (uint16_t a : sim.touchedAddresses()) std::cout << "  M[" << a << "] = " << s16(sim.mem(a)) << "\n";
    return 0;
}
