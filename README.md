# CPU6502 (`feature/cpu-execution`)

6502/2A03 CPU core for the CS461 NES emulator. Memory access goes through `BusReadFn` and `BusWriteFn` callbacks so this branch stays decoupled from RAM, PPU, APU, and mapper code. Verified against `nestest.log` (8,991 lines).

## What's in this branch

- `CPU6502.hpp` — class interface, status flags, callbacks, opcode/addressing declarations
- `CPU6502.cpp` — 256-entry opcode table, addressing modes, official + unofficial ops, interrupts, cycle counts
- `tests/cpu_smoke.cpp` — basic reset, `LDA`, `ADC`, `STA`, and cycle-count check
- `tests/nestest_trace.cpp` — trace runner for `nestest.nes`
- `CMakeLists.txt` — build targets for `cpu6502` and the CPU test binaries

Left out on purpose: APU, NROM mapper, SDL3 frontend, and unrelated repo scripts so I don't step on other branches.

## Notes on the implementation

- Bus callbacks handle reads/writes; `CPU6502` doesn't own RAM or ROM.
- `lookup_` fills all 256 slots (unmapped ops fall back to `NOP`).
- Interrupts (`reset`, `nmi`, `irq`, `set_irq_line`) keep stacked `B`/`U` separate from live `P`, and `add_stall_cycles` handles external stalls (like DMA).
- Covers the `JMP ($xxFF)` page-wrap quirk, branch/page-cross penalties, indexed store timing, and RMW behavior.

## Instructions

- Official 6502/2A03 set (loads/stores, `ADC`/`SBC` in binary mode, logic, shifts/rotates, compares, inc/dec, transfers, stack, flags, branches, jumps/returns, `BRK`).
- Unofficial ops used by `nestest`: 1/2/3-byte `NOP`s, `SBC` (`0xEB`), `LAX`, `SAX`, `DCP`, `ISB`/`ISC`, `SLO`, `RLA`, `SRE`, `RRA`.

## Setup & tests

- WSL 2 / Ubuntu, CMake, C++ compiler
- Test ROM & golden log: https://github.com/christopherpow/nes-test-roms

```bash
cmake -S . -B build
cmake --build build --target cpu_smoke nestest_trace
./build/cpu_smoke