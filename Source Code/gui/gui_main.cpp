// gui_main.cpp - femTomas GUI (desktop app, Dear ImGui + SDL2)
//
// A simple pink screen:
//   - a box to type the program and a box for the data
//   - buttons: Load, Step, Run, Test 1/2/3
//   - buttons to choose what to look at (one table at a time)
#include "../parser.h"
#include "../tomasulo.h"

#include "imgui/imgui.h"
#include "imgui/imgui_impl_sdl2.h"
#include "imgui/imgui_impl_sdlrenderer2.h"
#include "imgui/imgui_stdlib.h"

#include <SDL.h>
#include <fstream>
#include <sstream>
#include <string>

std::string programText, dataText, message;
Program program;
std::vector<DataItem> data;
Simulator* sim = nullptr;
int startAddress = 0;  // where the program starts in memory
int page = 0;  // which table is shown (0 = Timing, 1 = Stations, ...)

// ------------------------------------------------------------- what the buttons do

void load() {
    delete sim;
    sim = nullptr;
    std::string error;
    if (!parseProgram(programText, startAddress, program, error))
        message = "Error: " + error;
    else if (!parseData(dataText, data, error))
        message = "Error: " + error;
    else {
        sim = new Simulator(program, HwConfig(), data);
        message = "Loaded!";
    }
}

