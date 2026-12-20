#include "CPU6502.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::vector<std::uint8_t> read_binary_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return {};
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    std::vector<std::uint8_t> data(size);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
    return data;
}

std::string hex_byte(std::uint8_t v) {
    std::ostringstream oss;
    oss << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<int>(v);
    return oss.str();
}

std::string hex_u16(std::uint16_t v) {
    std::ostringstream oss;
    oss << std::uppercase << std::hex << std::setw(4) << std::setfill('0')
        << static_cast<int>(v);
    return oss.str();
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: nestest_trace <path/to/nestest.nes> [max_steps]\n";
        return 1;
    }

    const std::string rom_path = argv[1];
    const int max_steps = (argc >= 3) ? std::stoi(argv[2]) : 9000;

    const auto rom = read_binary_file(rom_path);
    if (rom.size() < 16 + 16384 || rom[0] != 'N' || rom[1] != 'E' || rom[2] != 'S') {
        std::cerr << "Invalid or missing iNES ROM: " << rom_path << '\n';
        return 1;
    }

    const std::size_t prg_banks = rom[4];
    const std::size_t prg_offset = 16;
    const std::size_t prg_bytes = prg_banks * 16384;
    if (rom.size() < prg_offset + prg_bytes) {
        std::cerr << "ROM truncated before PRG end\n";
        return 1;
    }

    // flat mock bus for standalone trace checks
    std::array<std::uint8_t, 65536> ram{};
    for (std::size_t i = 0; i < prg_bytes; ++i) {
        const std::uint16_t addr = static_cast<std::uint16_t>(0x8000 + (i % 0x8000));
        ram[addr] = rom[prg_offset + i];
    }
    if (prg_banks == 1) {
        // mirror 16 KB PRG into $C000-$FFFF
        for (std::size_t i = 0; i < 16384; ++i) {
            ram[0xC000 + i] = rom[prg_offset + i];
        }
    }

    CPU6502 cpu(
        [&](std::uint16_t addr) -> std::uint8_t {
            if (addr < 0x2000) {
                return ram[addr & 0x07FF];
            }
            return ram[addr];
        },
        [&](std::uint16_t addr, std::uint8_t data) {
            if (addr < 0x2000) {
                ram[addr & 0x07FF] = data;
            } else if (addr >= 0x6000 && addr < 0x8000) {
                ram[addr] = data;
            }
        }
    );

    cpu.reset();
    // nestest automation entry point
    cpu.pc = 0xC000;

    for (int step_idx = 0; step_idx < max_steps; ++step_idx) {
        const std::uint16_t pc_before = cpu.pc;
        const std::uint8_t op = ram[pc_before];
        const std::uint8_t b1 = ram[static_cast<std::uint16_t>(pc_before + 1)];
        const std::uint8_t b2 = ram[static_cast<std::uint16_t>(pc_before + 2)];

        std::cout << hex_u16(pc_before) << "  "
                  << hex_byte(op) << ' ' << hex_byte(b1) << ' ' << hex_byte(b2) << "  "
                  << "A:" << hex_byte(cpu.a) << ' '
                  << "X:" << hex_byte(cpu.x) << ' '
                  << "Y:" << hex_byte(cpu.y) << ' '
                  << "P:" << hex_byte(cpu.status) << ' '
                  << "SP:" << hex_byte(cpu.sp) << ' '
                  << "CYC:" << cpu.total_cycles << '\n';

        cpu.step();

        // bail out on BRK trap
        if (op == 0x00) {
            break;
        }
    }

    return 0;
}