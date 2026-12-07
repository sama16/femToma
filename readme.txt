femTomas - Tomasulo Algorithm Simulator
CSCE 3301 Computer Architecture - Fall 2026 - Project 2

Team
----
  Sama Almallak    ID: ________   (group leader)
  Member 2         ID: ________
  Member 3         ID: ________

Build and run
-------------
  Windows (PowerShell, needs g++ e.g. WinLibs):
    cd "Source Code"
    powershell -ExecutionPolicy Bypass -File .\build.ps1
    .\femtomas_gui.exe                                   # GUI version
    .\femtomas.exe ..\Test\test2_loop.asm --data ..\Test\test2_loop.dat   # console

  Linux / macOS:
    cd "Source Code"
    make          # console version
    make gui      # GUI version (needs SDL2 installed)
    make test     # runs the three test programs

  Console options:
    --start N        starting address of the program (default 0)
    --data FILE      initial memory: one "address value" per line
    --trace          print RS / ROB / register status / registers every cycle
    --step           same as --trace, waits for Enter after each cycle
    --config FILE    hardware organization (bonus #3), e.g. ..\Test\sample.cfg
    --max-cycles N   safety limit (default 100000)
  Use "-" as the program name to type/paste the program on standard input.

  GUI (desktop app): type a program and its data (or click Test 1/2/3),
  press "Load", then "Step" one cycle at a time or "Run". The buttons
  Timing / Stations / ROB / Registers / Memory / Results choose the table shown.
  It shows the timing table, all reservation stations, the ROB, the register
  file with the register status table, memory, and the performance numbers.

Bonus features
--------------
  #1 + #2  Educational desktop GUI (Dear ImGui + SDL2): step cycle by
           cycle while watching every reservation station, the ROB, the
           register status table, the register file and memory     - done
  #5       Assembly parser with labels for branch targets and CALL - done
  #3       Variable hardware organization: --config FILE sets the number of
           reservation stations and execution cycles of each unit, the ROB
           size and the store memory-write cycles (see Test/sample.cfg) - done

Third-party libraries (GUI only, not part of the simulator logic)
-----------------------------------------------------------------
  Dear ImGui 1.91.5 (MIT license)  - Source Code/gui/imgui/
  SDL2 2.30.10 (zlib license)      - downloaded by build.ps1

Assumptions (release notes)
---------------------------
  1. Speculative Tomasulo with an 8-entry ROB; branches predicted NOT TAKEN.
     A mispredicted BEQ is detected when it COMMITS: all younger instructions
     are squashed and the correct path issues from the next cycle.
  2. Timing rules:
       - execution starts at least 1 cycle after issue, and at least 1 cycle
         after the cycle in which its last operand was written on the CDB;
       - WRITE is at least 1 cycle after execution ends; COMMIT at least
         1 cycle after WRITE; one commit per cycle;
       - reservation stations / ROB entries freed in cycle c are reusable in c+1.
  3. One CDB: one register result written per cycle, oldest instruction first.
     STORE, BEQ and RET produce no register value, so they do not use the CDB.
  4. LOAD executes 4 cycles (2 address + 2 memory read).
     STORE executes 2 cycles (address); it writes memory during COMMIT, which
     takes 2 cycles. The commit cycle shown for a store is the last of these.
     A STORE needs only its base register to start; its data must arrive
     before its WRITE stage.
  5. Memory disambiguation (conservative): a LOAD starts only when every older
     STORE in the ROB has a computed address and none matches the load address.
  6. CALL: its target is a constant, so issue continues at the target in the
     next cycle; R1 receives PC+1 through the normal ROB path.
     RET: issue stalls until RET's write stage (target = R1 known), then
     resumes at the target in the next cycle.
  7. The program ends when the next PC is outside the program and the ROB is
     empty. Total cycles = cycle of the last commit (first issue = cycle 1).
  8. Writes to R0 are discarded. BEQ/CALL offsets are 7-bit signed,
     LOAD/STORE offsets 5-bit signed (checked by the parser).
  9. Misprediction % = mispredicted committed BEQs / committed BEQs.

What works / known issues
-------------------------
  (fill in before submission)
