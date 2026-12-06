// gui_main.cpp - femTomas educational GUI (Dear ImGui + SDL2)
//
// The GUI does NOT simulate anything itself. It only:
//   1. parses the program / data the user typed (parser.cpp)
//   2. calls sim.step() when the user presses "Step"   (tomasulo.cpp)
//   3. draws the public state of the Simulator as tables
//
// Window layout:
//   +------------------+-------------------------------------------+
//   |  toolbar         |  Instruction timing table                 |
//   |  program editor  +---------------------+---------------------+
//   |  data editor     | Reservation stations| Reorder buffer      |
//   |                  +---------------------+---------------------+
//   |                  | Registers | Memory  | Statistics          |
//   +------------------+-------------------------------------------+
#include "../config.h"
#include "../parser.h"
#include "../tomasulo.h"

#include "imgui/imgui.h"
#include "imgui/imgui_impl_sdl2.h"
#include "imgui/imgui_impl_sdlrenderer2.h"
#include "imgui/imgui_stdlib.h"

#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

// Colours used to highlight things
const ImVec4 GREY   = ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
const ImVec4 RED    = ImVec4(1.00f, 0.40f, 0.40f, 1.0f);
const ImVec4 GREEN  = ImVec4(0.40f, 0.90f, 0.40f, 1.0f);
const ImVec4 YELLOW = ImVec4(1.00f, 0.85f, 0.30f, 1.0f);
const ImU32 THIS_CYCLE_BG = IM_COL32(110, 90, 20, 200);  // cell = event in the current cycle

// =====================================================================
//  Everything the GUI remembers
// =====================================================================
struct App {
    // What the user typed
    std::string programText;
    std::string dataText;
    int startAddress = 0;
    std::string asmPath = "../Test/test2_loop.asm";
    std::string datPath = "../Test/test2_loop.dat";

    // The loaded program and the simulator
    Program program;
    std::vector<DataItem> data;
    HwConfig config;
    std::unique_ptr<Simulator> sim;  // empty until "Load / Reset" succeeds

    std::string message;    // last error / info message
    bool messageIsError = false;

    bool autoPlay = false;  // step automatically
    float cyclesPerSecond = 2.0f;
    unsigned lastAutoStep = 0;
};

// =====================================================================
//  Actions (what the buttons do)
// =====================================================================

static bool readFile(const std::string& path, std::string& text) {
    std::ifstream file(path);
    if (!file) return false;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    text = buffer.str();
    return true;
}

static void setMessage(App& app, const std::string& text, bool isError) {
    app.message = text;
    app.messageIsError = isError;
}

// Parse the editors and create a fresh simulator at cycle 0
static void loadAndReset(App& app) {
    std::string error;
    Program program;
    std::vector<DataItem> data;

    if (!parseProgram(app.programText, app.startAddress, program, error)) {
        setMessage(app, "Assembly error: " + error, true);
        app.sim.reset();
        return;
    }
    if (!parseData(app.dataText, data, error)) {
        setMessage(app, "Data error: " + error, true);
        app.sim.reset();
        return;
    }
    app.program = program;
    app.data = data;
    app.sim.reset(new Simulator(app.program, app.config, app.data));
    app.autoPlay = false;
    setMessage(app, "Loaded " + std::to_string(program.code.size()) + " instructions. Press Step.", false);
}

static void stepForward(App& app) {
    if (app.sim && !app.sim->done) app.sim->step();
}

// Going back one cycle = start again and run up to (current cycle - 1).
// Simple and always correct, because the simulation is deterministic.
static void stepBack(App& app) {
    if (!app.sim || app.sim->cycle == 0) return;
    long target = app.sim->cycle - 1;
    app.sim.reset(new Simulator(app.program, app.config, app.data));
    while (app.sim->cycle < target && !app.sim->done) app.sim->step();
}

static void runToEnd(App& app) {
    if (app.sim) app.sim->run();
    app.autoPlay = false;
}

