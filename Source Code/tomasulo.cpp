// tomasulo.cpp - Tomasulo's algorithm with a reorder buffer
#include "tomasulo.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

Simulator::Simulator(const Program& prog, const HwConfig& cfg, const DataInit& data)
    : prog_(prog), cfg_(cfg), mem_(65536, 0) {
    for (auto& d : data) {
        mem_[d.first] = d.second;
        touched_.insert(d.first);
    }
    for (int r = 0; r < NUM_REGS; ++r) rat_[r] = -1;

    for (int t = 0; t < NUM_UNIT_TYPES; ++t) {
        for (int i = 0; i < cfg_.unit[t].numRS; ++i) {
            ReservationStation rs;
            rs.type = static_cast<UnitType>(t);
            rs.idInType = i + 1;
            rs_.push_back(rs);
        }
    }
    rob_.assign(cfg_.robSize, ROBEntry{});
    pc_ = prog_.start;
}

bool Simulator::inProgram(int pc) const {
    return pc >= prog_.start && pc < prog_.start + static_cast<int>(prog_.code.size());
}

// Operand roles: J/K are the two source operands of the reservation station.
//   LOAD  rA, off(rB) : K = rB (base)
//   STORE rA, off(rB) : J = rA (data, needed only before WRITE), K = rB (base)
//   BEQ   rA, rB      : J = rA, K = rB
//   RET               : J = R1
//   ALU   rA, rB, rC  : J = rB, K = rC
bool Simulator::needsJ(Op op) const {
    return op == Op::BEQ || op == Op::RET || op == Op::ADD || op == Op::SUB || op == Op::NOR ||
           op == Op::MUL;  // STORE data is not needed to *start* execution
}
bool Simulator::needsK(Op op) const {
    return op == Op::LOAD || op == Op::STORE || op == Op::BEQ || op == Op::ADD || op == Op::SUB ||
           op == Op::NOR || op == Op::MUL;
}

bool Simulator::step() {
    if (done_) return true;
    ++cyc_;
    noIssueThisCycle_ = false;

    commitStage();
    writeStage();
    executeStage();
    issueStage();

    if (robCount_ == 0 && !storeCommitting_ && !retStall_ && !inProgram(pc_)) {
        done_ = true;
        stats_.cycles = cyc_;
    } else if (cyc_ >= cfg_.maxCycles) {
        done_ = true;
        hitLimit_ = true;
        stats_.cycles = cyc_;
    }
    return done_;
}

void Simulator::run() {
    while (!step()) {
    }
}

// ---------------------------------------------------------------- COMMIT
void Simulator::retireHead() {
    ROBEntry& e = rob_[head_];
    e.busy = false;
    e.freeAt = cyc_ + 1;
    head_ = (head_ + 1) % cfg_.robSize;
    --robCount_;
    ++stats_.committed;
}

void Simulator::commitStage() {
    // A STORE writes memory during commit; it occupies the commit stage
    // for storeMemCycles cycles.
    if (storeCommitting_) {
        if (cyc_ < storeCommitEnd_) return;
        ROBEntry& e = rob_[head_];
        mem_[e.addr] = e.value;
        touched_.insert(e.addr);
        hist_[e.dyn].commit = cyc_;
        storeCommitting_ = false;
        retireHead();
        return;
    }

    if (robCount_ == 0) return;
    ROBEntry& e = rob_[head_];
    if (!e.ready || e.writeCycle >= cyc_) return;  // commit at least 1 cycle after write

    DynInstr& d = hist_[e.dyn];
    switch (e.op) {
        case Op::STORE:
            storeCommitting_ = true;
            storeCommitEnd_ = cyc_ + cfg_.storeMemCycles - 1;
            if (storeCommitEnd_ <= cyc_) commitStage();  // 1-cycle store: finish now
            return;

        case Op::BEQ: {
            ++stats_.branches;
            d.commit = cyc_;
            bool mispredicted = e.taken;  // predictor: always not taken
            uint16_t target = e.target;
            retireHead();
            if (mispredicted) {
                ++stats_.mispredicts;
                flushAll();
                pc_ = target;
                noIssueThisCycle_ = true;  // correct path issues from next cycle
            }
            return;
        }

        default:
            if (e.dest > 0) {  // writes to R0 are discarded
                regs_[e.dest] = e.value;
                if (rat_[e.dest] == head_) rat_[e.dest] = -1;
            }
            d.commit = cyc_;
            retireHead();
            return;
    }
}

