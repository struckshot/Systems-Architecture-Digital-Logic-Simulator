// ============================================================================
// Discrete-Event Digital Logic Simulator
// ----------------------------------------------------------------------------
// A small circuit-simulation engine written in modern C++ that models logic
// gates as nodes in a directed acyclic graph (DAG) connected by Wires, and
// drives state changes through a time-ordered event queue rather than
// re-evaluating every component on every tick.
//
// Build:   g++ -std=c++17 -Wall -Wextra -O2 logic_simulator.cpp -o logic_sim
// Run:     ./logic_sim
// ============================================================================

#include <iostream>
#include <vector>
#include <queue>
#include <string>
#include <memory>
#include <algorithm>
#include <iomanip>

// ----------------------------------------------------------------------------
// 0. Logic State
// ----------------------------------------------------------------------------
enum class LogicState { LOW, HIGH, UNKNOWN };

inline char stateChar(LogicState s) {
    switch (s) {
        case LogicState::LOW:  return '0';
        case LogicState::HIGH: return '1';
        default:               return 'X';
    }
}

// Forward declarations
class Component;

// ----------------------------------------------------------------------------
// 1. Wire  --  the "bridge" between two components
// ----------------------------------------------------------------------------
// A Wire is just a directed edge in the circuit graph: it remembers which
// component it came from, which component (and which input pin index) it
// feeds into, and the last logic level it carried.
// ----------------------------------------------------------------------------
struct Wire {
    Component* source;
    Component* destination;
    size_t     destInputIndex;   // which input pin on the destination this feeds
    LogicState state;

    Wire(Component* src, Component* dst, size_t inputIndex)
        : source(src), destination(dst), destInputIndex(inputIndex),
          state(LogicState::LOW) {}
};

// ----------------------------------------------------------------------------
// 2. Component  --  abstract base class for every piece of "hardware"
// ----------------------------------------------------------------------------
class Component {
protected:
    std::string name;
    std::vector<Wire*> inputWires;   // wires feeding INTO this component
    std::vector<Wire*> outputWires;  // wires driven BY this component
    LogicState outputState;

public:
    explicit Component(std::string n)
        : name(std::move(n)), outputState(LogicState::LOW) {}

    virtual ~Component() = default;

    // Re-evaluate this component's output based on its current inputs.
    // Returns true if the output actually changed (so the engine knows
    // whether it needs to propagate new events downstream).
    virtual bool evaluate() = 0;

    // Update one input pin's stored value. Most gates override this;
    // sink-only components (like OutputPin) may ignore the index.
    virtual void setInput(size_t index, LogicState state) {
        (void)index; (void)state;
    }

    void addInputWire(Wire* w)  { inputWires.push_back(w); }
    void addOutputWire(Wire* w) { outputWires.push_back(w); }

    const std::vector<Wire*>& getOutputWires() const { return outputWires; }
    const std::vector<Wire*>& getInputWires()  const { return inputWires;  }

    LogicState getOutput() const { return outputState; }
    const std::string& getName() const { return name; }
};

// ----------------------------------------------------------------------------
// 3. Gate  --  common base for components with N fixed input pins
// ----------------------------------------------------------------------------
class Gate : public Component {
protected:
    std::vector<LogicState> inputStates;

public:
    Gate(std::string n, size_t numInputs)
        : Component(std::move(n)), inputStates(numInputs, LogicState::LOW) {}

    void setInput(size_t index, LogicState state) override {
        if (index < inputStates.size()) {
            inputStates[index] = state;
        }
    }
};

// ---- Derived gates: each implements its truth table in evaluate() --------
class AndGate : public Gate {
public:
    explicit AndGate(std::string n) : Gate(std::move(n), 2) {}

    bool evaluate() override {
        LogicState newOutput =
            (inputStates[0] == LogicState::HIGH && inputStates[1] == LogicState::HIGH)
                ? LogicState::HIGH
                : LogicState::LOW;
        bool changed = (newOutput != outputState);
        outputState = newOutput;
        return changed;
    }
};

class OrGate : public Gate {
public:
    explicit OrGate(std::string n) : Gate(std::move(n), 2) {}

    bool evaluate() override {
        LogicState newOutput =
            (inputStates[0] == LogicState::HIGH || inputStates[1] == LogicState::HIGH)
                ? LogicState::HIGH
                : LogicState::LOW;
        bool changed = (newOutput != outputState);
        outputState = newOutput;
        return changed;
    }
};

class NotGate : public Gate {
public:
    explicit NotGate(std::string n) : Gate(std::move(n), 1) {}

    bool evaluate() override {
        LogicState newOutput =
            (inputStates[0] == LogicState::HIGH) ? LogicState::LOW : LogicState::HIGH;
        bool changed = (newOutput != outputState);
        outputState = newOutput;
        return changed;
    }
};

// ----------------------------------------------------------------------------
// 4. InputPin / OutputPin  --  the start and end points of a circuit
// ----------------------------------------------------------------------------
// InputPin has no real "inputs" of its own -- its value is injected directly
// by the testbench (main()) via setValue(), which schedules an event.
class InputPin : public Component {
private:
    LogicState pendingState = LogicState::LOW;
public:
    explicit InputPin(std::string n) : Component(std::move(n)) {}