std::string readFile(const std::string& path) {
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

void openTest(const std::string& name) {
    programText = readFile("../Test/" + name + ".asm");
    dataText = readFile("../Test/" + name + ".dat");
    load();
}

// ------------------------------------------------------------- tables

void startTable(int columns, const char* names[]) {
    ImGui::BeginTable("table", columns, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit);
    for (int c = 0; c < columns; c++) ImGui::TableSetupColumn(names[c]);
    ImGui::TableHeadersRow();
}

void cell(const std::string& text) {
    ImGui::TableNextColumn();
    ImGui::Text("%s", text.c_str());
}

std::string num(long v) { return v < 0 ? "" : std::to_string(v); }
std::string rob(int i) { return i < 0 ? "-" : "ROB" + std::to_string(i); }

void showTiming() {
    const char* names[] = {"Instruction", "Issue", "Exec start", "Exec end", "Write", "Commit"};
    startTable(6, names);
    for (TimingRow& r : sim->rows) {
        cell(program.source[r.index]);
        cell(num(r.issue));
        cell(num(r.execStart));
        cell(num(r.execEnd));
        cell(num(r.write));
        cell(r.flushed ? "flushed" : num(r.commit));
    }
    ImGui::EndTable();
}

void showStations() {
    const char* names[] = {"Name", "Busy", "Op", "Vj", "Vk", "Qj", "Qk", "A", "Dest"};
    startTable(9, names);
    for (ReservationStation& rs : sim->stations) {
        cell(unitName(rs.unit) + std::to_string(rs.number));
        cell(rs.busy ? "yes" : "no");
        if (rs.busy) {
            cell(opName(rs.op));
            cell(rs.Qj < 0 ? std::to_string(asSigned(rs.Vj)) : "");
            cell(rs.Qk < 0 ? std::to_string(asSigned(rs.Vk)) : "");
            cell(rs.Qj < 0 ? "" : rob(rs.Qj));
            cell(rs.Qk < 0 ? "" : rob(rs.Qk));
            cell(std::to_string(rs.imm));
            cell(rob(rs.robIndex));
        }
        ImGui::TableNextRow();
    }
    ImGui::EndTable();
}

void showROB() {
    const char* names[] = {"Entry", "Instruction", "Dest", "Ready", "Value"};
    startTable(5, names);
    for (int i = 0; i < (int)sim->rob.size(); i++) {
        ROBEntry& e = sim->rob[i];
        cell(rob(i) + (i == sim->robHead && sim->robCount > 0 ? " (head)" : ""));
        if (e.busy) {
            cell(program.source[sim->rows[e.row].index]);
            cell(e.dest < 0 ? "-" : "R" + std::to_string(e.dest));
            cell(e.ready ? "yes" : "no");
            cell(e.ready ? std::to_string(asSigned(e.value)) : "");
        }
        ImGui::TableNextRow();
    }
    ImGui::EndTable();
}

void showRegisters() {
    const char* names[] = {"Register", "Value", "Waiting for"};
    startTable(3, names);
    for (int r = 0; r < NUM_REGS; r++) {
        cell("R" + std::to_string(r));
        cell(std::to_string(asSigned(sim->regs[r])));
        cell(rob(sim->regStatus[r]));
    }
    ImGui::EndTable();
}

void showMemory() {
    const char* names[] = {"Address", "Value"};
    startTable(2, names);
    for (uint16_t a : sim->usedAddresses) {
        cell(std::to_string(a));
        cell(std::to_string(asSigned(sim->memory[a])));
    }
    ImGui::EndTable();
}

void showResults() {
    Stats& s = sim->stats;
    long cycles = sim->done ? s.cycles : sim->cycle;
    ImGui::Text("Cycles: %ld", cycles);
    ImGui::Text("Instructions done: %ld", s.committed);
    ImGui::Text("IPC: %.3f", cycles > 0 ? (double)s.committed / cycles : 0.0);
    ImGui::Text("Branches: %ld", s.branches);
    ImGui::Text("Mispredictions: %ld", s.mispredicts);
    ImGui::Text("Misprediction rate: %.2f %%", s.branches > 0 ? 100.0 * s.mispredicts / s.branches : 0.0);
}

// ------------------------------------------------------------- the screen

void drawScreen() {
    ImGui::Text("femTomas - Tomasulo Simulator");
    ImGui::Separator();

    // left: program and data
    ImGui::BeginChild("left", ImVec2(350, 0));
    ImGui::Text("Start address:");
    ImGui::InputInt("##start", &startAddress);
    ImGui::Text("Program:");
    ImGui::InputTextMultiline("##program", &programText, ImVec2(-1, 380));
    ImGui::Text("Data (address value):");
    ImGui::InputTextMultiline("##data", &dataText, ImVec2(-1, -1));
    ImGui::EndChild();
    ImGui::SameLine();

    // right: buttons and one table
    ImGui::BeginChild("right");
    if (ImGui::Button("Load")) load();
    ImGui::SameLine();
    if (ImGui::Button("Step") && sim) sim->step();
    ImGui::SameLine();
    if (ImGui::Button("Run") && sim) sim->run();
    ImGui::SameLine();
    ImGui::Text("   ");
    ImGui::SameLine();
    if (ImGui::Button("Test 1")) openTest("test1_arith_mem");
    ImGui::SameLine();
    if (ImGui::Button("Test 2")) openTest("test2_loop");
    ImGui::SameLine();
    if (ImGui::Button("Test 3")) openTest("test3_call_ret");

    ImGui::Text("%s", message.c_str());
    if (sim) ImGui::Text("Cycle: %ld %s", sim->cycle, sim->done ? "(finished)" : "");
    ImGui::Separator();

    const char* pages[] = {"Timing", "Stations", "ROB", "Registers", "Memory", "Results"};
    for (int p = 0; p < 6; p++) {
        if (p > 0) ImGui::SameLine();
        if (ImGui::Button(pages[p])) page = p;
    }
    ImGui::Separator();

    if (sim) {
        if (page == 0) showTiming();
        if (page == 1) showStations();
        if (page == 2) showROB();
        if (page == 3) showRegisters();
        if (page == 4) showMemory();
        if (page == 5) showResults();
    }
    ImGui::EndChild();
}

// ------------------------------------------------------------- pink colours

void pinkTheme() {
    ImGui::StyleColorsLight();
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4 lightPink = ImVec4(1.00f, 0.90f, 0.94f, 1);  // background
    ImVec4 pink      = ImVec4(0.96f, 0.56f, 0.73f, 1);  // buttons
    ImVec4 hotPink   = ImVec4(0.90f, 0.30f, 0.55f, 1);  // mouse over
    ImVec4 darkPink  = ImVec4(0.75f, 0.15f, 0.42f, 1);  // pressed

    style.Colors[ImGuiCol_WindowBg]         = lightPink;
    style.Colors[ImGuiCol_ChildBg]          = lightPink;
    style.Colors[ImGuiCol_Text]             = ImVec4(0.35f, 0.05f, 0.20f, 1);
    style.Colors[ImGuiCol_Button]           = pink;
    style.Colors[ImGuiCol_ButtonHovered]    = hotPink;
    style.Colors[ImGuiCol_ButtonActive]     = darkPink;
    style.Colors[ImGuiCol_FrameBg]          = ImVec4(1, 1, 1, 1);  // text boxes are white
    style.Colors[ImGuiCol_TableHeaderBg]    = pink;
    style.Colors[ImGuiCol_TableBorderStrong] = hotPink;
    style.Colors[ImGuiCol_TableBorderLight] = pink;
    style.Colors[ImGuiCol_Separator]        = pink;
    style.FrameRounding = 8;  // round buttons
    style.FramePadding = ImVec2(12, 6);
}

// ------------------------------------------------------------- main

int main(int, char*[]) {
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* window = SDL_CreateWindow("femTomas", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          1200, 800, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().FontGlobalScale = 1.4f;
    pinkTheme();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    openTest("test2_loop");

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) running = false;
        }

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("femTomas", nullptr, ImGuiWindowFlags_NoDecoration);
        drawScreen();
        ImGui::End();

        ImGui::Render();
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }
    return 0;
}