static void openFiles(App& app) {
    std::string text;
    if (!readFile(app.asmPath, text)) {
        setMessage(app, "Cannot open " + app.asmPath, true);
        return;
    }
    app.programText = text;
    app.dataText = "";
    if (!app.datPath.empty()) {
        if (!readFile(app.datPath, text)) {
            setMessage(app, "Cannot open " + app.datPath, true);
            return;
        }
        app.dataText = text;
    }
    loadAndReset(app);
}

static void openExample(App& app, const std::string& name) {
    app.asmPath = "../Test/" + name + ".asm";
    app.datPath = "../Test/" + name + ".dat";
    openFiles(app);
}

// =====================================================================
//  Small drawing helpers
// =====================================================================

static std::string cycleText(long c) { return c < 0 ? "" : std::to_string(c); }
static std::string robText(int index) { return index < 0 ? "-" : "ROB" + std::to_string(index); }

// One table cell holding a cycle number; highlighted if it is the current cycle
static void cycleCell(long value, long currentCycle) {
    ImGui::TextUnformatted(cycleText(value).c_str());
    if (value >= 0 && value == currentCycle) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, THIS_CYCLE_BG);
}

static void cellText(const std::string& s) { ImGui::TextUnformatted(s.c_str()); }

static const ImGuiTableFlags TABLE_FLAGS = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

// =====================================================================
//  Panels
// =====================================================================

static void drawLeftPanel(App& app) {
    ImGui::SeparatorText("Controls");
    if (ImGui::Button("Load / Reset")) loadAndReset(app);
    ImGui::SameLine();
    ImGui::BeginDisabled(!app.sim);
    if (ImGui::Button("< Back")) stepBack(app);
    ImGui::SameLine();
    if (ImGui::Button("Step >")) stepForward(app);
    ImGui::SameLine();
    if (ImGui::Button("Run to end")) runToEnd(app);
    ImGui::Checkbox("Auto-play", &app.autoPlay);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140);
    ImGui::SliderFloat("cycles/s", &app.cyclesPerSecond, 0.5f, 20.0f, "%.1f");
    ImGui::EndDisabled();

    if (app.sim) {
        ImGui::Text("Cycle: %ld", app.sim->cycle);
        ImGui::SameLine();
        if (app.sim->done)
            ImGui::TextColored(GREEN, app.sim->hitCycleLimit ? "  (stopped: cycle limit)" : "  FINISHED");
        else if (app.sim->waitingForRet)
            ImGui::TextColored(YELLOW, "  issue waits for RET");
        else
            ImGui::Text("  next PC to issue: %d", app.sim->pc);
    }
    if (!app.message.empty()) ImGui::TextWrapped("%s", app.message.c_str());
    if (app.messageIsError && !app.message.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(RED, "(!)");
    }

    ImGui::SeparatorText("Examples / files");
    if (ImGui::Button("Test 1")) openExample(app, "test1_arith_mem");
    ImGui::SameLine();
    if (ImGui::Button("Test 2 (loop)")) openExample(app, "test2_loop");
    ImGui::SameLine();
    if (ImGui::Button("Test 3 (call)")) openExample(app, "test3_call_ret");
    ImGui::InputText(".asm", &app.asmPath);
    ImGui::InputText(".dat", &app.datPath);
    if (ImGui::Button("Open files")) openFiles(app);

    ImGui::SeparatorText("Program (assembly)");
    ImGui::SetNextItemWidth(120);
    ImGui::InputInt("start address", &app.startAddress);
    if (app.startAddress < 0) app.startAddress = 0;
    if (app.startAddress > 65535) app.startAddress = 65535;
    float h = ImGui::GetContentRegionAvail().y;
    ImGui::InputTextMultiline("##program", &app.programText, ImVec2(-1, h * 0.62f),
                              ImGuiInputTextFlags_AllowTabInput);

    ImGui::SeparatorText("Data (address value)");
    ImGui::InputTextMultiline("##data", &app.dataText, ImVec2(-1, -1));
}

