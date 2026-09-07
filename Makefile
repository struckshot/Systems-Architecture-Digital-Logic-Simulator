CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2
TARGET   := logic_sim
SRC      := logic_simulator.cpp

.PHONY: all run debug asan clean

# Default: build the optimized release binary.
all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET)

# Build and immediately run.
run: $(TARGET)
	./$(TARGET)

# Debug build: symbols, no optimization, easy to step through in a debugger.
debug: CXXFLAGS := -std=c++17 -Wall -Wextra -g -O0
debug: $(TARGET)

# AddressSanitizer/UBSan build, for catching memory bugs and undefined behavior.
asan: CXXFLAGS := -std=c++17 -Wall -Wextra -g -O0 -fsanitize=address,undefined
asan: $(TARGET)

clean:
	rm -f $(TARGET)
