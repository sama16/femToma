// isa.h - femTomas instruction set (RiSC-16 inspired, 16-bit words, R0..R7)
#pragma once
#include <cstdint>
#include <string>

enum class Op { LOAD, STORE, BEQ, CALL, RET, ADD, SUB, NOR, MUL };

// Functional-unit classes. Each class has its own pool of reservation
// stations, and every reservation station owns a dedicated functional unit.
enum class UnitType { LOAD = 0, STORE, BEQ, CALLRET, ADDSUB, NOR, MUL, COUNT };

constexpr int NUM_UNIT_TYPES = static_cast<int>(UnitType::COUNT);
constexpr int NUM_REGS = 8;

struct Instr {
    Op op = Op::ADD;
    int rA = 0, rB = 0, rC = 0;  // register numbers (meaning depends on op)
    int imm = 0;                 // offset (LOAD/STORE/BEQ/CALL), already sign-correct
    int line = 0;                // source line, for error messages

    std::string toString() const;
};

UnitType unitFor(Op op);
const char* opName(Op op);
const char* unitName(UnitType t);

// Sign-extended 16-bit arithmetic helpers
inline uint16_t u16(int v) { return static_cast<uint16_t>(v & 0xFFFF); }
inline int16_t s16(uint16_t v) { return static_cast<int16_t>(v); }
