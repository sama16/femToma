# AI usage log

The brief requires documenting every use of AI: tool, exact prompt, what it produced,
and what we changed/tested. Add an entry every time anyone uses AI.

## Entry 1 - Sama, Dec 5 2026
- Tool: Claude (Anthropic), chat with code execution
- Prompt: "for my project here explain briefly and start implementing it like create a
  github repo and do the files for me also distribute the work between me and my team
  we are 3 members" (with the project description PDF attached)
- Produced: initial repository structure; first version of the C++ simulator
  (isa, parser with labels, Tomasulo + ROB core, CLI, --trace/--step); three test
  programs; readme assumptions; this work split.
- Our review/testing: (fill in - what you checked by hand, bugs you found, what you changed)

## Entry 2 - Sama, Dec 6 2026
- Tool: Claude (Anthropic)
- Prompt: "as we are 3 one the bounces are required so i need to implemment 3 ... Dear ImGui +
  SDL2 ... can you do that also i want the code itself to be very simple and student friendly
  can you change the code but without affecting the functionality of the code as well"
- Produced: simplified rewrite of isa/parser/tomasulo/main (plain enums and structs,
  public simulator state, comments on every rule); the GUI in gui/gui_main.cpp;
  build.ps1 for Windows.
- How it was checked: the simplified version was compared with the original on the
  3 test programs and 300 randomly generated programs (full per-cycle trace output):
  identical output in every case. GUI screenshots checked against the console table.
- Our review/testing: (fill in)

## Entry 3 - Sama, Dec 7 2026
- Tool: Claude (Anthropic)
- Prompt: asked for bonus #3 (variable hardware organization) to be implemented.
- Produced: loadConfigFile() in Source Code/config.cpp, which reads a file such as
  Test/sample.cfg (ROB size; stations and cycles per unit; store memory cycles).
- How it was checked: with Test/sample.cfg (the default values) all 3 tests give exactly the
  same output as without --config; changing MUL to 6 cycles makes test 1 finish in 28 cycles
  instead of 34; invalid files give an error with the line number.
- Our review/testing: (fill in)