    // Called by the simulation engine when an event targets this pin.
    // We stash the incoming value and only "commit" it in evaluate(), the
    // same change-detection pattern every other component follows -- this
    // is what lets a single settle-pass (see Simulator::settle) terminate.
    void setInput(size_t /*index*/, LogicState state) override {
        pendingState = state;
    }

    bool evaluate() override {
        bool changed = (pendingState != outputState);
        outputState = pendingState;
        return changed;
    }
};

// OutputPin is a pure sink: it has one input and simply records/reports it.
class OutputPin : public Component {
private:
    LogicState inputState;
public:
    explicit OutputPin(std::string n) : Component(std::move(n)), inputState(LogicState::LOW) {}

    void setInput(size_t /*index*/, LogicState state) override {
        inputState = state;
    }

    bool evaluate() override {
        bool changed = (inputState != outputState);
        outputState = inputState;
        return changed;
    }
};

// ----------------------------------------------------------------------------
// 5. (Bonus) Transistor  --  a low-level NPN switch, for "built from scratch"
// ----------------------------------------------------------------------------
// Models a simplified NPN transistor acting as a switch: the base controls
// whether the collector signal is passed through to the emitter (output).
// Two of these can be combined to build a NOT gate (with a pull-up resistor
// modeled implicitly), demonstrating gates built from primitive switches.
class Transistor : public Gate {
    // inputStates[0] = base (control), inputStates[1] = collector (signal in)
public:
    explicit Transistor(std::string n) : Gate(std::move(n), 2) {}

    bool evaluate() override {
        // "On" (base HIGH) connects collector through to emitter/output.
        // "Off" (base LOW) leaves the output floating -> modeled as LOW.
        LogicState newOutput =
            (inputStates[0] == LogicState::HIGH) ? inputStates[1] : LogicState::LOW;
        bool changed = (newOutput != outputState);
        outputState = newOutput;
        return changed;
    }
};

// ----------------------------------------------------------------------------
// 6. Event  --  a scheduled state change at a future point in simulated time
// ----------------------------------------------------------------------------
struct Event {
    long        time;
    Component*  target;
    size_t      targetInputIndex;
    LogicState  newState;
};

// Min-heap ordering: the event with the SMALLEST timestamp should be popped
// first, so the comparator inverts the natural "<" ordering.
struct EventComparator {
    bool operator()(const Event& a, const Event& b) const {
        return a.time > b.time;
    }
};

// ----------------------------------------------------------------------------
// 7. Circuit  --  owns every Component and Wire, and cleans them all up
// ----------------------------------------------------------------------------
class Circuit {
private:
    std::vector<std::unique_ptr<Component>> components;
    std::vector<std::unique_ptr<Wire>>      wires;

public:
    // Add a component to the circuit and take ownership of it.
    template <typename T, typename... Args>
    T* addComponent(Args&&... args) {
        auto comp = std::make_unique<T>(std::forward<Args>(args)...);
        T* rawPtr = comp.get();
        components.push_back(std::move(comp));
        return rawPtr;
    }

    // Connect source -> destination (at destination's input pin `inputIndex`)
    // and register the resulting Wire with both endpoints.
    Wire* connect(Component* source, Component* destination, size_t inputIndex) {
        auto wire = std::make_unique<Wire>(source, destination, inputIndex);
        Wire* rawPtr = wire.get();
        source->addOutputWire(rawPtr);
        destination->addInputWire(rawPtr);
        wires.push_back(std::move(wire));
        return rawPtr;
    }

    // Raw observer pointers to every component, for the engine's
    // initial-settle pass (see Simulator::run). Ownership stays with the
    // unique_ptr vector above.
    std::vector<Component*> getComponents() const {
        std::vector<Component*> raw;
        raw.reserve(components.size());
        for (const auto& c : components) raw.push_back(c.get());
        return raw;
    }

    // Destructor is automatic: unique_ptr vectors clean up every Wire and
    // every Component with no manual delete[] / delete needed and no risk
    // of a double-free or a segfault from dangling raw pointers, while the
    // rest of the engine still works purely with raw Component*/Wire*
    // observer pointers (the classic "who owns it vs who uses it" split).
    ~Circuit() = default;
};

// ----------------------------------------------------------------------------
// 8. Simulator  --  the discrete-event engine (the "brain")
// ----------------------------------------------------------------------------
class Simulator {
private:
    std::priority_queue<Event, std::vector<Event>, EventComparator> eventQueue;
    long currentTime = 0;
    static constexpr long PROPAGATION_DELAY = 5; // simulated ms per gate hop

public:
    void scheduleEvent(const Event& e) {
        eventQueue.push(e);
    }

    // Convenience helper used by the testbench to drive an InputPin at t=0.
    void scheduleInput(Component* pin, LogicState state, long time = 0) {
        scheduleEvent({time, pin, 0, state});
    }