static void drawTimingTable(const Simulator& sim) {
    ImGui::SeparatorText("Instruction timing  (yellow = happened this cycle, grey = flushed)");
    if (!ImGui::BeginTable("timing", 8, TABLE_FLAGS, ImGui::GetContentRegionAvail())) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30);
    ImGui::TableSetupColumn("PC", ImGuiTableColumnFlags_WidthFixed, 40);
    ImGui::TableSetupColumn("Instruction", ImGuiTableColumnFlags_WidthStretch, 3.0f);
    ImGui::TableSetupColumn("Issue");
    ImGui::TableSetupColumn("Exec start");
    ImGui::TableSetupColumn("Exec end");
    ImGui::TableSetupColumn("Write");
    ImGui::TableSetupColumn("Commit");
    ImGui::TableHeadersRow();

    for (size_t i = 0; i < sim.rows.size(); i++) {
        const TimingRow& r = sim.rows[i];
        ImGui::TableNextRow();
        if (r.flushed) ImGui::PushStyleColor(ImGuiCol_Text, GREY);

        ImGui::TableSetColumnIndex(0); ImGui::Text("%d", (int)i + 1);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%d", r.pc);
        ImGui::TableSetColumnIndex(2); cellText(sim.program.source[r.index]);
        ImGui::TableSetColumnIndex(3); cycleCell(r.issue, sim.cycle);
        ImGui::TableSetColumnIndex(4); cycleCell(r.execStart, sim.cycle);
        ImGui::TableSetColumnIndex(5); cycleCell(r.execEnd, sim.cycle);
        ImGui::TableSetColumnIndex(6); cycleCell(r.write, sim.cycle);
        ImGui::TableSetColumnIndex(7);
        if (r.flushed) cellText("flushed");
        else cycleCell(r.commit, sim.cycle);

        if (r.flushed) ImGui::PopStyleColor();
    }
    if (sim.cycle > 0 && !sim.done) ImGui::SetScrollHereY(1.0f);  // follow the newest row
    ImGui::EndTable();
}

