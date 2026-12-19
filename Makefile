CXX       ?= clang++
CXXFLAGS  := -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude
TARGET    := build/maplens
TEST_BIN  := build/maplens_tests

CORE_SRCS := src/demangle.cpp src/parser.cpp src/analyzer.cpp src/json.cpp src/server.cpp
CORE_OBJS := $(patsubst src/%.cpp,build/%.o,$(CORE_SRCS))

.PHONY: all test run clean

all: $(TARGET)

build:
	@mkdir -p build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): build/main.o $(CORE_OBJS)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): tests/test_maplens.cpp $(CORE_OBJS) | build
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(TARGET)
	./$(TARGET) serve --host 127.0.0.1 --port 8765 --web web --samples samples

clean:
	rm -rf build