    // Every component starts at LOW/LOW-inputs by construction, but that
    // doesn't mean every gate's *output* is actually LOW (a NOT gate fed by
    // an all-LOW input should read HIGH). Before the real event-driven
    // simulation begins, settle the whole DAG to its correct steady state
    // with no stimulus applied, so downstream gates like NOT/AND2 aren't
    // stuck at a stale default the moment they're first touched.
    void settle(const std::vector<Component*>& components) {
        bool anyChanged = true;
        int safetyIterations = 0;
        while (anyChanged && safetyIterations < 1000) {
            anyChanged = false;
            for (Component* c : components) {
                bool changed = c->evaluate();
                if (changed) {
                    anyChanged = true;
                    for (Wire* w : c->getOutputWires()) {
                        w->state = c->getOutput();
                        w->destination->setInput(w->destInputIndex, w->state);
                    }
                }
            }
            ++safetyIterations;
        }
    }

    void run(Circuit& circuit) {
        settle(circuit.getComponents());
        std::cout << "\n--- Simulation start ---\n";
        while (!eventQueue.empty()) {
            Event e = eventQueue.top();
            eventQueue.pop();
            currentTime = e.time;

            e.target->setInput(e.targetInputIndex, e.newState);
            bool changed = e.target->evaluate();

            std::cout << "[t=" << std::setw(4) << currentTime << "ms] "
                      << std::left << std::setw(10) << e.target->getName()
                      << " -> " << stateChar(e.target->getOutput())
                      << (changed ? "  (changed)" : "  (no change)")
                      << "\n";

            if (changed) {
                for (Wire* w : e.target->getOutputWires()) {
                    w->state = e.target->getOutput();
                    scheduleEvent({currentTime + PROPAGATION_DELAY,
                                   w->destination,
                                   w->destInputIndex,
                                   w->state});
                }
            }
        }
        std::cout << "--- Simulation complete (final time: "
                  << currentTime << "ms) ---\n\n";
    }
};

// ----------------------------------------------------------------------------
// 9. Testbench: build a Half-Adder and watch it cascade
// ----------------------------------------------------------------------------
// Half-Adder logic:
//   Sum   = (A OR B) AND NOT(A AND B)      -- i.e. A XOR B, built from primitives
//   Carry = A AND B
//
// Wiring diagram:
//
//   A ----+----> AND1 (Carry) ----+----> CarryOut
//         |                       |
//         |                       +----> NOT1 ----> AND2 (Sum) ----> SumOut
//         |                                 ^
//   B ----+----> OR1  --------------------- + (feeds AND2's other input)
//         |
//         +----> AND1 (second input)
// ----------------------------------------------------------------------------
void runHalfAdderDemo(Circuit& circuit, Simulator& sim, LogicState a, LogicState b) {
    InputPin*  inA      = circuit.addComponent<InputPin>("A");
    InputPin*  inB      = circuit.addComponent<InputPin>("B");
    AndGate*   and1     = circuit.addComponent<AndGate>("AND1(Carry)");
    OrGate*    or1      = circuit.addComponent<OrGate>("OR1");
    NotGate*   not1     = circuit.addComponent<NotGate>("NOT1");
    AndGate*   and2     = circuit.addComponent<AndGate>("AND2(Sum)");
    OutputPin* sumOut   = circuit.addComponent<OutputPin>("SUM");
    OutputPin* carryOut = circuit.addComponent<OutputPin>("CARRY");

    // A and B fan out to both AND1 and OR1
    circuit.connect(inA, and1, 0);
    circuit.connect(inB, and1, 1);
    circuit.connect(inA, or1, 0);
    circuit.connect(inB, or1, 1);

    // AND1's output feeds NOT1 and also drives CarryOut directly
    circuit.connect(and1, not1, 0);
    circuit.connect(and1, carryOut, 0);

    // OR1 and NOT1 feed the two inputs of AND2, whose output is the Sum
    circuit.connect(or1, and2, 0);
    circuit.connect(not1, and2, 1);
    circuit.connect(and2, sumOut, 0);

    std::cout << "==============================================\n"
              << " Half-Adder Test:  A=" << stateChar(a)
              << "  B=" << stateChar(b) << "\n"
              << "==============================================\n";

    // Drive the inputs at t=0; everything downstream cascades from here.
    sim.scheduleInput(inA, a, 0);
    sim.scheduleInput(inB, b, 0);

    sim.run(circuit);

    std::cout << "Result -> Sum = " << stateChar(sumOut->getOutput())
              << "   Carry = " << stateChar(carryOut->getOutput()) << "\n\n";
}

int main() {
    // Run all four input combinations of a half-adder through fresh
    // Circuit/Simulator instances so each test starts from a clean graph
    // and a clean event queue.
    struct TestCase { LogicState a, b; };
    std::vector<TestCase> cases = {
        {LogicState::LOW,  LogicState::LOW},
        {LogicState::LOW,  LogicState::HIGH},
        {LogicState::HIGH, LogicState::LOW},
        {LogicState::HIGH, LogicState::HIGH},
    };

    for (const auto& tc : cases) {
        Circuit circuit;     // owns all Components/Wires; auto-cleans on scope exit
        Simulator sim;
        runHalfAdderDemo(circuit, sim, tc.a, tc.b);
    }

    return 0;
}
