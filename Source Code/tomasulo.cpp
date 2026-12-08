// tomasulo.cpp - the Tomasulo simulator
#include "tomasulo.h"

// =====================================================================
//  Setup
// =====================================================================

Simulator::Simulator(const Program& prog, const HwConfig& cfg, const std::vector<DataItem>& data) {
    program = prog;
    config = cfg;

    // memory: all zeros, then the values from the data file
    memory.assign(65536, 0);
    for (size_t i = 0; i < data.size(); i++) {
        memory[data[i].address] = data[i].value;
        usedAddresses.insert(data[i].address);
    }

    // registers: all 0, and no instruction is going to write them yet
    for (int r = 0; r < NUM_REGS; r++) {
        regs[r] = 0;
        regStatus[r] = -1;
    }

    // reservation stations: Load1, Load2, Store1, Beq1, Beq2, ...
    for (int u = 0; u < NUM_UNITS; u++) {
        for (int n = 1; n <= config.units[u].stations; n++) {
            ReservationStation rs;
            rs.unit = (Unit)u;
            rs.number = n;
            stations.push_back(rs);
        }
    }

    rob.assign(config.robSize, ROBEntry());
    pc = program.start;
}

bool Simulator::insideProgram(int address) {
    return address >= program.start && address < program.start + (int)program.code.size();
}

// =====================================================================
//  One clock cycle
// =====================================================================

bool Simulator::step() {
    if (done) return true;
    cycle++;

    issueStage();    // 1. uses the state left by the previous cycle
    commitStage();   // 2. the oldest instruction finishes (frees space for next cycle)
    executeStage();  // 3. start / finish execution
    writeStage();    // 4. results are broadcast (usable from next cycle)

    // finished: nothing left to issue and the ROB is empty
    if (robCount == 0 && !waitingForRet && !insideProgram(pc)) {
        done = true;
    } else if (cycle >= config.maxCycles) {  // safety stop for infinite loops
        done = true;
        hitCycleLimit = true;
    }
    if (done) stats.cycles = cycle;
    return done;
}

void Simulator::run() {
    while (!step()) {
    }
}

// =====================================================================
//  1. ISSUE: put the next instruction in a reservation station + ROB entry
// =====================================================================

// Read a source register: either its value (Q = -1), or the ROB entry to wait for
void Simulator::readOperand(int reg, uint16_t& V, int& Q) {
    V = 0;
    Q = -1;
    if (reg == 0) return;                // R0 is always 0
    int robIndex = regStatus[reg];
    if (robIndex == -1)
        V = regs[reg];                   // the register file is up to date
    else if (rob[robIndex].ready)
        V = rob[robIndex].value;         // already computed, waiting in the ROB
    else
        Q = robIndex;                    // not computed yet: wait for it
}

