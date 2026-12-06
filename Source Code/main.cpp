// main.cpp - femTomas console version
//
// Usage:
//   femtomas program.asm [--data file.dat] [--start N] [--trace] [--step]
//                        [--config file.cfg] [--max-cycles N]
//
//   program.asm   the assembly program ("-" = type it in / paste it)
//   --data F      initial memory values, one "address value" per line
//   --start N     starting address of the program (default 0)
//   --trace       print the stations, ROB and registers after every cycle
//   --step        like --trace, but wait for Enter after every cycle
#include "config.h"
#include "parser.h"
#include "tomasulo.h"

#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

// Read a whole file into a string ("-" means standard input)
static bool readFile(const std::string& path, std::string& text) {
    std::ostringstream buffer;
    if (path == "-") {
        buffer << std::cin.rdbuf();
    } else {
        std::ifstream file(path);
        if (!file) return false;
        buffer << file.rdbuf();
    }
    text = buffer.str();
    return true;
}

static void printUsage() {
    std::cerr << "Usage: femtomas <program.asm | -> [--start N] [--data file.dat]\n"
                 "                [--config file.cfg] [--trace] [--step] [--max-cycles N]\n";
}

// A cycle number, or "-" if it never happened
static std::string cell(long value) {
    if (value < 0) return "-";
    return std::to_string(value);
}

// Print the timing table. showFlushed = false: committed instructions,
// showFlushed = true: the thrown-away (wrong path) instructions.
static void printTable(const Simulator& sim, bool showFlushed) {
    std::cout << std::left << std::setw(4) << "#" << std::setw(6) << "PC" << std::setw(24) << "Instruction"
              << std::right << std::setw(7) << "Issue" << std::setw(11) << "ExecStart" << std::setw(9)
              << "ExecEnd" << std::setw(7) << "Write" << std::setw(8) << "Commit" << "\n";
    std::cout << std::string(76, '-') << "\n";

    int number = 0;
    for (size_t i = 0; i < sim.rows.size(); i++) {
        const TimingRow& r = sim.rows[i];
        if (r.flushed != showFlushed) continue;
        number++;
        std::cout << std::left << std::setw(4) << number << std::setw(6) << r.pc << std::setw(24)
                  << sim.program.source[r.index] << std::right << std::setw(7) << cell(r.issue)
                  << std::setw(11) << cell(r.execStart) << std::setw(9) << cell(r.execEnd)
                  << std::setw(7) << cell(r.write) << std::setw(8)
                  << (r.flushed ? "flushed" : cell(r.commit)) << "\n";
    }
}

static void printResults(const Simulator& sim) {
    const Stats& s = sim.stats;

    std::cout << "Instruction timing (committed instructions, in program order):\n";
    printTable(sim, false);
    if (s.flushed > 0) {
        std::cout << "\nSquashed (wrong-path) instructions:\n";
        printTable(sim, true);
    }

    std::cout << "\nPerformance\n-----------\n";
    if (sim.hitCycleLimit)
        std::cout << "WARNING: stopped at the cycle limit (" << sim.config.maxCycles << ")\n";
    std::cout << "Total execution time : " << s.cycles << " cycles\n";
    std::cout << "Instructions committed: " << s.committed << "\n";

    double ipc = 0.0;
    if (s.cycles > 0) ipc = (double)s.committed / s.cycles;
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "IPC                   : " << ipc << "\n";
    std::cout << "Conditional branches  : " << s.branches << "\n";
    std::cout << "Mispredictions        : " << s.mispredicts << "\n";
    std::cout << std::setprecision(2);
    if (s.branches > 0)
        std::cout << "Misprediction rate    : " << 100.0 * s.mispredicts / s.branches << " %\n";
    else
        std::cout << "Misprediction rate    : N/A (no branches)\n";

    std::cout << "\nFinal registers: ";
    for (int r = 0; r < NUM_REGS; r++) std::cout << "R" << r << "=" << asSigned(sim.regs[r]) << " ";
    std::cout << "\nMemory (initialised or written locations):\n";
    for (std::set<uint16_t>::const_iterator it = sim.usedAddresses.begin(); it != sim.usedAddresses.end(); ++it)
        std::cout << "  M[" << *it << "] = " << asSigned(sim.memory[*it]) << "\n";
}

int main(int argc, char** argv) {
    std::string programFile, dataFile, configFile;
    long start = 0;
    long maxCycles = -1;
    bool trace = false;
    bool stepMode = false;

    // ---------------- read the command line ----------------
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = (i + 1 < argc);

        if (arg == "--trace") {
            trace = true;
        } else if (arg == "--step") {
            trace = true;
            stepMode = true;
        } else if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        } else if (arg == "--start" || arg == "--data" || arg == "--config" || arg == "--max-cycles") {
            if (!hasValue) {
                std::cerr << "missing value for " << arg << "\n";
                return 1;
            }
            std::string value = argv[++i];
            if (arg == "--start") start = std::stol(value, nullptr, 0);
            if (arg == "--data") dataFile = value;
            if (arg == "--config") configFile = value;
            if (arg == "--max-cycles") maxCycles = std::stol(value);
        } else if (programFile.empty()) {
            programFile = arg;
        } else {
            std::cerr << "unexpected argument: " << arg << "\n";
            printUsage();
            return 1;
        }
    }
    if (programFile.empty()) {
        printUsage();
        return 1;
    }
    if (start < 0 || start > 0xFFFF) {
        std::cerr << "start address out of range\n";
        return 1;
    }

    // ---------------- load the program, data and hardware ----------------
    std::string text, error;
    if (!readFile(programFile, text)) {
        std::cerr << "cannot read " << programFile << "\n";
        return 1;
    }
    Program program;
    if (!parseProgram(text, (int)start, program, error)) {
        std::cerr << "Assembly error: " << error << "\n";
        return 1;
    }

    std::vector<DataItem> data;
    if (!dataFile.empty()) {
        std::string dataText;
        if (!readFile(dataFile, dataText)) {
            std::cerr << "cannot read " << dataFile << "\n";
            return 1;
        }
        if (!parseData(dataText, data, error)) {
            std::cerr << "Data error: " << error << "\n";
            return 1;
        }
    }

    HwConfig config;
    if (!configFile.empty() && !loadConfigFile(configFile, config, error)) {
        std::cerr << "Config error: " << error << "\n";
        return 1;
    }
    if (maxCycles > 0) config.maxCycles = maxCycles;

    // ---------------- simulate ----------------
    std::cout << "femTomas - Tomasulo simulator (" << program.code.size() << " instructions, start address "
              << program.start << ")\n\n";

    Simulator sim(program, config, data);
    while (!sim.step()) {
        if (trace) sim.printState(std::cout);
        if (stepMode) {
            std::cout << "[Enter = next cycle, q = run to end] " << std::flush;
            std::string answer;
            if (!std::getline(std::cin, answer) || answer == "q") stepMode = false;
        }
    }
    if (trace) sim.printState(std::cout);

    printResults(sim);
    return 0;
}
