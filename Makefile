# Simple Makefile for the CLI tools. Requires a C++17 compiler.
#
#   make            build all tools into ./bin
#   make clean      remove build artifacts

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
BIN      := bin
TOOLS    := dedup_sort filesync csvjson regrep

# GCC < 9 needs -lstdc++fs for <filesystem>.
LDLIBS_FS :=

all: $(addprefix $(BIN)/,$(TOOLS))

$(BIN):
	mkdir -p $(BIN)

$(BIN)/%: src/%.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDLIBS_FS)

clean:
	rm -rf $(BIN)

.PHONY: all clean
