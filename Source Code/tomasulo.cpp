// tomasulo.cpp - the Tomasulo simulator
//
// Every clock cycle, step() does 4 things in this order:
//   1. ISSUE    - put the next instruction in a free reservation station + ROB entry
//   2. COMMIT   - the oldest instruction in the ROB finishes
//   3. EXECUTE  - instructions whose inputs are ready start or finish running
//   4. WRITE    - finished instructions put their result in the ROB and
//                 send it to the stations waiting for it
#include "tomasulo.h"

// =====================================================================
//  Setup
// =====================================================================

Simulator::Simulator(const Program& prog, const HwConfig& cfg, const std::vector<DataItem>& data) {
    program = prog;
    config = cfg;

    // memory: all zeros
    memory.assign(65536, 0);

    // then put in the values from the data file
    for (int i = 0; i < (int)data.size(); i++) {
        memory[data[i].address] = data[i].value;
        usedAddresses.insert(data[i].address);
    }

    // all registers start at 0, and no instruction is going to write them
    for (int r = 0; r < NUM_REGS; r++) {
        regs[r] = 0;
        regStatus[r] = -1;
    }

    // make the reservation stations: Load1, Load2, Store1, Beq1, Beq2, ...
    for (int u = 0; u < NUM_UNITS; u++) {
        for (int n = 1; n <= config.units[u].stations; n++) {
            ReservationStation station;
            station.unit = (Unit)u;
            station.number = n;
            stations.push_back(station);
        }
    }

    // make the empty ROB
    rob.assign(config.robSize, ROBEntry());

    // start at the first instruction
    pc = program.start;
}

// is this address one of the program's instructions?
bool Simulator::insideProgram(int address) {
    int first = program.start;
    int last = program.start + (int)program.code.size() - 1;
    return address >= first && address <= last;
}

// =====================================================================
//  One clock cycle
// =====================================================================

bool Simulator::step() {
    if (done) {
        return true;
    }

    cycle = cycle + 1;

    issueStage();
    commitStage();
    executeStage();
    writeStage();

    // the program is finished when nothing is left to issue and the ROB is empty
    if (robCount == 0 && waitingForRet == false && insideProgram(pc) == false) {
        done = true;
    }

    // safety stop, in case the program loops forever
    if (cycle >= config.maxCycles) {
        done = true;
        hitCycleLimit = true;
    }

    if (done) {
        stats.cycles = cycle;
    }
    return done;
}

void Simulator::run() {
    while (step() == false) {
        // keep going
    }
}

// =====================================================================
//  1. ISSUE
// =====================================================================

// Look at a source register.
// If its value is known: V = the value and Q = -1.
// If not: Q = the ROB entry that will produce it.
void Simulator::readOperand(int reg, uint16_t& V, int& Q) {
    V = 0;
    Q = -1;

    if (reg == 0) {
        return;  // R0 is always 0
    }

    int robIndex = regStatus[reg];

    if (robIndex == -1) {
        V = regs[reg];             // nobody is changing it: use the register file
    } else if (rob[robIndex].ready) {
        V = rob[robIndex].value;   // the new value is already in the ROB
    } else {
        Q = robIndex;              // not ready yet: wait for that ROB entry
    }
}

void Simulator::issueStage() {
    // stop issuing while waiting for a RET, or after the last instruction
    if (waitingForRet) {
        return;
    }
    if (insideProgram(pc) == false) {
        return;
    }

    // the ROB must have a free entry
    if (robCount == config.robSize) {
        return;
    }

    // the instruction to issue
    int index = pc - program.start;
    Instruction ins = program.code[index];

    // find a free reservation station of the right unit
    int s = -1;
    for (int i = 0; i < (int)stations.size(); i++) {
        if (stations[i].unit == unitOf(ins.op) && stations[i].busy == false) {
            s = i;
            break;
        }
    }
    if (s == -1) {
        return;  // all stations of this unit are busy: wait
    }

    // add a row to the timing table
    TimingRow row;
    row.index = index;
    row.pc = pc;
    row.issue = cycle;
    rows.push_back(row);
    int rowNumber = (int)rows.size() - 1;

    // fill the ROB entry at the tail
    int r = robTail;
    rob[r] = ROBEntry();
    rob[r].busy = true;
    rob[r].op = ins.op;
    rob[r].row = rowNumber;
    rob[r].dest = destRegister(ins);

    // move the tail forward (after the last entry, go back to entry 0)
    robTail = robTail + 1;
    if (robTail == config.robSize) {
        robTail = 0;
    }
    robCount = robCount + 1;

    // fill the reservation station
    stations[s].busy = true;
    stations[s].op = ins.op;
    stations[s].row = rowNumber;
    stations[s].robIndex = r;
    stations[s].imm = ins.imm;
    stations[s].Vj = 0;
    stations[s].Vk = 0;
    stations[s].Qj = -1;
    stations[s].Qk = -1;
    stations[s].started = false;
    stations[s].finished = false;
    stations[s].execEnd = -1;
    stations[s].result = 0;
    stations[s].taken = false;
    stations[s].target = 0;

    // read the source registers
    if (ins.op == OP_LOAD) {
        readOperand(ins.rB, stations[s].Vk, stations[s].Qk);  // K = base
    }
    if (ins.op == OP_STORE || ins.op == OP_BEQ) {
        readOperand(ins.rA, stations[s].Vj, stations[s].Qj);  // J = data / first register
        readOperand(ins.rB, stations[s].Vk, stations[s].Qk);  // K = base / second register
    }
    if (ins.op == OP_RET) {
        readOperand(1, stations[s].Vj, stations[s].Qj);       // J = R1 (return address)
    }
    if (ins.op == OP_ADD || ins.op == OP_SUB || ins.op == OP_NOR || ins.op == OP_MUL) {
        readOperand(ins.rB, stations[s].Vj, stations[s].Qj);  // J = rB
        readOperand(ins.rC, stations[s].Vk, stations[s].Qk);  // K = rC
    }

    // register renaming: the destination register now waits for this ROB entry
    int dest = rob[r].dest;
    if (dest > 0) {
        regStatus[dest] = r;
    }

    // which instruction comes next?
    if (ins.op == OP_CALL) {
        pc = pc + 1 + ins.imm;   // jump to the function
    } else if (ins.op == OP_RET) {
        waitingForRet = true;    // wait until RET knows the return address
    } else {
        pc = pc + 1;             // the next one (for BEQ we guess "not taken")
    }
}

