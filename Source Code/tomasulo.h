// tomasulo.h - the Tomasulo simulator (with a reorder buffer)
//
// Every instruction goes through 4 stages:
//     ISSUE -> EXECUTE -> WRITE -> COMMIT
//
// step() simulates ONE clock cycle. It runs issue first, then commit,
// execute and write. Because issue runs first, it only sees what earlier
// cycles did: a station or ROB entry freed in cycle 5 is reused in cycle 6,
// and a result written in cycle 5 is used by an instruction from cycle 6.
#pragma once
#include "config.h"
#include "isa.h"
#include "parser.h"

#include <cstdint>
#include <set>
#include <vector>

// One row of the output table: when one instruction did each stage (-1 = not yet)
struct TimingRow {
    int index = -1;  // which instruction of the program
    int pc = 0;      // its address
    long issue = -1;
    long execStart = -1;
    long execEnd = -1;
    long write = -1;
    long commit = -1;
    bool flushed = false;  // thrown away after a wrong branch guess
};

// A reservation station: holds one instruction until it can run
struct ReservationStation {
    Unit unit = UNIT_ADDSUB;
    int number = 1;      // AddSub1, AddSub2, ...
    bool busy = false;

    Op op = OP_ADD;
    int row = -1;        // its row in the timing table
    int robIndex = -1;   // the ROB entry it writes its result to
    int imm = 0;         // offset

    // Source operands J and K:
    //   Q = -1      -> the value is ready in V
    //   Q = number  -> waiting for that ROB entry to produce the value
    uint16_t Vj = 0, Vk = 0;
    int Qj = -1, Qk = -1;

    bool started = false;   // execution started
    bool finished = false;  // execution finished, result computed
    long execEnd = -1;      // cycle execution finishes

    uint16_t result = 0;    // value to write (or store address, or RET target)
    bool taken = false;     // BEQ: was it taken?
    uint16_t target = 0;    // BEQ: where it jumps if taken
};

// One entry of the reorder buffer
struct ROBEntry {
    bool busy = false;
    Op op = OP_ADD;
    int row = -1;           // its row in the timing table
    int dest = -1;          // register it writes (-1 = none)
    bool ready = false;     // result written
    long writeCycle = -1;
    uint16_t value = 0;     // the result (for a STORE: the data to store)

    bool addressKnown = false;   // STORE: address computed?
    uint16_t address = 0;        // STORE: memory address
    long memoryDoneCycle = -1;   // STORE: cycle its memory write finishes

    bool taken = false;     // BEQ: real outcome
    uint16_t target = 0;    // BEQ: target if taken
};

struct Stats {
    long cycles = 0;
    long committed = 0;    // instructions completed
    long branches = 0;     // BEQs committed
    long mispredicts = 0;  // BEQs that were taken (we always guess NOT taken)
    long flushed = 0;      // instructions thrown away
};

class Simulator {
public:
    Simulator(const Program& program, const HwConfig& config, const std::vector<DataItem>& data);

    bool step();  // simulate one cycle; returns true when the program is finished
    void run();   // simulate until the end

    // ---------------- the processor (public so the GUI can show it) ----------------
    Program program;
    HwConfig config;

    std::vector<uint16_t> memory;      // 65536 words
    std::set<uint16_t> usedAddresses;  // memory addresses worth showing

    uint16_t regs[NUM_REGS];   // register file
    int regStatus[NUM_REGS];   // register status: ROB entry that will write it, or -1

    std::vector<ReservationStation> stations;
    std::vector<ROBEntry> rob;  // circular queue
    int robHead = 0;            // oldest instruction
    int robTail = 0;            // next free entry
    int robCount = 0;

    std::vector<TimingRow> rows;  // the timing table
    Stats stats;

    int pc = 0;                   // next instruction to issue
    long cycle = 0;
    bool waitingForRet = false;   // stop issuing until RET knows where to return
    bool done = false;
    bool hitCycleLimit = false;

private:
    void issueStage();
    void executeStage();
    void writeStage();
    void commitStage();

    void readOperand(int reg, uint16_t& V, int& Q);
    bool loadCanStart(const ReservationStation& rs);
    void computeResult(ReservationStation& rs);
    void writeResult(ReservationStation& rs);
    void flushEverything();
    bool insideProgram(int address);
};