// Squash every instruction younger than the committing branch.
// The branch was the ROB head and already retired, so *everything*
// remaining in the ROB/RS is on the wrong path.
void Simulator::flushAll() {
    for (auto& e : rob_) {
        if (!e.busy) continue;
        hist_[e.dyn].flushed = true;
        ++stats_.flushed;
        e.busy = false;
        e.freeAt = cyc_ + 1;
    }
    for (auto& rs : rs_) {
        if (!rs.busy) continue;
        rs.busy = false;
        rs.freeAt = cyc_ + 1;
    }
    tail_ = head_;
    robCount_ = 0;
    for (int r = 0; r < NUM_REGS; ++r) rat_[r] = -1;
    retStall_ = false;
}

// ---------------------------------------------------------------- WRITE
void Simulator::doWrite(ReservationStation& rs) {
    ROBEntry& e = rob_[rs.rob];
    hist_[rs.dyn].write = cyc_;

    switch (rs.op) {
        case Op::STORE:
            e.addr = rs.result;
            e.value = rs.Vj;
            break;
        case Op::BEQ:
            e.taken = rs.taken;
            e.target = rs.target;
            break;
        case Op::RET:
            // Target now known: issue resumes at it next cycle.
            pc_ = rs.result;
            retStall_ = false;
            noIssueThisCycle_ = true;
            break;
        default: {  // LOAD, CALL, ADD, SUB, NOR, MUL broadcast on the CDB
            e.value = rs.result;
            for (auto& other : rs_) {
                if (!other.busy) continue;
                if (other.Qj == rs.rob) { other.Vj = rs.result; other.Qj = -1; other.readyJ = cyc_ + 1; }
                if (other.Qk == rs.rob) { other.Vk = rs.result; other.Qk = -1; other.readyK = cyc_ + 1; }
            }
            break;
        }
    }
    e.ready = true;
    e.writeCycle = cyc_;
    rs.busy = false;
    rs.freeAt = cyc_ + 1;
}

void Simulator::writeStage() {
    std::vector<ReservationStation*> cdb;
    for (auto& rs : rs_) {
        if (!rs.busy || !rs.finished || rs.execEnd >= cyc_) continue;
        switch (rs.op) {
            case Op::STORE:
                // Needs its data operand before it can be marked ready in the ROB.
                if (rs.Qj == -1 && rs.readyJ <= cyc_) doWrite(rs);
                break;
            case Op::BEQ:
            case Op::RET:
                doWrite(rs);  // no register result -> does not use the CDB
                break;
            default:
                cdb.push_back(&rs);
        }
    }
    // CDB arbitration: oldest instruction first
    std::sort(cdb.begin(), cdb.end(),
              [](const ReservationStation* a, const ReservationStation* b) { return a->dyn < b->dyn; });
    for (int i = 0; i < static_cast<int>(cdb.size()) && i < cfg_.cdbCount; ++i) doWrite(*cdb[i]);
}

// ---------------------------------------------------------------- EXECUTE
// Conservative memory disambiguation: a load may start only if every older
// store already knows its address and none of them matches the load address.
bool Simulator::loadMayStart(const ReservationStation& rs) const {
    uint16_t addr = u16(rs.Vk + rs.imm);
    for (int i = head_; i != rs.rob; i = (i + 1) % cfg_.robSize) {
        const ROBEntry& e = rob_[i];
        if (!e.busy || e.op != Op::STORE) continue;
        if (!e.addrKnown || e.addr == addr) return false;
    }
    return true;
}

