// isa.cpp - names, unit mapping and pretty-printing for instructions
#include "isa.h"

UnitType unitFor(Op op) {
    switch (op) {
        case Op::LOAD:  return UnitType::LOAD;
        case Op::STORE: return UnitType::STORE;
        case Op::BEQ:   return UnitType::BEQ;
        case Op::CALL:
        case Op::RET:   return UnitType::CALLRET;
        case Op::ADD:
        case Op::SUB:   return UnitType::ADDSUB;
        case Op::NOR:   return UnitType::NOR;
        case Op::MUL:   return UnitType::MUL;
    }
    return UnitType::ADDSUB;
}

const char* opName(Op op) {
    switch (op) {
        case Op::LOAD:  return "LOAD";
        case Op::STORE: return "STORE";
        case Op::BEQ:   return "BEQ";
        case Op::CALL:  return "CALL";
        case Op::RET:   return "RET";
        case Op::ADD:   return "ADD";
        case Op::SUB:   return "SUB";
        case Op::NOR:   return "NOR";
        case Op::MUL:   return "MUL";
    }
    return "?";
}

const char* unitName(UnitType t) {
    switch (t) {
        case UnitType::LOAD:    return "Load";
        case UnitType::STORE:   return "Store";
        case UnitType::BEQ:     return "Beq";
        case UnitType::CALLRET: return "CallRet";
        case UnitType::ADDSUB:  return "AddSub";
        case UnitType::NOR:     return "Nor";
        case UnitType::MUL:     return "Mul";
        default:                return "?";
    }
}

std::string Instr::toString() const {
    auto R = [](int r) { return "R" + std::to_string(r); };
    std::string s = opName(op);
    switch (op) {
        case Op::LOAD:
        case Op::STORE:
            s += " " + R(rA) + ", " + std::to_string(imm) + "(" + R(rB) + ")";
            break;
        case Op::BEQ:
            s += " " + R(rA) + ", " + R(rB) + ", " + std::to_string(imm);
            break;
        case Op::CALL:
            s += " " + std::to_string(imm);
            break;
        case Op::RET:
            break;
        default:
            s += " " + R(rA) + ", " + R(rB) + ", " + R(rC);
            break;
    }
    return s;
}
