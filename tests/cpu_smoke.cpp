#include "CPU6502.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    std::array<std::uint8_t, 65536> ram{};

    // point reset vector at $8000
    ram[0xFFFC] = 0x00;
    ram[0xFFFD] = 0x80;

    // tiny program: load $10, add $25, store at $0010, loop back
    ram[0x8000] = 0xA9;
    ram[0x8001] = 0x10;
    ram[0x8002] = 0x69;
    ram[0x8003] = 0x25;
    ram[0x8004] = 0x85;
    ram[0x8005] = 0x10;
    ram[0x8006] = 0x4C;
    ram[0x8007] = 0x00;
    ram[0x8008] = 0x80;

    CPU6502 cpu(
        [&](std::uint16_t addr) { return ram[addr]; },
        [&](std::uint16_t addr, std::uint8_t val) { ram[addr] = val; }
    );

    cpu.reset();
    assert(cpu.pc == 0x8000);

    const auto c1 = cpu.step(); // A = $10
    const auto c2 = cpu.step(); // A = $35
    const auto c3 = cpu.step(); // ram[$0010] = $35

    assert(cpu.a == 0x35);
    assert(ram[0x0010] == 0x35);
    assert(c1 == 2 && c2 == 2 && c3 == 3);

    std::cout << "OK: A=0x" << std::hex << static_cast<int>(cpu.a)
              << " total_cycles=" << std::dec << cpu.total_cycles << '\n';
    return 0;
}