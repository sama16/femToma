// tomasulo.cpp - the Tomasulo simulator
#include "tomasulo.h"

#include <iomanip>
#include <string>

// =====================================================================
//  Setup
// =====================================================================

Simulator::Simulator(const Program& prog, const HwConfig& cfg, const std::vector<DataItem>& data) {
    program = prog;
    config = cfg;

    // Memory starts at 0, then the data file values are loaded
    memory.assign(65536, 0);
    for (size_t i = 0; i < data.size(); i++) {
        memory[data[i].address] = data[i].value;
        usedAddresses.insert(data[i].address);
    }

    // All registers 0, and nobody is going to write them yet
    for (int r = 0; r < NUM_REGS; r++) {
        regs[r] = 0;
        regStatus[r] = -1;
    }

    // Create the reservation stations, unit by unit (Load1, Load2, Store1, ...)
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

bool Simulator::insideProgram(int address) const {
    return address >= program.start && address < program.start + (int)program.code.size();
}

// Operand J and K of each instruction:
//   LOAD  rA, off(rB)  : K = rB (base address)
//   STORE rA, off(rB)  : J = rA (data to store), K = rB (base address)
//   BEQ   rA, rB       : J = rA, K = rB
//   RET                : J = R1
//   ADD/SUB/NOR/MUL rA, rB, rC : J = rB, K = rC
//
// A STORE does NOT need its data (J) to start: executing a store only
// computes the address. The data must arrive before its WRITE stage.
bool needsJ(Op op) {
    return op == OP_BEQ || op == OP_RET || op == OP_ADD || op == OP_SUB || op == OP_NOR ||
           op == OP_MUL;
}

bool needsK(Op op) {
    return op == OP_LOAD || op == OP_STORE || op == OP_BEQ || op == OP_ADD || op == OP_SUB ||
           op == OP_NOR || op == OP_MUL;
}

// =====================================================================
//  One clock cycle
// =====================================================================

bool Simulator::step() {
    if (done) return true;

    cycle++;
    noIssueThisCycle = false;

    commitStage();
    writeStage();
    executeStage();
    issueStage();

    // Finished when there is nothing left to issue and the ROB is empty
    if (robCount == 0 && !storeCommitting && !waitingForRet && !insideProgram(pc)) {
        done = true;
        stats.cycles = cycle;
    } else if (cycle >= config.maxCycles) {
        done = true;
        hitCycleLimit = true;
        stats.cycles = cycle;
    }
    return done;
}

void Simulator::run() {
    while (!step()) {
    }
}

// =====================================================================
//  COMMIT: the oldest instruction (ROB head) leaves the ROB, in order
// =====================================================================

// Remove the head entry from the ROB
void Simulator::retireHead() {
    rob[robHead].busy = false;
    rob[robHead].freeFrom = cycle + 1;
    robHead = (robHead + 1) % config.robSize;
    robCount--;
    stats.committed++;
}

void Simulator::commitStage() {
    // A STORE writes memory during commit. While it does, nothing else commits.
    if (storeCommitting) {
        if (cycle < storeCommitEnd) return;  // still writing
        ROBEntry& head = rob[robHead];
        memory[head.address] = head.value;
        usedAddresses.insert(head.address);
        rows[head.row].commit = cycle;
        storeCommitting = false;
        retireHead();
        return;
    }

    if (robCount == 0) return;
    ROBEntry& head = rob[robHead];

    // Commit only after the result was written, and at least one cycle later
    if (!head.ready || head.writeCycle >= cycle) return;

    if (head.op == OP_STORE) {
        // Start writing memory; it finishes storeMemCycles - 1 cycles from now
        storeCommitting = true;
        storeCommitEnd = cycle + config.storeMemCycles - 1;
        if (storeCommitEnd <= cycle) commitStage();  // a 1-cycle write finishes right now
        return;
    }

    if (head.op == OP_BEQ) {
        stats.branches++;
        rows[head.row].commit = cycle;
        bool mispredicted = head.taken;  // we predicted NOT taken
        uint16_t target = head.target;
        retireHead();
        if (mispredicted) {
            // Everything issued after the branch was on the wrong path
            stats.mispredicts++;
            flushEverything();
            pc = target;
            noIssueThisCycle = true;  // the correct path issues from the next cycle
        }
        return;
    }

    // Any other instruction: copy its result into the register file
    if (head.dest > 0) {  // writes to R0 are ignored
        regs[head.dest] = head.value;
        // If no newer instruction renamed this register, it is now up to date
        if (regStatus[head.dest] == robHead) regStatus[head.dest] = -1;
    }
    rows[head.row].commit = cycle;
    retireHead();
}

// Branch misprediction: the branch has just left the ROB, so everything still
// in the ROB and in the reservation stations is on the wrong path.
void Simulator::flushEverything() {
    for (size_t i = 0; i < rob.size(); i++) {
        if (!rob[i].busy) continue;
        rows[rob[i].row].flushed = true;
        stats.flushed++;
        rob[i].busy = false;
        rob[i].freeFrom = cycle + 1;
    }
    for (size_t i = 0; i < stations.size(); i++) {
        if (!stations[i].busy) continue;
        stations[i].busy = false;
        stations[i].freeFrom = cycle + 1;
    }
    robTail = robHead;
    robCount = 0;
    for (int r = 0; r < NUM_REGS; r++) regStatus[r] = -1;
    waitingForRet = false;
}

// =====================================================================
//  WRITE: a finished instruction puts its result in the ROB
//         (and broadcasts it on the CDB to the waiting stations)
// =====================================================================

void Simulator::writeResult(ReservationStation& rs) {
    ROBEntry& entry = rob[rs.robIndex];
    rows[rs.row].write = cycle;

    if (rs.op == OP_STORE) {
        entry.address = rs.result;
        entry.value = rs.Vj;  // the data to store
    } else if (rs.op == OP_BEQ) {
        entry.taken = rs.taken;
        entry.target = rs.target;
    } else if (rs.op == OP_RET) {
        // Now we know where RET goes: issue continues there next cycle
        pc = rs.result;
        waitingForRet = false;
        noIssueThisCycle = true;
    } else {
        // LOAD, CALL, ADD, SUB, NOR, MUL: broadcast the value on the CDB.
        // Every station waiting for this ROB entry takes the value.
        entry.value = rs.result;
        for (size_t i = 0; i < stations.size(); i++) {
            ReservationStation& other = stations[i];
            if (!other.busy) continue;
            if (other.Qj == rs.robIndex) {
                other.Vj = rs.result;
                other.Qj = -1;
                other.jReadyFrom = cycle + 1;
            }
            if (other.Qk == rs.robIndex) {
                other.Vk = rs.result;
                other.Qk = -1;
                other.kReadyFrom = cycle + 1;
            }
        }
    }

    entry.ready = true;
    entry.writeCycle = cycle;
    rs.busy = false;          // the station is free again ...
    rs.freeFrom = cycle + 1;  // ... from the next cycle
}

void Simulator::writeStage() {
    // STORE, BEQ and RET produce no register value, so they do not need the
    // CDB and can all write in the same cycle. The others need the CDB.
    std::vector<int> needCDB;  // stations waiting for the CDB

    for (size_t i = 0; i < stations.size(); i++) {
        ReservationStation& rs = stations[i];
        if (!rs.busy || !rs.finished) continue;
        if (rs.execEnd >= cycle) continue;  // write at least one cycle after execution ends

        if (rs.op == OP_STORE) {
            // A store also needs its data before it can write
            if (rs.Qj == -1 && rs.jReadyFrom <= cycle) writeResult(rs);
        } else if (rs.op == OP_BEQ || rs.op == OP_RET) {
            writeResult(rs);
        } else {
            needCDB.push_back((int)i);
        }
    }

    // Only cdbCount results per cycle (1 by default): the OLDEST goes first.
    for (int written = 0; written < config.cdbCount; written++) {
        int oldest = -1;
        for (size_t k = 0; k < needCDB.size(); k++) {
            int s = needCDB[k];
            if (s == -1) continue;  // already written
            if (oldest == -1 || stations[s].row < stations[needCDB[oldest]].row) oldest = (int)k;
        }
        if (oldest == -1) break;
        writeResult(stations[needCDB[oldest]]);
        needCDB[oldest] = -1;
    }
}

// =====================================================================
//  EXECUTE: start instructions whose operands are ready
// =====================================================================

// A LOAD may start only when every OLDER store in the ROB already knows its
// address, and none of them writes the address this load reads.
// (Otherwise the load could read an old value from memory.)
bool Simulator::loadCanStart(const ReservationStation& rs) const {
    uint16_t loadAddress = to16(rs.Vk + rs.imm);
    for (int i = robHead; i != rs.robIndex; i = (i + 1) % config.robSize) {
        const ROBEntry& older = rob[i];
        if (!older.busy || older.op != OP_STORE) continue;
        if (!older.addressKnown) return false;
        if (older.address == loadAddress) return false;
    }
    return true;
}

// Called in the last cycle of execution: do the actual operation
void Simulator::computeResult(ReservationStation& rs) {
    int instructionPC = rows[rs.row].pc;

    switch (rs.op) {
        case OP_LOAD:
            rs.result = memory[to16(rs.Vk + rs.imm)];
            break;
        case OP_STORE:
            rs.result = to16(rs.Vk + rs.imm);  // the address
            rob[rs.robIndex].address = rs.result;
            rob[rs.robIndex].addressKnown = true;
            break;
        case OP_BEQ:
            rs.taken = (rs.Vj == rs.Vk);
            rs.target = to16(instructionPC + 1 + rs.imm);
            break;
        case OP_CALL:
            rs.result = to16(instructionPC + 1);  // return address, goes to R1
            break;
        case OP_RET:
            rs.result = rs.Vj;  // jump to the address in R1
            break;
        case OP_ADD:
            rs.result = to16(rs.Vj + rs.Vk);
            break;
        case OP_SUB:
            rs.result = to16(rs.Vj - rs.Vk);
            break;
        case OP_NOR:
            rs.result = to16(~(rs.Vj | rs.Vk));
            break;
        case OP_MUL:
            rs.result = to16((int)(((uint32_t)rs.Vj * rs.Vk) & 0xFFFF));  // keep the low 16 bits
            break;
    }
}

void Simulator::executeStage() {
    for (size_t i = 0; i < stations.size(); i++) {
        ReservationStation& rs = stations[i];
        if (!rs.busy) continue;
        TimingRow& row = rows[rs.row];

        if (!rs.started) {
            // Can it start this cycle?
            if (cycle <= row.issue) continue;  // not in the same cycle it was issued
            if (needsJ(rs.op) && (rs.Qj != -1 || rs.jReadyFrom > cycle)) continue;
            if (needsK(rs.op) && (rs.Qk != -1 || rs.kReadyFrom > cycle)) continue;
            if (rs.op == OP_LOAD && !loadCanStart(rs)) continue;

            rs.started = true;
            rs.execEnd = cycle + config.units[rs.unit].execCycles - 1;
            row.execStart = cycle;
            row.execEnd = rs.execEnd;
        }

        if (!rs.finished && rs.execEnd == cycle) {
            computeResult(rs);
            rs.finished = true;
        }
    }
}

// =====================================================================
//  ISSUE: send the next instruction to a reservation station + ROB entry
// =====================================================================

// Get the value of a source register, or the ROB entry we must wait for
void Simulator::readOperand(int reg, uint16_t& V, int& Q, long& readyFrom) const {
    readyFrom = cycle + 1;
    Q = -1;
    if (reg == 0) {           // R0 is always 0
        V = 0;
        return;
    }
    int robIndex = regStatus[reg];
    if (robIndex == -1) {     // register file is up to date
        V = regs[reg];
        return;
    }
    if (rob[robIndex].ready) {  // value already computed, waiting in the ROB
        V = rob[robIndex].value;
        return;
    }
    Q = robIndex;             // not computed yet: wait for it on the CDB
}

void Simulator::issueStage() {
    if (noIssueThisCycle || waitingForRet || !insideProgram(pc)) return;

    // Need a free ROB entry ...
    if (robCount >= config.robSize) return;
    if (rob[robTail].busy || rob[robTail].freeFrom > cycle) return;

    // ... and a free reservation station of the right unit
    int index = pc - program.start;
    const Instruction& ins = program.code[index];
    int station = -1;
    for (size_t i = 0; i < stations.size(); i++) {
        if (stations[i].unit == unitOf(ins.op) && !stations[i].busy && stations[i].freeFrom <= cycle) {
            station = (int)i;
            break;
        }
    }
    if (station == -1) return;  // structural hazard: wait

    // New row in the timing table
    TimingRow row;
    row.index = index;
    row.pc = pc;
    row.issue = cycle;
    rows.push_back(row);
    int rowNumber = (int)rows.size() - 1;

    // Fill the ROB entry
    int robIndex = robTail;
    ROBEntry& entry = rob[robIndex];
    entry = ROBEntry();
    entry.busy = true;
    entry.row = rowNumber;
    entry.op = ins.op;
    entry.dest = destRegister(ins);
    robTail = (robTail + 1) % config.robSize;
    robCount++;

    // Fill the reservation station
    ReservationStation& rs = stations[station];
    Unit unit = rs.unit;
    int number = rs.number;
    rs = ReservationStation();
    rs.unit = unit;
    rs.number = number;
    rs.busy = true;
    rs.row = rowNumber;
    rs.robIndex = robIndex;
    rs.op = ins.op;
    rs.imm = ins.imm;

    if (ins.op == OP_LOAD) {
        readOperand(ins.rB, rs.Vk, rs.Qk, rs.kReadyFrom);
    } else if (ins.op == OP_STORE || ins.op == OP_BEQ) {
        readOperand(ins.rA, rs.Vj, rs.Qj, rs.jReadyFrom);
        readOperand(ins.rB, rs.Vk, rs.Qk, rs.kReadyFrom);
    } else if (ins.op == OP_RET) {
        readOperand(1, rs.Vj, rs.Qj, rs.jReadyFrom);
    } else if (ins.op != OP_CALL) {  // ADD SUB NOR MUL
        readOperand(ins.rB, rs.Vj, rs.Qj, rs.jReadyFrom);
        readOperand(ins.rC, rs.Vk, rs.Qk, rs.kReadyFrom);
    }

    // Register renaming: from now on, the destination register's value comes
    // from this ROB entry. Done AFTER reading the sources (ADD R1, R1, R1).
    if (entry.dest > 0) regStatus[entry.dest] = robIndex;

    // Which instruction issues next?
    if (ins.op == OP_BEQ)
        pc = pc + 1;                // predict NOT taken
    else if (ins.op == OP_CALL)
        pc = pc + 1 + ins.imm;      // target is a constant, known now
    else if (ins.op == OP_RET)
        waitingForRet = true;       // target is in R1: wait until RET writes
    else
        pc = pc + 1;
}

// =====================================================================
//  Text dump of the whole processor (used by --trace / --step)
// =====================================================================

static std::string robName(int index) {
    if (index < 0) return "-";
    return "ROB" + std::to_string(index);
}

void Simulator::printState(std::ostream& out) const {
    out << "==================== Cycle " << cycle << " ====================\n";

    out << "Reservation stations:\n";
    out << "  " << std::left << std::setw(10) << "Name" << std::setw(6) << "Busy" << std::setw(7) << "Op"
        << std::setw(8) << "Vj" << std::setw(8) << "Vk" << std::setw(7) << "Qj" << std::setw(7) << "Qk"
        << std::setw(6) << "A" << std::setw(7) << "Dest" << "State\n";
    for (size_t i = 0; i < stations.size(); i++) {
        const ReservationStation& rs = stations[i];
        out << "  " << std::left << std::setw(10) << unitName(rs.unit) + std::to_string(rs.number);
        if (!rs.busy) {
            out << "no\n";
            continue;
        }
        std::string state = "waiting";
        if (rs.started) state = rs.finished ? "done" : "executing";
        out << std::setw(6) << "yes" << std::setw(7) << opName(rs.op)
            << std::setw(8) << (rs.Qj < 0 ? std::to_string(rs.Vj) : "")
            << std::setw(8) << (rs.Qk < 0 ? std::to_string(rs.Vk) : "")
            << std::setw(7) << robName(rs.Qj) << std::setw(7) << robName(rs.Qk)
            << std::setw(6) << rs.imm << std::setw(7) << robName(rs.robIndex) << state << "\n";
    }

    out << "Reorder buffer (head=" << robHead << ", tail=" << robTail << ", count=" << robCount << "):\n";
    for (int i = 0; i < config.robSize; i++) {
        const ROBEntry& e = rob[i];
        out << "  ROB" << i << ((i == robHead && robCount) ? " <head " : "       ");
        if (!e.busy) {
            out << "empty\n";
            continue;
        }
        std::string dest = (e.dest < 0) ? "-" : "R" + std::to_string(e.dest);
        out << std::left << std::setw(22) << program.source[rows[e.row].index] << " dest=" << std::setw(3)
            << dest << " ready=" << (e.ready ? "yes" : "no ");
        if (e.ready) out << " value=" << e.value;
        if (e.op == OP_STORE && e.addressKnown) out << " addr=" << e.address;
        if (e.op == OP_BEQ && e.ready) out << (e.taken ? " TAKEN" : " not-taken");
        out << "\n";
    }

    out << "Register status: ";
    for (int r = 1; r < NUM_REGS; r++) out << "R" << r << "=" << robName(regStatus[r]) << " ";
    out << "\nRegisters:       ";
    for (int r = 0; r < NUM_REGS; r++) out << "R" << r << "=" << asSigned(regs[r]) << " ";
    out << "\nNext PC to issue: ";
    if (waitingForRet)
        out << "(waiting for RET target)";
    else
        out << pc;
    out << "\n\n";
}
