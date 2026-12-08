// tomasulo.h - the Tomasulo simulator (with a reorder buffer)
//
// Every instruction goes through 4 stages:
//     ISSUE  ->  EXECUTE  ->  WRITE  ->  COMMIT
//
// step() simulates ONE clock cycle. Inside a cycle the stages are done in
// the order  commit, write, execute, issue. Anything that becomes available
// in cycle c (a written result, a freed station) can be used from cycle c+1.
//
// All the processor state is public so that the GUI can display it.
#pragma once
#include "config.h"
#include "isa.h"
#include "parser.h"

#include <cstdint>
#include <ostream>
#include <set>
#include <vector>

// One row of the output table: the cycle numbers of one issued instruction.
// (-1 means "has not happened yet")
struct TimingRow {
    int index = -1;      // which instruction of the program (position in Program::code)
    int pc = 0;          // its address
    long issue = -1;
    long execStart = -1;
    long execEnd = -1;
    long write = -1;
    long commit = -1;
    bool flushed = false;  // thrown away because of a branch misprediction
};

// A reservation station: holds one instruction until it can execute.
struct ReservationStation {
    Unit unit = UNIT_ADDSUB;
    int number = 1;        // AddSub1, AddSub2, ...
    bool busy = false;
    long freeFrom = 0;     // a freed station can be reused from this cycle

    Op op = OP_ADD;
    int row = -1;          // its row in the timing table
    int robIndex = -1;     // the ROB entry it will write to
    int imm = 0;           // offset

    // Two source operands, J and K. Each one is either
    //   ready:    Q = -1 and V holds the value, or
    //   waiting:  Q = the ROB entry that will produce the value.
    uint16_t Vj = 0, Vk = 0;
    int Qj = -1, Qk = -1;
    long jReadyFrom = 0, kReadyFrom = 0;  // first cycle the value may be used

    bool started = false;  // execution has started
    bool finished = false; // execution has finished (result computed)
    long execEnd = -1;     // cycle in which execution finishes

    uint16_t result = 0;   // value to write (or store address, or RET target)
    bool taken = false;    // BEQ: was the branch taken?
    uint16_t target = 0;   // BEQ: where it jumps if taken
};

// One entry of the reorder buffer (ROB).
struct ROBEntry {
    bool busy = false;
    long freeFrom = 0;
    Op op = OP_ADD;
    int row = -1;            // its row in the timing table
    int dest = -1;           // destination register (-1 = none)
    bool ready = false;      // the WRITE stage is done
    long writeCycle = -1;
    uint16_t value = 0;      // result (for a STORE: the data to store)
    bool addressKnown = false;  // STORE: has the address been computed?
    uint16_t address = 0;       // STORE: memory address
    bool taken = false;      // BEQ: actual outcome
    uint16_t target = 0;     // BEQ: target if taken
};

struct Stats {
    long cycles = 0;
    long committed = 0;    // instructions completed
    long branches = 0;     // BEQs committed
    long mispredicts = 0;  // BEQs that were taken (we always predict NOT taken)
    long flushed = 0;      // instructions thrown away
};

class Simulator {
public:
    Simulator(const Program& program, const HwConfig& config, const std::vector<DataItem>& data);

    bool step();  // simulate one cycle; returns true when the program is finished
    void run();   // simulate until the end
    void printState(std::ostream& out) const;  // text dump used by --trace

    // ---------------- processor state ----------------
    Program program;
    HwConfig config;

    std::vector<uint16_t> memory;      // 65536 words
    std::set<uint16_t> usedAddresses;  // addresses loaded from the data file or stored to

    uint16_t regs[NUM_REGS];       // register file
    int regStatus[NUM_REGS];       // register status table: ROB entry that will write it, or -1

    std::vector<ReservationStation> stations;
    std::vector<ROBEntry> rob;     // circular buffer
    int robHead = 0;               // oldest instruction
    int robTail = 0;               // next free entry
    int robCount = 0;

    std::vector<TimingRow> rows;   // timing table, one row per issued instruction
    Stats stats;

    int pc = 0;                    // next instruction to issue
    long cycle = 0;                // current cycle
    bool waitingForRet = false;    // issue is stopped until a RET knows its target
    bool noIssueThisCycle = false; // set after a flush or a RET: issue restarts next cycle
    bool storeCommitting = false;  // a STORE is writing memory in the commit stage
    long storeCommitEnd = -1;      // the cycle that store write finishes
    bool done = false;
    bool hitCycleLimit = false;

private:
    void commitStage();
    void writeStage();
    void executeStage();
    void issueStage();

    void writeResult(ReservationStation& rs);
    void computeResult(ReservationStation& rs);
    bool loadCanStart(const ReservationStation& rs) const;
    void readOperand(int reg, uint16_t& V, int& Q, long& readyFrom) const;
    void retireHead();
    void finishStore();
    void flushEverything();
    bool insideProgram(int address) const;
};

// Which source operands an instruction must have before it can START executing
bool needsJ(Op op);
bool needsK(Op op);
