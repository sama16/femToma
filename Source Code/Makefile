CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pedantic
SRCS     := main.cpp isa.cpp parser.cpp config.cpp tomasulo.cpp
OBJS     := $(SRCS:.cpp=.o)
TARGET   := femtomas

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp *.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: $(TARGET)
	./$(TARGET) ../Test/test1_arith_mem.asm --data ../Test/test1_arith_mem.dat
	./$(TARGET) ../Test/test2_loop.asm      --data ../Test/test2_loop.dat
	./$(TARGET) ../Test/test3_call_ret.asm  --data ../Test/test3_call_ret.dat

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all test clean