// =====================================================================
//  2. COMMIT
// =====================================================================

void Simulator::commitStage() {
    if (robCount == 0) {
        return;  // the ROB is empty
    }

    int h = robHead;  // the oldest instruction

    // it must have written its result, in an earlier cycle
    if (rob[h].ready == false) {
        return;
    }
    if (rob[h].writeCycle == cycle) {
        return;
    }

    // a STORE writes memory now; this takes 2 cycles
    if (rob[h].op == OP_STORE) {
        if (rob[h].memoryDoneCycle == -1) {
            rob[h].memoryDoneCycle = cycle + config.storeMemCycles - 1;
        }
        if (cycle < rob[h].memoryDoneCycle) {
            return;  // still writing memory
        }
        memory[rob[h].address] = rob[h].value;
        usedAddresses.insert(rob[h].address);
    }

    // an instruction with a destination register writes the register file
    if (rob[h].op != OP_STORE && rob[h].dest > 0) {
        int d = rob[h].dest;
        regs[d] = rob[h].value;
        if (regStatus[d] == h) {
            regStatus[d] = -1;  // nobody newer will write it: the register file is up to date
        }
    }

    // a BEQ that was taken means our "not taken" guess was wrong
    bool wrongGuess = false;
    if (rob[h].op == OP_BEQ) {
        stats.branches = stats.branches + 1;
        if (rob[h].taken) {
            wrongGuess = true;
        }
    }
    int target = rob[h].target;

    // the instruction leaves the ROB
    rows[rob[h].row].commit = cycle;
    rob[h].busy = false;
    robHead = robHead + 1;
    if (robHead == config.robSize) {
        robHead = 0;
    }
    robCount = robCount - 1;
    stats.committed = stats.committed + 1;

    // wrong guess: throw away everything after the branch, go to the real target
    if (wrongGuess) {
        stats.mispredicts = stats.mispredicts + 1;
        flushEverything();
        pc = target;
    }
}

// throw away every instruction still in the ROB and the stations
void Simulator::flushEverything() {
    for (int i = 0; i < (int)rob.size(); i++) {
        if (rob[i].busy) {
            rows[rob[i].row].flushed = true;
            stats.flushed = stats.flushed + 1;
            rob[i].busy = false;
        }
    }
    for (int i = 0; i < (int)stations.size(); i++) {
        stations[i].busy = false;
    }
    for (int r = 0; r < NUM_REGS; r++) {
        regStatus[r] = -1;
    }
    robTail = robHead;
    robCount = 0;
    waitingForRet = false;
}

// =====================================================================
//  3. EXECUTE
// =====================================================================

// A LOAD must wait while an older STORE might write the same address
bool Simulator::loadCanStart(const ReservationStation& rs) {
    int loadAddress = to16(rs.Vk + rs.imm);

    int i = robHead;
    while (i != rs.robIndex) {   // every ROB entry older than this load
        if (rob[i].busy && rob[i].op == OP_STORE) {
            if (rob[i].addressKnown == false) {
                return false;    // we don't know where this store writes yet
            }
            if (rob[i].address == loadAddress) {
                return false;    // this store writes the same address
            }
        }
        i = i + 1;
        if (i == config.robSize) {
            i = 0;
        }
    }
    return true;
}