void Simulator::issueStage() {
    if (waitingForRet || !insideProgram(pc)) return;

    // need a free ROB entry...
    if (robCount == config.robSize) return;

    // ...and a free station of the right unit
    int index = pc - program.start;
    const Instruction& ins = program.code[index];
    ReservationStation* rs = nullptr;
    for (size_t i = 0; i < stations.size(); i++) {
        if (stations[i].unit == unitOf(ins.op) && !stations[i].busy) {
            rs = &stations[i];
            break;
        }
    }
    if (rs == nullptr) return;  // all busy: wait (structural hazard)

    // a new row in the timing table
    TimingRow row;
    row.index = index;
    row.pc = pc;
    row.issue = cycle;
    rows.push_back(row);

    // fill the ROB entry
    int robIndex = robTail;
    rob[robIndex] = ROBEntry();
    rob[robIndex].busy = true;
    rob[robIndex].op = ins.op;
    rob[robIndex].row = (int)rows.size() - 1;
    rob[robIndex].dest = destRegister(ins);
    robTail = (robTail + 1) % config.robSize;
    robCount++;

    // fill the reservation station (keep its name)
    Unit unit = rs->unit;
    int number = rs->number;
    *rs = ReservationStation();
    rs->unit = unit;
    rs->number = number;
    rs->busy = true;
    rs->op = ins.op;
    rs->row = (int)rows.size() - 1;
    rs->robIndex = robIndex;
    rs->imm = ins.imm;

    // read the source registers:
    //   LOAD: K = base      STORE: J = data, K = base      BEQ: J, K = the two registers
    //   RET:  J = R1        ADD/SUB/NOR/MUL: J = rB, K = rC      CALL: nothing
    if (ins.op == OP_LOAD) {
        readOperand(ins.rB, rs->Vk, rs->Qk);
    } else if (ins.op == OP_STORE || ins.op == OP_BEQ) {
        readOperand(ins.rA, rs->Vj, rs->Qj);
        readOperand(ins.rB, rs->Vk, rs->Qk);
    } else if (ins.op == OP_RET) {
        readOperand(1, rs->Vj, rs->Qj);
    } else if (ins.op != OP_CALL) {
        readOperand(ins.rB, rs->Vj, rs->Qj);
        readOperand(ins.rC, rs->Vk, rs->Qk);
    }

    // register renaming: from now on this register's newest value comes from
    // this ROB entry (done after reading the sources, for ADD R1, R1, R1)
    int dest = rob[robIndex].dest;
    if (dest > 0) regStatus[dest] = robIndex;

    // next instruction to issue
    if (ins.op == OP_CALL)
        pc = pc + 1 + ins.imm;   // jump to the function (target is a constant)
    else if (ins.op == OP_RET)
        waitingForRet = true;    // target is in R1: wait until RET finds it
    else
        pc = pc + 1;             // also for BEQ: we guess "not taken"
}

// =====================================================================
//  2. EXECUTE: run instructions whose operands are ready
// =====================================================================

// A LOAD may start only if every OLDER store already knows its address and
// none of them writes to the address this load reads.
bool Simulator::loadCanStart(const ReservationStation& rs) {
    uint16_t loadAddress = to16(rs.Vk + rs.imm);
    for (int i = robHead; i != rs.robIndex; i = (i + 1) % config.robSize) {
        if (rob[i].busy && rob[i].op == OP_STORE) {
            if (!rob[i].addressKnown || rob[i].address == loadAddress) return false;
        }
    }
    return true;
}

// The actual operation, done in the last execution cycle
void Simulator::computeResult(ReservationStation& rs) {
    int instructionPC = rows[rs.row].pc;
    switch (rs.op) {
        case OP_LOAD:  rs.result = memory[to16(rs.Vk + rs.imm)]; break;
        case OP_STORE:
            rs.result = to16(rs.Vk + rs.imm);           // the address
            rob[rs.robIndex].address = rs.result;
            rob[rs.robIndex].addressKnown = true;
            break;
        case OP_BEQ:
            rs.taken = (rs.Vj == rs.Vk);
            rs.target = to16(instructionPC + 1 + rs.imm);
            break;
        case OP_CALL:  rs.result = to16(instructionPC + 1); break;  // return address
        case OP_RET:   rs.result = rs.Vj; break;                    // jump to R1
        case OP_ADD:   rs.result = to16(rs.Vj + rs.Vk); break;
        case OP_SUB:   rs.result = to16(rs.Vj - rs.Vk); break;
        case OP_NOR:   rs.result = to16(~(rs.Vj | rs.Vk)); break;
        case OP_MUL:   rs.result = to16((int)((uint32_t)rs.Vj * rs.Vk)); break;
    }
}

void Simulator::executeStage() {
    for (size_t i = 0; i < stations.size(); i++) {
        ReservationStation& rs = stations[i];
        if (!rs.busy) continue;

        if (!rs.started) {
            if (rows[rs.row].issue == cycle) continue;          // issued this cycle: wait
            if (rs.Qk != -1) continue;                          // operand K not ready
            if (rs.Qj != -1 && rs.op != OP_STORE) continue;     // operand J not ready
            //   (a STORE only needs its base to start; its data can come later)
            if (rs.op == OP_LOAD && !loadCanStart(rs)) continue;

            rs.started = true;
            rs.execEnd = cycle + config.units[rs.unit].execCycles - 1;
            rows[rs.row].execStart = cycle;
            rows[rs.row].execEnd = rs.execEnd;
        }

        if (!rs.finished && rs.execEnd == cycle) {
            computeResult(rs);
            rs.finished = true;
        }
    }
}