void Simulator::compute(ReservationStation& rs) {
    const DynInstr& d = hist_[rs.dyn];
    switch (rs.op) {
        case Op::LOAD:
            rs.result = mem_[u16(rs.Vk + rs.imm)];
            break;
        case Op::STORE:
            rs.result = u16(rs.Vk + rs.imm);
            rob_[rs.rob].addr = rs.result;
            rob_[rs.rob].addrKnown = true;
            break;
        case Op::BEQ:
            rs.taken = (rs.Vj == rs.Vk);
            rs.target = u16(d.pc + 1 + rs.imm);
            break;
        case Op::CALL:
            rs.result = u16(d.pc + 1);  // return address -> R1
            break;
        case Op::RET:
            rs.result = rs.Vj;  // target = R1
            break;
        case Op::ADD: rs.result = u16(rs.Vj + rs.Vk); break;
        case Op::SUB: rs.result = u16(rs.Vj - rs.Vk); break;
        case Op::NOR: rs.result = u16(~(rs.Vj | rs.Vk)); break;
        case Op::MUL:
            rs.result = u16(static_cast<int>((static_cast<uint32_t>(rs.Vj) * rs.Vk) & 0xFFFF));
            break;
    }
}

void Simulator::executeStage() {
    for (auto& rs : rs_) {
        if (!rs.busy) continue;
        DynInstr& d = hist_[rs.dyn];

        if (!rs.started) {
            if (cyc_ <= d.issue) continue;
            if (needsJ(rs.op) && (rs.Qj != -1 || rs.readyJ > cyc_)) continue;
            if (needsK(rs.op) && (rs.Qk != -1 || rs.readyK > cyc_)) continue;
            if (rs.op == Op::LOAD && !loadMayStart(rs)) continue;
            rs.started = true;
            rs.execEnd = cyc_ + cfg_.unit[(int)rs.type].execCycles - 1;
            d.execStart = cyc_;
            d.execEnd = rs.execEnd;
        }
        if (!rs.finished && rs.execEnd == cyc_) {
            compute(rs);
            rs.finished = true;
        }
    }
}

// ---------------------------------------------------------------- ISSUE
void Simulator::readOperand(int r, uint16_t& V, int& Q, long& ready) const {
    ready = cyc_ + 1;
    Q = -1;
    if (r == 0) { V = 0; return; }
    int tag = rat_[r];
    if (tag < 0) { V = regs_[r]; return; }
    if (rob_[tag].ready) { V = rob_[tag].value; return; }
    Q = tag;
}

void Simulator::issueStage() {
    if (noIssueThisCycle_ || retStall_ || !inProgram(pc_)) return;

    // Structural hazards: need a free ROB entry and a free reservation station
    if (robCount_ >= cfg_.robSize) return;
    if (rob_[tail_].busy || rob_[tail_].freeAt > cyc_) return;

    const int idx = pc_ - prog_.start;
    const Instr& in = prog_.code[idx];
    const UnitType ut = unitFor(in.op);

    ReservationStation* rs = nullptr;
    for (auto& r : rs_)
        if (r.type == ut && !r.busy && r.freeAt <= cyc_) { rs = &r; break; }
    if (!rs) return;

    // Record the dynamic instruction
    DynInstr d;
    d.staticIdx = idx;
    d.pc = static_cast<uint16_t>(pc_);
    d.issue = cyc_;
    hist_.push_back(d);
    const int dyn = static_cast<int>(hist_.size()) - 1;

    // Allocate the ROB entry
    const int tag = tail_;
    ROBEntry& e = rob_[tag];
    e = ROBEntry{};
    e.busy = true;
    e.dyn = dyn;
    e.op = in.op;
    if (in.op == Op::LOAD || in.op == Op::ADD || in.op == Op::SUB || in.op == Op::NOR || in.op == Op::MUL)
        e.dest = in.rA;
    else if (in.op == Op::CALL)
        e.dest = 1;
    tail_ = (tail_ + 1) % cfg_.robSize;
    ++robCount_;

    // Fill the reservation station
    UnitType keepType = rs->type;
    int keepId = rs->idInType;
    *rs = ReservationStation{};
    rs->type = keepType;
    rs->idInType = keepId;
    rs->busy = true;
    rs->dyn = dyn;
    rs->rob = tag;
    rs->op = in.op;
    rs->imm = in.imm;

    switch (in.op) {
        case Op::LOAD:  readOperand(in.rB, rs->Vk, rs->Qk, rs->readyK); break;
        case Op::STORE: readOperand(in.rA, rs->Vj, rs->Qj, rs->readyJ);
                        readOperand(in.rB, rs->Vk, rs->Qk, rs->readyK); break;
        case Op::BEQ:   readOperand(in.rA, rs->Vj, rs->Qj, rs->readyJ);
                        readOperand(in.rB, rs->Vk, rs->Qk, rs->readyK); break;
        case Op::CALL:  break;
        case Op::RET:   readOperand(1, rs->Vj, rs->Qj, rs->readyJ); break;
        default:        readOperand(in.rB, rs->Vj, rs->Qj, rs->readyJ);
                        readOperand(in.rC, rs->Vk, rs->Qk, rs->readyK); break;
    }

    // Rename the destination AFTER reading sources (handles ADD R1, R1, R1)
    if (e.dest > 0) rat_[e.dest] = tag;

    // Next PC
    switch (in.op) {
        case Op::BEQ:  pc_ = pc_ + 1; break;              // predict not taken
        case Op::CALL: pc_ = pc_ + 1 + in.imm; break;     // target known at decode
        case Op::RET:  retStall_ = true; break;           // wait for R1
        default:       pc_ = pc_ + 1; break;
    }
}