// do the actual operation (in the last cycle of execution)
void Simulator::computeResult(ReservationStation& rs) {
    int myPC = rows[rs.row].pc;

    if (rs.op == OP_LOAD) {
        rs.result = memory[to16(rs.Vk + rs.imm)];
    }
    if (rs.op == OP_STORE) {
        rs.result = to16(rs.Vk + rs.imm);  // the address
        rob[rs.robIndex].address = rs.result;
        rob[rs.robIndex].addressKnown = true;
    }
    if (rs.op == OP_BEQ) {
        rs.taken = (rs.Vj == rs.Vk);
        rs.target = to16(myPC + 1 + rs.imm);
    }
    if (rs.op == OP_CALL) {
        rs.result = to16(myPC + 1);        // the return address
    }
    if (rs.op == OP_RET) {
        rs.result = rs.Vj;                 // go back to the address in R1
    }
    if (rs.op == OP_ADD) {
        rs.result = to16(rs.Vj + rs.Vk);
    }
    if (rs.op == OP_SUB) {
        rs.result = to16(rs.Vj - rs.Vk);
    }
    if (rs.op == OP_NOR) {
        rs.result = to16(~(rs.Vj | rs.Vk));
    }
    if (rs.op == OP_MUL) {
        long product = (long)rs.Vj * (long)rs.Vk;  // long: big enough for any 16-bit x 16-bit
        rs.result = product % 65536;               // keep the low 16 bits
    }
}

void Simulator::executeStage() {
    for (int i = 0; i < (int)stations.size(); i++) {
        if (stations[i].busy == false) {
            continue;
        }

        // not started yet: can it start now?
        if (stations[i].started == false) {
            if (rows[stations[i].row].issue == cycle) {
                continue;  // it was issued this cycle: start next cycle
            }
            if (stations[i].Qk != -1) {
                continue;  // waiting for operand K
            }
            if (stations[i].Qj != -1 && stations[i].op != OP_STORE) {
                continue;  // waiting for operand J (a STORE can start without its data)
            }
            if (stations[i].op == OP_LOAD && loadCanStart(stations[i]) == false) {
                continue;  // an older store might write this address
            }

            // start
            stations[i].started = true;
            stations[i].execEnd = cycle + config.units[stations[i].unit].execCycles - 1;
            rows[stations[i].row].execStart = cycle;
            rows[stations[i].row].execEnd = stations[i].execEnd;
        }

        // last cycle of execution: compute the result
        if (stations[i].finished == false && stations[i].execEnd == cycle) {
            computeResult(stations[i]);
            stations[i].finished = true;
        }
    }
}

// =====================================================================
//  4. WRITE
// =====================================================================

void Simulator::writeResult(ReservationStation& rs) {
    int r = rs.robIndex;

    if (rs.op == OP_STORE) {
        rob[r].address = rs.result;
        rob[r].value = rs.Vj;         // the data to store
    } else if (rs.op == OP_BEQ) {
        rob[r].taken = rs.taken;
        rob[r].target = rs.target;
    } else if (rs.op == OP_RET) {
        pc = rs.result;               // now we know where to go back to
        waitingForRet = false;
    } else {
        // send the value on the CDB to every station waiting for it
        rob[r].value = rs.result;
        for (int i = 0; i < (int)stations.size(); i++) {
            if (stations[i].busy == false) {
                continue;
            }
            if (stations[i].Qj == r) {
                stations[i].Vj = rs.result;
                stations[i].Qj = -1;
            }
            if (stations[i].Qk == r) {
                stations[i].Vk = rs.result;
                stations[i].Qk = -1;
            }
        }
    }

    rob[r].ready = true;
    rob[r].writeCycle = cycle;
    rows[rs.row].write = cycle;
    rs.busy = false;  // the station is free again
}

void Simulator::writeStage() {
    int oldest = -1;  // the oldest station that wants the CDB

    for (int i = 0; i < (int)stations.size(); i++) {
        if (stations[i].busy == false || stations[i].finished == false) {
            continue;  // nothing to write
        }
        if (stations[i].execEnd == cycle) {
            continue;  // it just finished: write next cycle
        }

        if (stations[i].op == OP_STORE) {
            // a STORE writes once its data has arrived (it doesn't use the CDB)
            if (stations[i].Qj == -1) {
                writeResult(stations[i]);
            }
        } else if (stations[i].op == OP_BEQ || stations[i].op == OP_RET) {
            // BEQ and RET have no register result, so they don't use the CDB
            writeResult(stations[i]);
        } else {
            // the others need the CDB: remember the oldest one
            if (oldest == -1 || stations[i].row < stations[oldest].row) {
                oldest = i;
            }
        }
    }

    // there is only ONE CDB: only the oldest writes this cycle
    if (oldest != -1) {
        writeResult(stations[oldest]);
    }
}
