# Makefile for Linux / macOS   (on Windows use build.ps1 instead)
#   make        console version  (femtomas)
#   make gui    GUI version      (femtomas_gui, needs SDL2: sdl2-config)
#   make test   run the three test programs

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
CORE     := isa.cpp parser.cpp config.cpp tomasulo.cpp
IMGUI    := $(wildcard gui/imgui/*.cpp)

all: femtomas

femtomas: main.cpp $(CORE) *.h
	$(CXX) $(CXXFLAGS) -o $@ main.cpp $(CORE)

gui: femtomas_gui

femtomas_gui: gui/gui_main.cpp $(IMGUI) $(CORE) *.h
	$(CXX) $(CXXFLAGS) $$(sdl2-config --cflags) -o $@ gui/gui_main.cpp $(IMGUI) $(CORE) $$(sdl2-config --libs)

test: femtomas
	./femtomas ../Test/test1_arith_mem.asm --data ../Test/test1_arith_mem.dat
	./femtomas ../Test/test2_loop.asm      --data ../Test/test2_loop.dat
	./femtomas ../Test/test3_call_ret.asm  --data ../Test/test3_call_ret.dat

clean:
	rm -f femtomas femtomas_gui *.o

.PHONY: all gui test clean