// ---------------------------------------------------------------- DEBUG VIEW
void Simulator::printState(std::ostream& os) const {
    auto tagName = [](int t) { return t < 0 ? std::string("-") : "ROB" + std::to_string(t); };

    os << "==================== Cycle " << cyc_ << " ====================\n";
    os << "Reservation stations:\n";
    os << "  " << std::left << std::setw(10) << "Name" << std::setw(6) << "Busy" << std::setw(7) << "Op"
       << std::setw(8) << "Vj" << std::setw(8) << "Vk" << std::setw(7) << "Qj" << std::setw(7) << "Qk"
       << std::setw(6) << "A" << std::setw(7) << "Dest" << "State\n";
    for (const auto& rs : rs_) {
        std::string name = std::string(unitName(rs.type)) + std::to_string(rs.idInType);
        os << "  " << std::left << std::setw(10) << name;
        if (!rs.busy) { os << "no\n"; continue; }
        std::string st = !rs.started ? "waiting" : (rs.finished ? "done" : "executing");
        os << std::setw(6) << "yes" << std::setw(7) << opName(rs.op)
           << std::setw(8) << (rs.Qj < 0 ? std::to_string(rs.Vj) : "") << std::setw(8)
           << (rs.Qk < 0 ? std::to_string(rs.Vk) : "") << std::setw(7) << tagName(rs.Qj)
           << std::setw(7) << tagName(rs.Qk) << std::setw(6) << rs.imm << std::setw(7)
           << tagName(rs.rob) << st << "\n";
    }

    os << "Reorder buffer (head=" << head_ << ", tail=" << tail_ << ", count=" << robCount_ << "):\n";
    for (int i = 0; i < cfg_.robSize; ++i) {
        const ROBEntry& e = rob_[i];
        os << "  ROB" << i << (i == head_ && robCount_ ? " <head " : "       ");
        if (!e.busy) { os << "empty\n"; continue; }
        os << std::left << std::setw(22) << prog_.source[hist_[e.dyn].staticIdx]
           << " dest=" << std::setw(3) << (e.dest < 0 ? "-" : "R" + std::to_string(e.dest))
           << " ready=" << (e.ready ? "yes" : "no ");
        if (e.ready) os << " value=" << e.value;
        if (e.op == Op::STORE && e.addrKnown) os << " addr=" << e.addr;
        if (e.op == Op::BEQ && e.ready) os << (e.taken ? " TAKEN" : " not-taken");
        os << "\n";
    }

    os << "Register status: ";
    for (int r = 1; r < NUM_REGS; ++r) os << "R" << r << "=" << tagName(rat_[r]) << " ";
    os << "\nRegisters:       ";
    for (int r = 0; r < NUM_REGS; ++r) os << "R" << r << "=" << s16(regs_[r]) << " ";
    os << "\nNext PC to issue: ";
    if (retStall_) os << "(waiting for RET target)";
    else os << pc_;
    os << "\n\n";
}
