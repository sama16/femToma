// tomasulo.h - cycle-level simulator of a single-issue out-of-order 16-bit
// processor using Tomasulo's algorithm with a reorder buffer (speculation).
//
// Stages simulated per instruction: ISSUE -> EXECUTE -> WRITE -> COMMIT.
// Inside one simulated cycle the stages are evaluated in the order
//   commit, write, execute, issue
// and every "this result becomes usable" event is stamped with cycle+1, so a
// value broadcast in cycle c can only be used for execution starting in c+1.
#pragma once
#include "config.h"
#include "isa.h"
#include "parser.h"

#include <cstdint>
#include <ostream>
#include <set>
#include <string>
#include <vector>

// One entry per *dynamic* (issued) instruction: the timing table row.
struct DynInstr {
    int staticIdx = -1;   // index into Program::code
    uint16_t pc = 0;
    long issue = -1, execStart = -1, execEnd = -1, write = -1, commit = -1;
    bool flushed = false;  // squashed by a branch misprediction
};

struct ReservationStation {
    UnitType type = UnitType::ADDSUB;
    int idInType = 0;         // e.g. AddSub1, AddSub2 (for printing)
    bool busy = false;
    long freeAt = 0;          // cycle from which a freed station can be reused

    int dyn = -1;             // index into history
    int rob = -1;             // destination ROB tag
    Op op = Op::ADD;
    uint16_t Vj = 0, Vk = 0;  // operand values
    int Qj = -1, Qk = -1;     // ROB tags producing the operands (-1 = value ready)
    long readyJ = 0, readyK = 0;  // first cycle each operand may be used
    int imm = 0;

    bool started = false, finished = false;
    long execEnd = -1;
    uint16_t result = 0;      // value to write / store address / RET target
    bool taken = false;       // BEQ outcome
    uint16_t target = 0;      // BEQ target
};

struct ROBEntry {
    bool busy = false;
    long freeAt = 0;
    int dyn = -1;
    Op op = Op::ADD;
    int dest = -1;            // destination register (-1 = none)
    bool ready = false;       // result written (WRITE stage done)
    long writeCycle = -1;
    uint16_t value = 0;       // register value, or store data
    bool addrKnown = false;   // STORE: address computed
    uint16_t addr = 0;        // STORE: memory address
    bool taken = false;       // BEQ: actual outcome
    uint16_t target = 0;      // BEQ: taken target
};

struct Stats {
    long cycles = 0;
    long committed = 0;
    long branches = 0;     // committed conditional branches
    long mispredicts = 0;  // committed BEQs that were taken (predictor = always not taken)
    long flushed = 0;      // instructions squashed
};

class Simulator {
public:
    Simulator(const Program& prog, const HwConfig& cfg, const DataInit& data);

    // Simulates one clock cycle. Returns true when the program has finished.
    bool step();
    void run();

    bool finished() const { return done_; }
    bool hitCycleLimit() const { return hitLimit_; }
    long cycle() const { return cyc_; }
    const Stats& stats() const { return stats_; }
    const std::vector<DynInstr>& history() const { return hist_; }
    const Program& program() const { return prog_; }

    uint16_t reg(int r) const { return regs_[r]; }
    uint16_t mem(uint16_t a) const { return mem_[a]; }
    const std::set<uint16_t>& touchedAddresses() const { return touched_; }

    // Dumps reservation stations, ROB, register status and register file.
    void printState(std::ostream& os) const;

private:
    void commitStage();
    void writeStage();
    void executeStage();
    void issueStage();

    void doWrite(ReservationStation& rs);
    void compute(ReservationStation& rs);
    bool loadMayStart(const ReservationStation& rs) const;
    void readOperand(int r, uint16_t& V, int& Q, long& ready) const;
    void retireHead();
    void flushAll();
    bool inProgram(int pc) const;
    bool needsJ(Op op) const;
    bool needsK(Op op) const;

    Program prog_;
    HwConfig cfg_;

    std::vector<uint16_t> mem_;
    std::set<uint16_t> touched_;
    uint16_t regs_[NUM_REGS] = {0};
    int rat_[NUM_REGS];  // register status: ROB tag or -1

    std::vector<ReservationStation> rs_;
    std::vector<ROBEntry> rob_;
    int head_ = 0, tail_ = 0, robCount_ = 0;

    std::vector<DynInstr> hist_;
    Stats stats_;

    int pc_ = 0;                  // next instruction to issue
    long cyc_ = 0;
    bool retStall_ = false;       // issue waits until a RET resolves its target
    bool noIssueThisCycle_ = false;
    bool storeCommitting_ = false;
    long storeCommitEnd_ = -1;
    bool done_ = false;
    bool hitLimit_ = false;
};
