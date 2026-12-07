# femTomas - Tomasulo Algorithm Simulator
CSCE 3301 Computer Architecture, Fall 2026 - Project 2
Team: Sama Almallak, Member 2, Member 3

## 1. Implementation overview  (Person A)
- Language: C++17, console application
- Modules: isa (instruction set), parser (two-pass assembler with labels),
  config (hardware organization), tomasulo (simulator core), main (CLI and output)
- Data structures: reservation stations, ROB (circular, 8 entries), register
  status table, register file, 64K-word memory
- Per-cycle stage order and timing rules (copy from readme.txt assumptions and explain)

## 2. Bonus features  (Person A)
- #5 Assembly parser with labels (two-pass assembler)
- #1 + #2 Educational desktop GUI (Dear ImGui + SDL2): load / step / run to end,
  live tables for reservation stations, ROB, register status, registers, memory

## 3. AI assistance  (Person C collects, everyone contributes)
See AI_usage_log.md. Describe which parts were AI-generated, the prompts used,
what the team changed, and how it was tested.

## 4. User guide  (Person C)
Step-by-step example with screenshots.

## 5. Results  (Person B)
### test1_arith_mem
### test2_loop
### test3_call_ret

## 6. Discussion  (Person C)

## 7. Experience (optional)
