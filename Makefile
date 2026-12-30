CC ?= cc
CXX ?= c++
PYTHON ?= python3
CFLAGS ?= -O2
CXXFLAGS ?= -O2
WARN = -Wall -Wextra -Wpedantic -Wconversion -Werror
BINS = build/wordpiece-c build/wordpiece-cpp
APIS = build/test-c build/test-cpp

.PHONY: all test clean bench
all: $(BINS)
build:
	mkdir -p build

build/wordpiece-c: c/wordpiece.c c/wordpiece.h c/main.c cli/driver.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -std=c11 c/wordpiece.c c/main.c $(LDFLAGS) -o $@

build/wordpiece-cpp: cpp/wordpiece.hpp cpp/main.cpp cli/driver.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(WARN) -std=c++17 cpp/main.cpp $(LDFLAGS) -o $@

build/test-c: tests/test.c c/wordpiece.c c/wordpiece.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -std=c11 c/wordpiece.c tests/test.c $(LDFLAGS) -o $@

build/test-cpp: tests/test.cpp cpp/wordpiece.hpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(WARN) -std=c++17 tests/test.cpp $(LDFLAGS) -o $@

test: all $(APIS)
	./build/test-c
	./build/test-cpp
	$(PYTHON) tests/test.py

bench: all
	$(PYTHON) tests/bench.py

clean:
	$(RM) $(BINS) $(APIS)