// =====================================================================
//  3. WRITE: put the result in the ROB and send it to waiting stations
// =====================================================================

void Simulator::writeResult(ReservationStation& rs) {
    ROBEntry& entry = rob[rs.robIndex];

    if (rs.op == OP_STORE) {
        entry.address = rs.result;
        entry.value = rs.Vj;            // the data to store
    } else if (rs.op == OP_BEQ) {
        entry.taken = rs.taken;
        entry.target = rs.target;
    } else if (rs.op == OP_RET) {
        pc = rs.result;                 // now we know where to return
        waitingForRet = false;
    } else {
        // LOAD, CALL, ADD, SUB, NOR, MUL: broadcast the value on the CDB.
        // Every station waiting for this ROB entry takes it.
        entry.value = rs.result;
        for (size_t i = 0; i < stations.size(); i++) {
            ReservationStation& other = stations[i];
            if (!other.busy) continue;
            if (other.Qj == rs.robIndex) { other.Vj = rs.result; other.Qj = -1; }
            if (other.Qk == rs.robIndex) { other.Vk = rs.result; other.Qk = -1; }
        }
    }

    entry.ready = true;
    entry.writeCycle = cycle;
    rows[rs.row].write = cycle;
    rs.busy = false;  // the station is free again
}

void Simulator::writeStage() {
    // STORE, BEQ and RET don't need the CDB (no register value), so they write at once.
    // The others share ONE CDB: only the oldest of them writes this cycle.
    ReservationStation* oldest = nullptr;

    for (size_t i = 0; i < stations.size(); i++) {
        ReservationStation& rs = stations[i];
        if (!rs.busy || !rs.finished || rs.execEnd == cycle) continue;  // write a cycle after executing

        if (rs.op == OP_STORE) {
            if (rs.Qj == -1) writeResult(rs);   // a store needs its data first
        } else if (rs.op == OP_BEQ || rs.op == OP_RET) {
            writeResult(rs);
        } else if (oldest == nullptr || rs.row < oldest->row) {
            oldest = &rs;
        }
    }

    if (oldest != nullptr) writeResult(*oldest);
}

// =====================================================================
//  4. COMMIT: the oldest instruction (ROB head) finishes, in program order
// =====================================================================

void Simulator::commitStage() {
    if (robCount == 0) return;
    ROBEntry& head = rob[robHead];
    if (!head.ready || head.writeCycle == cycle) return;  // commit a cycle after writing

    if (head.op == OP_STORE) {
        // writing memory takes storeMemCycles (2) cycles; the store stays at the head meanwhile
        if (head.memoryDoneCycle == -1) head.memoryDoneCycle = cycle + config.storeMemCycles - 1;
        if (cycle < head.memoryDoneCycle) return;
        memory[head.address] = head.value;
        usedAddresses.insert(head.address);
    } else if (head.dest > 0) {
        // copy the result into the register file (R0 is never written)
        regs[head.dest] = head.value;
        if (regStatus[head.dest] == robHead) regStatus[head.dest] = -1;  // no newer writer
    }

    bool wrongGuess = (head.op == OP_BEQ && head.taken);  // we guessed "not taken"
    uint16_t target = head.target;
    if (head.op == OP_BEQ) stats.branches++;

    // remove the head from the ROB
    rows[head.row].commit = cycle;
    head.busy = false;
    robHead = (robHead + 1) % config.robSize;
    robCount--;
    stats.committed++;

    if (wrongGuess) {
        stats.mispredicts++;
        flushEverything();  // everything after the branch was the wrong path
        pc = target;        // continue at the real target next cycle
    }
}

// Throw away every instruction still in the ROB and the stations
void Simulator::flushEverything() {
    for (size_t i = 0; i < rob.size(); i++) {
        if (rob[i].busy) {
            rows[rob[i].row].flushed = true;
            stats.flushed++;
            rob[i].busy = false;
        }
    }
    for (size_t i = 0; i < stations.size(); i++) stations[i].busy = false;
    for (int r = 0; r < NUM_REGS; r++) regStatus[r] = -1;
    robTail = robHead;
    robCount = 0;
    waitingForRet = false;
}
