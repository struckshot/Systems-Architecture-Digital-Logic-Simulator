# Discrete-Event Digital Logic Simulator

A digital logic circuit simulator written in modern C++ (C++17). Rather than
re-checking every gate on every clock tick, the engine is **event-driven**:
a component is only re-evaluated when one of its inputs actually changes,
and state changes propagate through the circuit via a time-ordered event
queue (`std::priority_queue`).

Built to demonstrate object-oriented circuit modeling, pointer-based graph
wiring, RAII memory management, and a discrete-event simulation core — the
same architecture used by real HDL simulators (Verilog/VHDL), just scaled
down to a single file.

## Features

- **OOP class hierarchy** — an abstract `Component` base class with derived
  `AndGate`, `OrGate`, `NotGate`, `InputPin`, `OutputPin`, and a bonus
  `Transistor` class modeling a simplified NPN switch.
- **Graph-based wiring** — the circuit is a directed acyclic graph (DAG);
  `Wire` objects are the pointer-based edges connecting component outputs to
  downstream inputs, including fan-out (one output driving multiple inputs).
- **Discrete-event engine** — a `Simulator` class pops the earliest-scheduled
  `Event` off a min-heap, applies it, and (if the output changed) schedules
  new events for every downstream component after a fixed propagation delay.
- **Automatic circuit settling** — before any stimulus is applied, the
  engine resolves every gate to its correct steady-state output (so, e.g., a
  `NOT` gate fed by an untouched LOW input correctly reads HIGH from the
  start, instead of sitting at a stale default).
- **Safe memory management** — `Circuit` owns every `Component` and `Wire`
  in `std::unique_ptr` containers and cleans them up automatically, while
  the simulation engine itself operates on raw observer pointers — the
  classic separation of *ownership* from *access*. Verified leak-free and
  UB-free with AddressSanitizer/UBSan.
- **Worked example** — a half-adder (`Sum = A XOR B`, `Carry = A AND B`)
  built entirely from `AND`/`OR`/`NOT` primitives, run through all four
  input combinations with a full timestamped event trace.

## Requirements

- A C++17 compiler: `g++` (GCC), `clang++`, or MSVC.
- No external libraries — everything used is from the C++ standard library
  (`<queue>`, `<memory>`, `<vector>`, etc.).

## Building

### Linux / macOS
```bash
g++ -std=c++17 -Wall -Wextra -O2 logic_simulator.cpp -o logic_sim
./logic_sim
```

### Windows (PowerShell, with MinGW-w64/g++ installed)
```powershell
g++ -std=c++17 -Wall -Wextra -O2 logic_simulator.cpp -o logic_simulator.exe
.\logic_simulator.exe
```
> If `g++` isn't installed, get it via [MSYS2](https://www.msys2.org/)
> (`pacman -S mingw-w64-ucrt-x86_64-gcc`) or use Visual Studio's Developer
> Command Prompt with `cl` instead.

## Example output

Running the program simulates a half-adder for `A,B = (0,0), (0,1), (1,0),
(1,1)`, printing each event as it fires:

```
==============================================
 Half-Adder Test:  A=1  B=1
==============================================

--- Simulation start ---
[t=   0ms] A          -> 1  (changed)
[t=   0ms] B          -> 1  (changed)
[t=   5ms] AND1(Carry) -> 1  (changed)
[t=   5ms] OR1        -> 1  (no change)
[t=  10ms] NOT1       -> 0  (changed)
[t=  10ms] CARRY      -> 1  (changed)
[t=  10ms] AND2(Sum)  -> 1  (changed)
[t=  15ms] AND2(Sum)  -> 0  (changed)
[t=  15ms] SUM        -> 1  (changed)
[t=  20ms] SUM        -> 0  (changed)
--- Simulation complete (final time: 20ms) ---

Result -> Sum = 0   Carry = 1
```

Note the brief `Sum` pulse before it settles to `0` — that's a genuine
**glitch/hazard**, the same kind of transient race condition that shows up
in real hardware when signals take different-length paths through a
circuit. It's not a bug; it's the simulator faithfully modeling propagation
delay.

## Project structure

Everything lives in a single file, `logic_simulator.cpp`, organized into
clearly commented sections:

| Section | Contents |
|---|---|
| 1 | `LogicState` enum (LOW / HIGH / UNKNOWN) |
| 2 | `Wire` — the pointer-based connection between components |
| 3 | `Component` — abstract base class |
| 4 | `Gate` and derived `AndGate` / `OrGate` / `NotGate` |
| 5 | `InputPin` / `OutputPin` — circuit boundaries |
| 6 | `Transistor` — bonus low-level NPN switch model |
| 7 | `Event` struct + min-heap comparator |
| 8 | `Circuit` — owns and cleans up all components/wires |
| 9 | `Simulator` — the discrete-event engine (`settle` + `run`) |
| 10 | `main()` / testbench — builds and runs the half-adder demo |

## Extending it

Some natural next steps if you want to build on this:

- **More gates**: add `XorGate`, `NandGate`, `NorGate` as further `Gate`
  subclasses — each is just a new `evaluate()` truth table.
- **Sequential logic**: add a `DFlipFlop` or `SRLatch` component. This is
  where the initial-settle logic gets genuinely interesting, since feedback
  loops mean the DAG assumption no longer holds — you'll need to think about
  clock edges and stable-state convergence.
- **A full adder / ALU**: chain half-adders together using the same
  `Circuit::connect()` pattern.
- **Circuit description format**: instead of wiring gates by hand in
  `main()`, parse a simple text/JSON netlist format and build the `Circuit`
  from that.
- **Waveform output**: log each event to a VCD (Value Change Dump) file so
  you can view the trace in a waveform viewer like GTKWave.

## License

Free to use, modify, and share for learning or portfolio purposes.
