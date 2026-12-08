// main.cpp - the console version of femTomas
//
// How to run it:
//   femtomas program.asm --data file.dat
//   femtomas program.asm --data file.dat --start 100
//   femtomas program.asm --data file.dat --config hardware.cfg
//
// It reads the files, runs the simulator to the end, and prints:
//   the timing table, the performance numbers, the registers and the memory.
#include "config.h"
#include "parser.h"
#include "tomasulo.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace std;

// read a whole file into a string (returns false if the file can't be opened)
bool readFile(const string& path, string& text) {
    ifstream file(path);
    if (!file) {
        return false;
    }
    stringstream buffer;
    buffer << file.rdbuf();
    text = buffer.str();
    return true;
}

// a cycle number as text, or "-" if it never happened
string cell(long value) {
    if (value < 0) {
        return "-";
    }
    return to_string(value);
}

// print the timing table
// showFlushed = false: the instructions that finished
// showFlushed = true:  the instructions that were thrown away
void printTable(Simulator& sim, bool showFlushed) {
    printf("%-4s%-6s%-24s%7s%11s%9s%7s%8s\n", "#", "PC", "Instruction", "Issue", "ExecStart", "ExecEnd",
           "Write", "Commit");
    printf("----------------------------------------------------------------------------\n");

    int number = 0;
    for (int i = 0; i < (int)sim.rows.size(); i++) {
        TimingRow row = sim.rows[i];
        if (row.flushed != showFlushed) {
            continue;
        }
        number = number + 1;

        string text = sim.program.source[row.index];
        string commit = cell(row.commit);
        if (row.flushed) {
            commit = "flushed";
        }

        printf("%-4d%-6d%-24s%7s%11s%9s%7s%8s\n", number, row.pc, text.c_str(), cell(row.issue).c_str(),
               cell(row.execStart).c_str(), cell(row.execEnd).c_str(), cell(row.write).c_str(),
               commit.c_str());
    }
}

int main(int argc, char* argv[]) {
    // ---------------- 1. read the command line ----------------
    if (argc < 2) {
        cout << "Usage: femtomas program.asm [--data file.dat] [--start N] [--config file.cfg]\n";
        return 1;
    }

    string programFile = argv[1];
    string dataFile = "";
    string configFile = "";
    int start = 0;

    for (int i = 2; i < argc; i++) {
        string option = argv[i];
        if (i + 1 >= argc) {
            cout << "missing value after " << option << "\n";
            return 1;
        }
        string value = argv[i + 1];
        i = i + 1;  // we used the value too

        if (option == "--data") {
            dataFile = value;
        } else if (option == "--start") {
            start = stoi(value);
        } else if (option == "--config") {
            configFile = value;
        } else {
            cout << "unknown option: " << option << "\n";
            return 1;
        }
    }

    if (start < 0 || start > 65535) {
        cout << "start address out of range\n";
        return 1;
    }

    // ---------------- 2. read the program ----------------
    string text;
    string error;
    if (!readFile(programFile, text)) {
        cout << "cannot read " << programFile << "\n";
        return 1;
    }
    Program program;
    if (!parseProgram(text, start, program, error)) {
        cout << "Assembly error: " << error << "\n";
        return 1;
    }

    // ---------------- 3. read the data (optional) ----------------
    vector<DataItem> data;
    if (dataFile != "") {
        string dataText;
        if (!readFile(dataFile, dataText)) {
            cout << "cannot read " << dataFile << "\n";
            return 1;
        }
        if (!parseData(dataText, data, error)) {
            cout << "Data error: " << error << "\n";
            return 1;
        }
    }

    // ---------------- 4. the hardware (optional config file) ----------------
    HwConfig config;
    if (configFile != "") {
        if (!loadConfigFile(configFile, config, error)) {
            cout << "Config error: " << error << "\n";
            return 1;
        }
    }

    // ---------------- 5. run the simulator ----------------
    printf("femTomas - Tomasulo simulator (%d instructions, start address %d)\n\n",
           (int)program.code.size(), program.start);

    Simulator sim(program, config, data);
    sim.run();

    // ---------------- 6. print the results ----------------
    printf("Instruction timing (committed instructions, in program order):\n");
    printTable(sim, false);

    if (sim.stats.flushed > 0) {
        printf("\nSquashed (wrong-path) instructions:\n");
        printTable(sim, true);
    }

    long cycles = sim.stats.cycles;
    long done = sim.stats.committed;

    printf("\nPerformance\n-----------\n");
    if (sim.hitCycleLimit) {
        printf("WARNING: stopped at the cycle limit (%ld)\n", sim.config.maxCycles);
    }
    printf("Total execution time : %ld cycles\n", cycles);
    printf("Instructions committed: %ld\n", done);

    double ipc = 0;
    if (cycles > 0) {
        ipc = (double)done / cycles;
    }
    printf("IPC                   : %.3f\n", ipc);
    printf("Conditional branches  : %ld\n", sim.stats.branches);
    printf("Mispredictions        : %ld\n", sim.stats.mispredicts);

    if (sim.stats.branches > 0) {
        double rate = 100.0 * sim.stats.mispredicts / sim.stats.branches;
        printf("Misprediction rate    : %.2f %%\n", rate);
    } else {
        printf("Misprediction rate    : N/A (no branches)\n");
    }

    printf("\nFinal registers: ");
    for (int r = 0; r < NUM_REGS; r++) {
        printf("R%d=%d ", r, asSigned(sim.regs[r]));
    }

    printf("\nMemory (initialised or written locations):\n");
    for (uint16_t address : sim.usedAddresses) {
        printf("  M[%d] = %d\n", address, asSigned(sim.memory[address]));
    }
    return 0;
}