static void drawStations(const Simulator& sim) {
    ImGui::SeparatorText("Reservation stations");
    if (!ImGui::BeginTable("rs", 10, TABLE_FLAGS, ImGui::GetContentRegionAvail())) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    const char* headers[] = {"Name", "Busy", "Op", "Vj", "Vk", "Qj", "Qk", "A", "Dest", "State"};
    for (int c = 0; c < 10; c++) ImGui::TableSetupColumn(headers[c]);
    ImGui::TableHeadersRow();

    for (size_t i = 0; i < sim.stations.size(); i++) {
        const ReservationStation& rs = sim.stations[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        cellText(unitName(rs.unit) + std::to_string(rs.number));
        ImGui::TableSetColumnIndex(1);
        if (!rs.busy) {
            ImGui::TextColored(GREY, "no");
            continue;
        }
        cellText("yes");
        ImGui::TableSetColumnIndex(2); cellText(opName(rs.op));
        ImGui::TableSetColumnIndex(3); if (rs.Qj < 0 && (needsJ(rs.op) || rs.op == OP_STORE)) ImGui::Text("%d", asSigned(rs.Vj));
        ImGui::TableSetColumnIndex(4); if (rs.Qk < 0 && needsK(rs.op)) ImGui::Text("%d", asSigned(rs.Vk));
        ImGui::TableSetColumnIndex(5); if (rs.Qj >= 0) ImGui::TextColored(YELLOW, "%s", robText(rs.Qj).c_str());
        ImGui::TableSetColumnIndex(6); if (rs.Qk >= 0) ImGui::TextColored(YELLOW, "%s", robText(rs.Qk).c_str());
        ImGui::TableSetColumnIndex(7); ImGui::Text("%d", rs.imm);
        ImGui::TableSetColumnIndex(8); cellText(robText(rs.robIndex));
        ImGui::TableSetColumnIndex(9);
        if (!rs.started)
            ImGui::TextColored(YELLOW, "waiting");
        else if (!rs.finished)
            ImGui::Text("executing (%ld left)", rs.execEnd - sim.cycle);
        else
            ImGui::TextColored(GREEN, "done, waiting to write");
    }
    ImGui::EndTable();
}

static void drawROB(const Simulator& sim) {
    ImGui::SeparatorText("Reorder buffer");
    if (!ImGui::BeginTable("rob", 6, TABLE_FLAGS, ImGui::GetContentRegionAvail())) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Entry", ImGuiTableColumnFlags_WidthFixed, 100);
    ImGui::TableSetupColumn("Instruction", ImGuiTableColumnFlags_WidthStretch, 2.5f);
    ImGui::TableSetupColumn("Dest", ImGuiTableColumnFlags_WidthFixed, 40);
    ImGui::TableSetupColumn("Ready", ImGuiTableColumnFlags_WidthFixed, 50);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, 55);
    ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableHeadersRow();

    for (int i = 0; i < (int)sim.rob.size(); i++) {
        const ROBEntry& e = sim.rob[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        std::string name = "ROB" + std::to_string(i);
        if (i == sim.robHead && sim.robCount > 0) name += " <head";
        cellText(name);
        if (!e.busy) {
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(GREY, "empty");
            continue;
        }
        ImGui::TableSetColumnIndex(1); cellText(sim.program.source[sim.rows[e.row].index]);
        ImGui::TableSetColumnIndex(2); cellText(e.dest < 0 ? "-" : "R" + std::to_string(e.dest));
        ImGui::TableSetColumnIndex(3);
        if (e.ready) ImGui::TextColored(GREEN, "yes");
        else ImGui::TextColored(YELLOW, "no");
        ImGui::TableSetColumnIndex(4);
        if (e.ready && e.op != OP_BEQ && e.op != OP_RET) ImGui::Text("%d", asSigned(e.value));
        ImGui::TableSetColumnIndex(5);
        if (e.op == OP_STORE && e.addressKnown) ImGui::Text("address %d", e.address);
        if (e.op == OP_BEQ && e.ready) cellText(e.taken ? "TAKEN (mispredicted)" : "not taken");
    }
    ImGui::EndTable();
}

static void drawRegisters(const Simulator& sim) {
    ImGui::SeparatorText("Registers");
    if (!ImGui::BeginTable("regs", 3, TABLE_FLAGS, ImGui::GetContentRegionAvail())) return;
    ImGui::TableSetupColumn("Reg");
    ImGui::TableSetupColumn("Value");
    ImGui::TableSetupColumn("Status");  // register status table
    ImGui::TableHeadersRow();
    for (int r = 0; r < NUM_REGS; r++) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); ImGui::Text("R%d", r);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%d", asSigned(sim.regs[r]));
        ImGui::TableSetColumnIndex(2);
        if (sim.regStatus[r] >= 0) ImGui::TextColored(YELLOW, "%s", robText(sim.regStatus[r]).c_str());
        else ImGui::TextColored(GREY, "-");
    }
    ImGui::EndTable();
}

static void drawMemory(const Simulator& sim) {
    ImGui::SeparatorText("Memory");
    if (!ImGui::BeginTable("mem", 2, TABLE_FLAGS, ImGui::GetContentRegionAvail())) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Address");
    ImGui::TableSetupColumn("Value");
    ImGui::TableHeadersRow();
    for (std::set<uint16_t>::const_iterator it = sim.usedAddresses.begin(); it != sim.usedAddresses.end(); ++it) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); ImGui::Text("M[%d]", *it);
        ImGui::TableSetColumnIndex(1); ImGui::Text("%d", asSigned(sim.memory[*it]));
    }
    ImGui::EndTable();
}

static void drawStats(const Simulator& sim) {
    ImGui::SeparatorText("Performance");
    const Stats& s = sim.stats;
    long cycles = sim.done ? s.cycles : sim.cycle;
    ImGui::Text("Cycles so far        : %ld", cycles);
    ImGui::Text("Instructions committed: %ld", s.committed);
    ImGui::Text("IPC                   : %.3f", cycles > 0 ? (double)s.committed / cycles : 0.0);
    ImGui::Text("Conditional branches  : %ld", s.branches);
    ImGui::Text("Mispredictions        : %ld", s.mispredicts);
    if (s.branches > 0)
        ImGui::Text("Misprediction rate    : %.2f %%", 100.0 * s.mispredicts / s.branches);
    else
        ImGui::Text("Misprediction rate    : N/A");
    ImGui::Text("Flushed instructions  : %ld", s.flushed);
    if (sim.done) ImGui::TextColored(GREEN, "Total execution time: %ld cycles", s.cycles);
}

