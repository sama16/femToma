// isa.h - the femTomas instruction set
//
// A tiny 16-bit RISC machine (inspired by RiSC-16):
//   - 8 registers R0..R7, each 16 bits. R0 is always 0.
//   - memory is word addressable with 16-bit addresses (65536 words).
//   - 9 instructions: LOAD STORE BEQ CALL RET ADD SUB NOR MUL
#pragma once
#include <cstdint>
#include <string>

const int NUM_REGS = 8;

// The 9 instructions
enum Op {
    OP_LOAD,   // LOAD  rA, offset(rB)   rA = Mem[rB + offset]
    OP_STORE,  // STORE rA, offset(rB)   Mem[rB + offset] = rA
    OP_BEQ,    // BEQ   rA, rB, offset   if (rA == rB) PC = PC + 1 + offset
    OP_CALL,   // CALL  label            R1 = PC + 1, PC = label
    OP_RET,    // RET                    PC = R1
    OP_ADD,    // ADD   rA, rB, rC       rA = rB + rC
    OP_SUB,    // SUB   rA, rB, rC       rA = rB - rC
    OP_NOR,    // NOR   rA, rB, rC       rA = ~(rB | rC)
    OP_MUL     // MUL   rA, rB, rC       rA = low 16 bits of rB * rC
};

// The 7 kinds of functional units (each has its own reservation stations).
// NOTE: keep this order - the simulator visits stations in this order.
enum Unit {
    UNIT_LOAD,
    UNIT_STORE,
    UNIT_BEQ,
    UNIT_CALLRET,  // CALL and RET share one unit
    UNIT_ADDSUB,   // ADD and SUB share one unit
    UNIT_NOR,
    UNIT_MUL,
    NUM_UNITS
};

// One decoded instruction
struct Instruction {
    Op op = OP_ADD;
    int rA = 0;
    int rB = 0;
    int rC = 0;
    int imm = 0;   // the offset for LOAD / STORE / BEQ / CALL
    int line = 0;  // line number in the source file
};

Unit unitOf(Op op);              // which functional unit runs this instruction
std::string opName(Op op);       // "LOAD", "ADD", ...
std::string unitName(Unit unit); // "Load", "AddSub", ...
std::string toText(const Instruction& ins);  // e.g. "ADD R1, R2, R3"

// Does this instruction write a register? (LOAD, ADD, SUB, NOR, MUL, CALL)
// Returns the register number, or -1 if it writes no register.
int destRegister(const Instruction& ins);

// 16-bit helpers: all values wrap around at 16 bits, like real hardware.
inline uint16_t to16(int value) { return (uint16_t)(value & 0xFFFF); }
inline int16_t asSigned(uint16_t value) { return (int16_t)value; }
