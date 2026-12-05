# Work split - femTomas (deadline Tue Dec 8, 11:59 pm; demos Dec 9-10)

Every member logs their work in `Journals/<name>_journal.txt` as they go
(e.g. `Dec 6, 14:00: implemented config parser`). The doctor checks these.
Everyone must be able to explain ANY part of the code at the demo.

## Sama - Person A (group leader): simulator core + verification
Files: `Source Code/tomasulo.cpp/.h`, `main.cpp`, `parser.cpp`
- [ ] Read tomasulo.cpp end to end; be able to explain issue / execute / write / commit,
      the ROB, register status table, CDB arbitration, flush on misprediction,
      load/store disambiguation, the RET stall
- [ ] Hand-trace test1 (first ~8 instructions) on paper and check it matches the table
- [ ] Fix any bug found by B or C
- [ ] Write report section "Implementation description" (data structures + per-stage rules)
- [ ] Prepare the demo script (which tests to run, `--step` walkthrough)
- [ ] Build the final zip with the required structure and submit

## Person B: bonus #3 (variable hardware) + extra tests
Files: `Source Code/config.cpp`, `Test/`
- [ ] Implement `loadConfigFile()` in config.cpp (format documented at the top of the file,
      sample in `Test/sample.cfg`); validate values >= 1
- [ ] Test: run test2 with ROB=4, 2 vs 1 AddSub stations, MUL=6 vs 12; record cycles/IPC
- [ ] Add 2 more test programs: (a) one that fills the ROB, (b) store followed by a load
      to the same address and to a different address
- [ ] Write report section "Bonus features" + a small table comparing hardware configs
- [ ] Update readme.txt bonus list when done

## Person C: report + documentation
Files: `Report/`, `readme.txt`
- [ ] Report: user guide with a full step-by-step example using `--step` on test3,
      with terminal screenshots (RS / ROB / register status at a few cycles)
- [ ] Results of each test program (timing table + cycles, IPC, misprediction %)
- [ ] Discussion: why test2 has a high misprediction rate (always-not-taken on a
      backward loop branch), effect of MUL latency, structural stalls on RS
- [ ] Collect everyone's AI prompts into `Report/AI_usage_log.md` and write the
      "AI assistance" section (required by the brief - be specific)
- [ ] Fill "What works / known issues" in readme.txt
- [ ] Export the report to PDF

## Timeline
| When | Milestone |
|---|---|
| Sun Dec 6 night | Everyone has built and run `make test`; A done reading the core; B config parser working |
| Mon Dec 7 night | Extra tests + config comparison done; report draft complete |
| Tue Dec 8 evening | Final review, zip, submit before 11:59 pm |
