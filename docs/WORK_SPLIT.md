# Work split - femTomas (deadline Tue Dec 8, 11:59 pm; demos Dec 9-10)

Bonuses: #5 parser with labels + #1/#2 educational GUI (counts as two) = 3 bonuses.

Every member logs their work in `Journals/<name>_journal.txt` as they go
(e.g. `Dec 6, 14:00: tested the GUI step-back button`). Everyone must be able
to explain ANY part of the code at the demo.

## Sama - Person A (group leader): simulator core + GUI
Files: `Source Code/tomasulo.*`, `main.cpp`, `parser.cpp`, `gui/gui_main.cpp`
- [ ] Read tomasulo.cpp end to end; explain issue / execute / write / commit, ROB,
      register status table, CDB, flush on misprediction, load/store check, RET stall
- [ ] Read gui_main.cpp: how the buttons call step(), how each table is drawn
- [ ] Hand-trace the first 8 instructions of test1 and compare with the table
- [ ] Report section "Implementation description" + "Bonus features"
- [ ] Prepare the demo (GUI walkthrough of test2 and test3)
- [ ] Build the final zip with the required structure and submit

## Person B: testing + verification
Files: `Test/`, `gui/gui_main.cpp` (small improvements)
- [ ] Build on your own laptop with build.ps1 and test the GUI with all buttons
- [ ] Write 2 more test programs: (a) one that fills the 8-entry ROB,
      (b) a store followed by loads to the same and a different address
- [ ] Hand-check one of them cycle by cycle in the GUI and note any bug
- [ ] Add one small GUI feature of your own (ideas: memory "watch address" box,
      highlight the ROB head row, a "Save results to file" button)
- [ ] Report section "Results" for all test programs

## Person C: report + documentation
Files: `Report/`, `readme.txt`
- [ ] User guide: full step-by-step example in the GUI with screenshots
      (tip: `femtomas_gui.exe --cycle 18` opens test 2 already at cycle 18)
- [ ] Discussion: misprediction rate of the loop, MUL latency, structural stalls
- [ ] Collect everyone's AI prompts into `Report/AI_usage_log.md` and write the
      "AI assistance" section (required by the brief - be specific)
- [ ] Fill "What works / known issues" in readme.txt
- [ ] Export the report to PDF

## Timeline
| When | Milestone |
|---|---|
| Sun Dec 6 night | Everyone has built and run the GUI; A done reading the core |
| Mon Dec 7 night | Extra tests, results and report draft complete |
| Tue Dec 8 evening | Final review, zip, submit before 11:59 pm |
