// isa.cpp - small helper functions about instructions
#include "isa.h"

Unit unitOf(Op op) {
    switch (op) {
        case OP_LOAD:  return UNIT_LOAD;
        case OP_STORE: return UNIT_STORE;
        case OP_BEQ:   return UNIT_BEQ;
        case OP_CALL:  return UNIT_CALLRET;
        case OP_RET:   return UNIT_CALLRET;
        case OP_ADD:   return UNIT_ADDSUB;
        case OP_SUB:   return UNIT_ADDSUB;
        case OP_NOR:   return UNIT_NOR;
        case OP_MUL:   return UNIT_MUL;
    }
    return UNIT_ADDSUB;
}

std::string opName(Op op) {
    switch (op) {
        case OP_LOAD:  return "LOAD";
        case OP_STORE: return "STORE";
        case OP_BEQ:   return "BEQ";
        case OP_CALL:  return "CALL";
        case OP_RET:   return "RET";
        case OP_ADD:   return "ADD";
        case OP_SUB:   return "SUB";
        case OP_NOR:   return "NOR";
        case OP_MUL:   return "MUL";
    }
    return "?";
}

std::string unitName(Unit unit) {
    switch (unit) {
        case UNIT_LOAD:    return "Load";
        case UNIT_STORE:   return "Store";
        case UNIT_BEQ:     return "Beq";
        case UNIT_CALLRET: return "CallRet";
        case UNIT_ADDSUB:  return "AddSub";
        case UNIT_NOR:     return "Nor";
        case UNIT_MUL:     return "Mul";
        default:           return "?";
    }
}

static std::string reg(int r) { return "R" + std::to_string(r); }

std::string toText(const Instruction& ins) {
    std::string s = opName(ins.op);
    if (ins.op == OP_LOAD || ins.op == OP_STORE)
        s += " " + reg(ins.rA) + ", " + std::to_string(ins.imm) + "(" + reg(ins.rB) + ")";
    else if (ins.op == OP_BEQ)
        s += " " + reg(ins.rA) + ", " + reg(ins.rB) + ", " + std::to_string(ins.imm);
    else if (ins.op == OP_CALL)
        s += " " + std::to_string(ins.imm);
    else if (ins.op != OP_RET)
        s += " " + reg(ins.rA) + ", " + reg(ins.rB) + ", " + reg(ins.rC);
    return s;
}

int destRegister(const Instruction& ins) {
    switch (ins.op) {
        case OP_LOAD:
        case OP_ADD:
        case OP_SUB:
        case OP_NOR:
        case OP_MUL:  return ins.rA;
        case OP_CALL: return 1;  // CALL saves the return address in R1
        default:      return -1; // STORE, BEQ, RET write no register
    }
}