static void drawRightPanel(App& app) {
    if (!app.sim) {
        ImGui::TextWrapped("Type a program on the left (or click Test 1/2/3), then press Load / Reset.");
        return;
    }
    const Simulator& sim = *app.sim;
    float w = ImGui::GetContentRegionAvail().x;
    float h = ImGui::GetContentRegionAvail().y;

    ImGui::BeginChild("timing", ImVec2(0, h * 0.40f), ImGuiChildFlags_Borders);
    drawTimingTable(sim);
    ImGui::EndChild();

    ImGui::BeginChild("rs", ImVec2(w * 0.55f, h * 0.33f), ImGuiChildFlags_Borders);
    drawStations(sim);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("rob", ImVec2(0, h * 0.33f), ImGuiChildFlags_Borders);
    drawROB(sim);
    ImGui::EndChild();

    ImGui::BeginChild("regs", ImVec2(w * 0.27f, 0), ImGuiChildFlags_Borders);
    drawRegisters(sim);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("mem", ImVec2(w * 0.28f, 0), ImGuiChildFlags_Borders);
    drawMemory(sim);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("stats", ImVec2(0, 0), ImGuiChildFlags_Borders);
    drawStats(sim);
    ImGui::EndChild();
}

// =====================================================================
//  main: open a window and draw the GUI ~60 times per second
// =====================================================================

static void loadFont() {
    ImGuiIO& io = ImGui::GetIO();
    const char* fonts[] = {"C:/Windows/Fonts/consola.ttf",
                           "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                           "/System/Library/Fonts/Menlo.ttc"};
    for (int i = 0; i < 3; i++) {
        std::FILE* f = std::fopen(fonts[i], "rb");
        if (f) {
            std::fclose(f);
            io.Fonts->AddFontFromFileTTF(fonts[i], 16.0f);
            return;
        }
    }
    io.FontGlobalScale = 1.25f;  // no font found: make the built-in one bigger
}

// Optional command line:  femtomas_gui [--cycle N]
//   opens test 2 and jumps straight to cycle N (handy for report screenshots)
int main(int argc, char* argv[]) {
    long startCycle = 0;
    if (argc == 3 && std::string(argv[1]) == "--cycle") startCycle = std::atol(argv[2]);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::printf("SDL error: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("femTomas - Tomasulo simulator", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, 1500, 900,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_ACCELERATED);
    if (!window || !renderer) {
        std::printf("SDL error: %s\n", SDL_GetError());
        return 1;
    }

    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;  // don't save window positions to a file
    ImGui::StyleColorsDark();
    loadFont();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    App app;
    openExample(app, "test2_loop");  // start with an example loaded
    while (app.sim && app.sim->cycle < startCycle && !app.sim->done) app.sim->step();

    bool running = true;
    while (running) {
        // 1. Handle window events (keyboard, mouse, close button)
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) running = false;
        }

        // 2. Auto-play: step every (1000 / cyclesPerSecond) milliseconds
        if (app.autoPlay && app.sim && !app.sim->done) {
            unsigned now = SDL_GetTicks();
            if (now - app.lastAutoStep >= (unsigned)(1000.0f / app.cyclesPerSecond)) {
                app.sim->step();
                app.lastAutoStep = now;
            }
        }

        // 3. Draw the GUI
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);

        ImGui::BeginChild("left", ImVec2(420, 0), ImGuiChildFlags_Borders);
        drawLeftPanel(app);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("right", ImVec2(0, 0));
        drawRightPanel(app);
        ImGui::EndChild();

        ImGui::End();

        // 4. Show it on the screen
        ImGui::Render();
        SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
