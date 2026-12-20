#include "CPU6502.hpp"
#include <utility>

namespace {
// Stack sits at page 1 ($0100-$01FF); hardware vectors live at the top of memory.
constexpr std::uint16_t kStackBase = 0x0100;
constexpr std::uint16_t kNmiVector = 0xFFFA;
constexpr std::uint16_t kResetVector = 0xFFFC;
constexpr std::uint16_t kIrqVector = 0xFFFE;

// Branches add 1 cycle when taken, plus 1 more if the target lands on a different page.
std::uint8_t branch_if(bool condition, std::uint16_t addr_rel, std::uint16_t& pc) {
    if (!condition) {
        return 0;
    }

    const std::uint16_t target = static_cast<std::uint16_t>(pc + addr_rel);
    const std::uint8_t page_cross = ((target & 0xFF00U) != (pc & 0xFF00U)) ? 1 : 0;
    pc = target;
    return static_cast<std::uint8_t>(1 + page_cross);
}
} // namespace

// Default every slot to NOP first so bad ROM bytes don't dereference null pointers.
const std::array<CPU6502::Instruction, 256> CPU6502::lookup_ = []() {
    std::array<Instruction, 256> table{};

    // Baseline official ops we brought up first for the trace runner.
    table[0x00] = {"BRK", &CPU6502::addr_imp, &CPU6502::op_brk, 7};
    table[0x40] = {"RTI", &CPU6502::addr_imp, &CPU6502::op_rti, 6};
    table[0x4C] = {"JMP", &CPU6502::addr_abs, &CPU6502::op_jmp, 3};
    table[0x60] = {"RTS", &CPU6502::addr_imp, &CPU6502::op_rts, 6};
    table[0x69] = {"ADC", &CPU6502::addr_imm, &CPU6502::op_adc, 2};
    table[0x6C] = {"JMP", &CPU6502::addr_ind, &CPU6502::op_jmp, 5};
    table[0x85] = {"STA", &CPU6502::addr_zp0, &CPU6502::op_sta, 3};
    table[0x86] = {"STX", &CPU6502::addr_zp0, &CPU6502::op_stx, 3};
    table[0x8C] = {"STY", &CPU6502::addr_abs, &CPU6502::op_sty, 4};
    table[0x8D] = {"STA", &CPU6502::addr_abs, &CPU6502::op_sta, 4};
    table[0x95] = {"STA", &CPU6502::addr_zpx, &CPU6502::op_sta, 4};
    table[0x9D] = {"STA", &CPU6502::addr_abx, &CPU6502::op_sta, 5};
    table[0x99] = {"STA", &CPU6502::addr_aby, &CPU6502::op_sta, 5};
    table[0xA0] = {"LDY", &CPU6502::addr_imm, &CPU6502::op_ldy, 2};
    table[0xA2] = {"LDX", &CPU6502::addr_imm, &CPU6502::op_ldx, 2};
    table[0xA5] = {"LDA", &CPU6502::addr_zp0, &CPU6502::op_lda, 3};
    table[0xA9] = {"LDA", &CPU6502::addr_imm, &CPU6502::op_lda, 2};
    table[0xAD] = {"LDA", &CPU6502::addr_abs, &CPU6502::op_lda, 4};
    table[0xB5] = {"LDA", &CPU6502::addr_zpx, &CPU6502::op_lda, 4};
    table[0xB9] = {"LDA", &CPU6502::addr_aby, &CPU6502::op_lda, 4};
    table[0xBD] = {"LDA", &CPU6502::addr_abx, &CPU6502::op_lda, 4};
    table[0x20] = {"JSR", &CPU6502::addr_abs, &CPU6502::op_jsr, 6};
    table[0xE9] = {"SBC", &CPU6502::addr_imm, &CPU6502::op_sbc, 2};
    table[0xEA] = {"NOP", &CPU6502::addr_imp, &CPU6502::op_nop, 2};

    // Branches
    table[0x10] = {"BPL", &CPU6502::addr_rel, &CPU6502::op_bpl, 2};
    table[0x30] = {"BMI", &CPU6502::addr_rel, &CPU6502::op_bmi, 2};
    table[0x50] = {"BVC", &CPU6502::addr_rel, &CPU6502::op_bvc, 2};
    table[0x70] = {"BVS", &CPU6502::addr_rel, &CPU6502::op_bvs, 2};
    table[0x90] = {"BCC", &CPU6502::addr_rel, &CPU6502::op_bcc, 2};
    table[0xB0] = {"BCS", &CPU6502::addr_rel, &CPU6502::op_bcs, 2};
    table[0xD0] = {"BNE", &CPU6502::addr_rel, &CPU6502::op_bne, 2};
    table[0xF0] = {"BEQ", &CPU6502::addr_rel, &CPU6502::op_beq, 2};

    // Logic & BIT
    table[0x01] = {"ORA", &CPU6502::addr_izx, &CPU6502::op_ora, 6};
    table[0x05] = {"ORA", &CPU6502::addr_zp0, &CPU6502::op_ora, 3};
    table[0x09] = {"ORA", &CPU6502::addr_imm, &CPU6502::op_ora, 2};
    table[0x0D] = {"ORA", &CPU6502::addr_abs, &CPU6502::op_ora, 4};
    table[0x11] = {"ORA", &CPU6502::addr_izy, &CPU6502::op_ora, 5};
    table[0x15] = {"ORA", &CPU6502::addr_zpx, &CPU6502::op_ora, 4};
    table[0x19] = {"ORA", &CPU6502::addr_aby, &CPU6502::op_ora, 4};
    table[0x1D] = {"ORA", &CPU6502::addr_abx, &CPU6502::op_ora, 4};

    table[0x21] = {"AND", &CPU6502::addr_izx, &CPU6502::op_and, 6};
    table[0x25] = {"AND", &CPU6502::addr_zp0, &CPU6502::op_and, 3};
    table[0x29] = {"AND", &CPU6502::addr_imm, &CPU6502::op_and, 2};
    table[0x2D] = {"AND", &CPU6502::addr_abs, &CPU6502::op_and, 4};
    table[0x31] = {"AND", &CPU6502::addr_izy, &CPU6502::op_and, 5};
    table[0x35] = {"AND", &CPU6502::addr_zpx, &CPU6502::op_and, 4};
    table[0x39] = {"AND", &CPU6502::addr_aby, &CPU6502::op_and, 4};
    table[0x3D] = {"AND", &CPU6502::addr_abx, &CPU6502::op_and, 4};

    table[0x41] = {"EOR", &CPU6502::addr_izx, &CPU6502::op_eor, 6};
    table[0x45] = {"EOR", &CPU6502::addr_zp0, &CPU6502::op_eor, 3};
    table[0x49] = {"EOR", &CPU6502::addr_imm, &CPU6502::op_eor, 2};
    table[0x4D] = {"EOR", &CPU6502::addr_abs, &CPU6502::op_eor, 4};
    table[0x51] = {"EOR", &CPU6502::addr_izy, &CPU6502::op_eor, 5};
    table[0x55] = {"EOR", &CPU6502::addr_zpx, &CPU6502::op_eor, 4};
    table[0x59] = {"EOR", &CPU6502::addr_aby, &CPU6502::op_eor, 4};
    table[0x5D] = {"EOR", &CPU6502::addr_abx, &CPU6502::op_eor, 4};

    table[0x24] = {"BIT", &CPU6502::addr_zp0, &CPU6502::op_bit, 3};
    table[0x2C] = {"BIT", &CPU6502::addr_abs, &CPU6502::op_bit, 4};

    // Shifts & rotates
    table[0x06] = {"ASL", &CPU6502::addr_zp0, &CPU6502::op_asl, 5};
    table[0x0A] = {"ASL", &CPU6502::addr_acc, &CPU6502::op_asl, 2};
    table[0x0E] = {"ASL", &CPU6502::addr_abs, &CPU6502::op_asl, 6};
    table[0x16] = {"ASL", &CPU6502::addr_zpx, &CPU6502::op_asl, 6};
    table[0x1E] = {"ASL", &CPU6502::addr_abx, &CPU6502::op_asl, 7};

    table[0x26] = {"ROL", &CPU6502::addr_zp0, &CPU6502::op_rol, 5};
    table[0x2A] = {"ROL", &CPU6502::addr_acc, &CPU6502::op_rol, 2};
    table[0x2E] = {"ROL", &CPU6502::addr_abs, &CPU6502::op_rol, 6};
    table[0x36] = {"ROL", &CPU6502::addr_zpx, &CPU6502::op_rol, 6};
    table[0x3E] = {"ROL", &CPU6502::addr_abx, &CPU6502::op_rol, 7};

    table[0x46] = {"LSR", &CPU6502::addr_zp0, &CPU6502::op_lsr, 5};
    table[0x4A] = {"LSR", &CPU6502::addr_acc, &CPU6502::op_lsr, 2};
    table[0x4E] = {"LSR", &CPU6502::addr_abs, &CPU6502::op_lsr, 6};
    table[0x56] = {"LSR", &CPU6502::addr_zpx, &CPU6502::op_lsr, 6};
    table[0x5E] = {"LSR", &CPU6502::addr_abx, &CPU6502::op_lsr, 7};

    table[0x66] = {"ROR", &CPU6502::addr_zp0, &CPU6502::op_ror, 5};
    table[0x6A] = {"ROR", &CPU6502::addr_acc, &CPU6502::op_ror, 2};
    table[0x6E] = {"ROR", &CPU6502::addr_abs, &CPU6502::op_ror, 6};
    table[0x76] = {"ROR", &CPU6502::addr_zpx, &CPU6502::op_ror, 6};
    table[0x7E] = {"ROR", &CPU6502::addr_abx, &CPU6502::op_ror, 7};

    // Compares
    table[0xC1] = {"CMP", &CPU6502::addr_izx, &CPU6502::op_cmp, 6};
    table[0xC5] = {"CMP", &CPU6502::addr_zp0, &CPU6502::op_cmp, 3};
    table[0xC9] = {"CMP", &CPU6502::addr_imm, &CPU6502::op_cmp, 2};
    table[0xCD] = {"CMP", &CPU6502::addr_abs, &CPU6502::op_cmp, 4};
    table[0xD1] = {"CMP", &CPU6502::addr_izy, &CPU6502::op_cmp, 5};
    table[0xD5] = {"CMP", &CPU6502::addr_zpx, &CPU6502::op_cmp, 4};
    table[0xD9] = {"CMP", &CPU6502::addr_aby, &CPU6502::op_cmp, 4};
    table[0xDD] = {"CMP", &CPU6502::addr_abx, &CPU6502::op_cmp, 4};

    table[0xE0] = {"CPX", &CPU6502::addr_imm, &CPU6502::op_cpx, 2};
    table[0xE4] = {"CPX", &CPU6502::addr_zp0, &CPU6502::op_cpx, 3};
    table[0xEC] = {"CPX", &CPU6502::addr_abs, &CPU6502::op_cpx, 4};

    table[0xC0] = {"CPY", &CPU6502::addr_imm, &CPU6502::op_cpy, 2};
    table[0xC4] = {"CPY", &CPU6502::addr_zp0, &CPU6502::op_cpy, 3};
    table[0xCC] = {"CPY", &CPU6502::addr_abs, &CPU6502::op_cpy, 4};

    // Increments & decrements
    table[0xC6] = {"DEC", &CPU6502::addr_zp0, &CPU6502::op_dec, 5};
    table[0xCE] = {"DEC", &CPU6502::addr_abs, &CPU6502::op_dec, 6};
    table[0xD6] = {"DEC", &CPU6502::addr_zpx, &CPU6502::op_dec, 6};
    table[0xDE] = {"DEC", &CPU6502::addr_abx, &CPU6502::op_dec, 7};

    table[0xE6] = {"INC", &CPU6502::addr_zp0, &CPU6502::op_inc, 5};
    table[0xEE] = {"INC", &CPU6502::addr_abs, &CPU6502::op_inc, 6};
    table[0xF6] = {"INC", &CPU6502::addr_zpx, &CPU6502::op_inc, 6};
    table[0xFE] = {"INC", &CPU6502::addr_abx, &CPU6502::op_inc, 7};

    table[0x88] = {"DEY", &CPU6502::addr_imp, &CPU6502::op_dey, 2};
    table[0xC8] = {"INY", &CPU6502::addr_imp, &CPU6502::op_iny, 2};
    table[0xCA] = {"DEX", &CPU6502::addr_imp, &CPU6502::op_dex, 2};
    table[0xE8] = {"INX", &CPU6502::addr_imp, &CPU6502::op_inx, 2};

    // Transfers & stack
    table[0x08] = {"PHP", &CPU6502::addr_imp, &CPU6502::op_php, 3};
    table[0x28] = {"PLP", &CPU6502::addr_imp, &CPU6502::op_plp, 4};
    table[0x48] = {"PHA", &CPU6502::addr_imp, &CPU6502::op_pha, 3};
    table[0x68] = {"PLA", &CPU6502::addr_imp, &CPU6502::op_pla, 4};
    table[0x8A] = {"TXA", &CPU6502::addr_imp, &CPU6502::op_txa, 2};
    table[0x98] = {"TYA", &CPU6502::addr_imp, &CPU6502::op_tya, 2};
    table[0x9A] = {"TXS", &CPU6502::addr_imp, &CPU6502::op_txs, 2};
    table[0xA8] = {"TAY", &CPU6502::addr_imp, &CPU6502::op_tay, 2};
    table[0xAA] = {"TAX", &CPU6502::addr_imp, &CPU6502::op_tax, 2};
    table[0xBA] = {"TSX", &CPU6502::addr_imp, &CPU6502::op_tsx, 2};

    // Flags
    table[0x18] = {"CLC", &CPU6502::addr_imp, &CPU6502::op_clc, 2};
    table[0x38] = {"SEC", &CPU6502::addr_imp, &CPU6502::op_sec, 2};
    table[0x58] = {"CLI", &CPU6502::addr_imp, &CPU6502::op_cli, 2};
    table[0x78] = {"SEI", &CPU6502::addr_imp, &CPU6502::op_sei, 2};
    table[0xB8] = {"CLV", &CPU6502::addr_imp, &CPU6502::op_clv, 2};
    table[0xD8] = {"CLD", &CPU6502::addr_imp, &CPU6502::op_cld, 2};
    table[0xF8] = {"SED", &CPU6502::addr_imp, &CPU6502::op_sed, 2};

    // Rest of the official modes for ADC, SBC, LDA, LDX, LDY, STX, STY.
    table[0x61] = {"ADC", &CPU6502::addr_izx, &CPU6502::op_adc, 6};
    table[0x65] = {"ADC", &CPU6502::addr_zp0, &CPU6502::op_adc, 3};
    table[0x6D] = {"ADC", &CPU6502::addr_abs, &CPU6502::op_adc, 4};
    table[0x71] = {"ADC", &CPU6502::addr_izy, &CPU6502::op_adc, 5};
    table[0x75] = {"ADC", &CPU6502::addr_zpx, &CPU6502::op_adc, 4};
    table[0x79] = {"ADC", &CPU6502::addr_aby, &CPU6502::op_adc, 4};
    table[0x7D] = {"ADC", &CPU6502::addr_abx, &CPU6502::op_adc, 4};

    table[0xE1] = {"SBC", &CPU6502::addr_izx, &CPU6502::op_sbc, 6};
    table[0xE5] = {"SBC", &CPU6502::addr_zp0, &CPU6502::op_sbc, 3};
    table[0xED] = {"SBC", &CPU6502::addr_abs, &CPU6502::op_sbc, 4};
    table[0xF1] = {"SBC", &CPU6502::addr_izy, &CPU6502::op_sbc, 5};
    table[0xF5] = {"SBC", &CPU6502::addr_zpx, &CPU6502::op_sbc, 4};
    table[0xF9] = {"SBC", &CPU6502::addr_aby, &CPU6502::op_sbc, 4};
    table[0xFD] = {"SBC", &CPU6502::addr_abx, &CPU6502::op_sbc, 4};
    table[0xEB] = {"SBC", &CPU6502::addr_imm, &CPU6502::op_sbc, 2}; // Undocumented SBC #$imm

    table[0xA1] = {"LDA", &CPU6502::addr_izx, &CPU6502::op_lda, 6};
    table[0xB1] = {"LDA", &CPU6502::addr_izy, &CPU6502::op_lda, 5};
    table[0xA6] = {"LDX", &CPU6502::addr_zp0, &CPU6502::op_ldx, 3};
    table[0xAE] = {"LDX", &CPU6502::addr_abs, &CPU6502::op_ldx, 4};
    table[0xB6] = {"LDX", &CPU6502::addr_zpy, &CPU6502::op_ldx, 4};
    table[0xBE] = {"LDX", &CPU6502::addr_aby, &CPU6502::op_ldx, 4};

    table[0xA4] = {"LDY", &CPU6502::addr_zp0, &CPU6502::op_ldy, 3};
    table[0xAC] = {"LDY", &CPU6502::addr_abs, &CPU6502::op_ldy, 4};
    table[0xB4] = {"LDY", &CPU6502::addr_zpx, &CPU6502::op_ldy, 4};
    table[0xBC] = {"LDY", &CPU6502::addr_abx, &CPU6502::op_ldy, 4};

    table[0x81] = {"STA", &CPU6502::addr_izx, &CPU6502::op_sta, 6};
    table[0x91] = {"STA", &CPU6502::addr_izy, &CPU6502::op_sta, 6};
    table[0x8E] = {"STX", &CPU6502::addr_abs, &CPU6502::op_stx, 4};
    table[0x96] = {"STX", &CPU6502::addr_zpy, &CPU6502::op_stx, 4};
    table[0x84] = {"STY", &CPU6502::addr_zp0, &CPU6502::op_sty, 3};
    table[0x94] = {"STY", &CPU6502::addr_zpx, &CPU6502::op_sty, 4};

    // Undocumented NOPs needed for nestest
    // 1-byte implied (0xEA is already mapped above)
    for (std::uint16_t op : {0x1A, 0x3A, 0x5A, 0x7A, 0xDA, 0xFA}) {
        table[op] = {"NOP", &CPU6502::addr_imp, &CPU6502::op_nop, 2};
    }

    // 2-byte immediate
    for (std::uint16_t op : {0x80, 0x82, 0x89, 0xC2, 0xE2}) {
        table[op] = {"NOP", &CPU6502::addr_imm, &CPU6502::op_nop, 2};
    }

    // 2-byte zero-page
    for (std::uint16_t op : {0x04, 0x44, 0x64}) {
        table[op] = {"NOP", &CPU6502::addr_zp0, &CPU6502::op_nop, 3};
    }

    // 2-byte zero-page,X
    for (std::uint16_t op : {0x14, 0x34, 0x54, 0x74, 0xD4, 0xF4}) {
        table[op] = {"NOP", &CPU6502::addr_zpx, &CPU6502::op_nop, 4};
    }

    // 3-byte absolute
    table[0x0C] = {"NOP", &CPU6502::addr_abs, &CPU6502::op_nop, 4};

    // 3-byte absolute,X
    for (std::uint16_t op : {0x1C, 0x3C, 0x5C, 0x7C, 0xDC, 0xFC}) {
        table[op] = {"NOP", &CPU6502::addr_abx, &CPU6502::op_nop, 4};
    }

    // Undocumented combo ops (nestest checks these too)
    // LAX: load mem into both A and X
    table[0xA3] = {"LAX", &CPU6502::addr_izx, &CPU6502::op_lax, 6};
    table[0xA7] = {"LAX", &CPU6502::addr_zp0, &CPU6502::op_lax, 3};
    table[0xAF] = {"LAX", &CPU6502::addr_abs, &CPU6502::op_lax, 4};
    table[0xB3] = {"LAX", &CPU6502::addr_izy, &CPU6502::op_lax, 5};
    table[0xB7] = {"LAX", &CPU6502::addr_zpy, &CPU6502::op_lax, 4};
    table[0xBF] = {"LAX", &CPU6502::addr_aby, &CPU6502::op_lax, 4};

    // SAX: store (A & X) without touching flags
    table[0x83] = {"SAX", &CPU6502::addr_izx, &CPU6502::op_sax, 6};
    table[0x87] = {"SAX", &CPU6502::addr_zp0, &CPU6502::op_sax, 3};
    table[0x8F] = {"SAX", &CPU6502::addr_abs, &CPU6502::op_sax, 4};
    table[0x97] = {"SAX", &CPU6502::addr_zpy, &CPU6502::op_sax, 4};

    // DCP: DEC mem, then CMP with A
    table[0xC3] = {"DCP", &CPU6502::addr_izx, &CPU6502::op_dcp, 8};
    table[0xC7] = {"DCP", &CPU6502::addr_zp0, &CPU6502::op_dcp, 5};
    table[0xCF] = {"DCP", &CPU6502::addr_abs, &CPU6502::op_dcp, 6};
    table[0xD3] = {"DCP", &CPU6502::addr_izy, &CPU6502::op_dcp, 8};
    table[0xD7] = {"DCP", &CPU6502::addr_zpx, &CPU6502::op_dcp, 6};
    table[0xDB] = {"DCP", &CPU6502::addr_aby, &CPU6502::op_dcp, 7};
    table[0xDF] = {"DCP", &CPU6502::addr_abx, &CPU6502::op_dcp, 7};

    // ISB: INC mem, then SBC with A
    table[0xE3] = {"ISB", &CPU6502::addr_izx, &CPU6502::op_isb, 8};
    table[0xE7] = {"ISB", &CPU6502::addr_zp0, &CPU6502::op_isb, 5};
    table[0xEF] = {"ISB", &CPU6502::addr_abs, &CPU6502::op_isb, 6};
    table[0xF3] = {"ISB", &CPU6502::addr_izy, &CPU6502::op_isb, 8};
    table[0xF7] = {"ISB", &CPU6502::addr_zpx, &CPU6502::op_isb, 6};
    table[0xFB] = {"ISB", &CPU6502::addr_aby, &CPU6502::op_isb, 7};
    table[0xFF] = {"ISB", &CPU6502::addr_abx, &CPU6502::op_isb, 7};

    // SLO: ASL mem, then ORA with A
    table[0x03] = {"SLO", &CPU6502::addr_izx, &CPU6502::op_slo, 8};
    table[0x07] = {"SLO", &CPU6502::addr_zp0, &CPU6502::op_slo, 5};
    table[0x0F] = {"SLO", &CPU6502::addr_abs, &CPU6502::op_slo, 6};
    table[0x13] = {"SLO", &CPU6502::addr_izy, &CPU6502::op_slo, 8};
    table[0x17] = {"SLO", &CPU6502::addr_zpx, &CPU6502::op_slo, 6};
    table[0x1B] = {"SLO", &CPU6502::addr_aby, &CPU6502::op_slo, 7};
    table[0x1F] = {"SLO", &CPU6502::addr_abx, &CPU6502::op_slo, 7};

    // RLA: ROL mem, then AND with A
    table[0x23] = {"RLA", &CPU6502::addr_izx, &CPU6502::op_rla, 8};
    table[0x27] = {"RLA", &CPU6502::addr_zp0, &CPU6502::op_rla, 5};
    table[0x2F] = {"RLA", &CPU6502::addr_abs, &CPU6502::op_rla, 6};
    table[0x33] = {"RLA", &CPU6502::addr_izy, &CPU6502::op_rla, 8};
    table[0x37] = {"RLA", &CPU6502::addr_zpx, &CPU6502::op_rla, 6};
    table[0x3B] = {"RLA", &CPU6502::addr_aby, &CPU6502::op_rla, 7};
    table[0x3F] = {"RLA", &CPU6502::addr_abx, &CPU6502::op_rla, 7};

    // SRE: LSR mem, then EOR with A
    table[0x43] = {"SRE", &CPU6502::addr_izx, &CPU6502::op_sre, 8};
    table[0x47] = {"SRE", &CPU6502::addr_zp0, &CPU6502::op_sre, 5};
    table[0x4F] = {"SRE", &CPU6502::addr_abs, &CPU6502::op_sre, 6};
    table[0x53] = {"SRE", &CPU6502::addr_izy, &CPU6502::op_sre, 8};
    table[0x57] = {"SRE", &CPU6502::addr_zpx, &CPU6502::op_sre, 6};
    table[0x5B] = {"SRE", &CPU6502::addr_aby, &CPU6502::op_sre, 7};
    table[0x5F] = {"SRE", &CPU6502::addr_abx, &CPU6502::op_sre, 7};

    // RRA: ROR mem, then ADC with A
    table[0x63] = {"RRA", &CPU6502::addr_izx, &CPU6502::op_rra, 8};
    table[0x67] = {"RRA", &CPU6502::addr_zp0, &CPU6502::op_rra, 5};
    table[0x6F] = {"RRA", &CPU6502::addr_abs, &CPU6502::op_rra, 6};
    table[0x73] = {"RRA", &CPU6502::addr_izy, &CPU6502::op_rra, 8};
    table[0x77] = {"RRA", &CPU6502::addr_zpx, &CPU6502::op_rra, 6};
    table[0x7B] = {"RRA", &CPU6502::addr_aby, &CPU6502::op_rra, 7};
    table[0x7F] = {"RRA", &CPU6502::addr_abx, &CPU6502::op_rra, 7};

    return table;
}();

CPU6502::CPU6502(BusReadFn read_fn, BusWriteFn write_fn)
    : bus_read_(std::move(read_fn)), bus_write_(std::move(write_fn)) {}

std::uint8_t CPU6502::read(std::uint16_t addr) const {
    return bus_read_ ? bus_read_(addr) : 0;
}

void CPU6502::write(std::uint16_t addr, std::uint8_t data) const {
    if (bus_write_) {
        bus_write_(addr, data);
    }
}

void CPU6502::set_flag(StatusFlag flag, bool enabled) {
    if (enabled) {
        status |= flag;
    } else {
        status &= static_cast<std::uint8_t>(~flag);
    }
}

bool CPU6502::get_flag(StatusFlag flag) const {
    return (status & flag) != 0;
}

// Stack grows downward from $01FF; SP points to the next free slot.
void CPU6502::push_byte(std::uint8_t value) {
    write(static_cast<std::uint16_t>(kStackBase + sp), value);
    sp = static_cast<std::uint8_t>(sp - 1);
}

std::uint8_t CPU6502::pull_byte() {
    sp = static_cast<std::uint8_t>(sp + 1);
    return read(static_cast<std::uint16_t>(kStackBase + sp));
}

void CPU6502::push_u16(std::uint16_t value) {
    push_byte(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    push_byte(static_cast<std::uint8_t>(value & 0xFF));
}

std::uint16_t CPU6502::pull_u16() {
    const std::uint16_t lo = pull_byte();
    const std::uint16_t hi = pull_byte();
    return static_cast<std::uint16_t>((hi << 8) | lo);
}

void CPU6502::reset() {
    a = 0;
    x = 0;
    y = 0;
    sp = 0xFD;
    status = Unused | Interrupt;

    const std::uint16_t lo = read(kResetVector);
    const std::uint16_t hi = read(static_cast<std::uint16_t>(kResetVector + 1));
    pc = static_cast<std::uint16_t>((hi << 8) | lo);

    addr_abs_ = 0;
    addr_rel_ = 0;
    accumulator_mode_ = false;
    nmi_pending_ = false;
    irq_pending_ = false;
    irq_line_ = false;
    stall_cycles_ = 0;
    total_cycles = 0;
}

void CPU6502::nmi() {
    nmi_pending_ = true;
}

void CPU6502::irq() {
    irq_pending_ = true;
}

void CPU6502::set_irq_line(bool asserted) {
    irq_line_ = asserted;
}

void CPU6502::add_stall_cycles(std::uint8_t cycles) {
    stall_cycles_ = static_cast<std::uint8_t>(stall_cycles_ + cycles);
}

void CPU6502::service_interrupt(std::uint16_t vector, bool set_break_flag) {
    push_u16(pc);

    // Fix B/U in the pushed copy only so PLP/RTI and traces match hardware.
    std::uint8_t stacked_status = static_cast<std::uint8_t>(status | Unused);
    if (set_break_flag) {
        stacked_status |= Break;
    } else {
        stacked_status &= static_cast<std::uint8_t>(~Break);
    }
    push_byte(stacked_status);

    set_flag(Interrupt, true);

    const std::uint16_t lo = read(vector);
    const std::uint16_t hi = read(static_cast<std::uint16_t>(vector + 1));
    pc = static_cast<std::uint16_t>((hi << 8) | lo);
}

std::uint8_t CPU6502::step() {
    // Burn DMA/stall cycles before touching PC so bus timing stays lined up.
    if (stall_cycles_ > 0) {
        const std::uint8_t stalled = stall_cycles_;
        stall_cycles_ = 0;
        total_cycles += stalled;
        return stalled;
    }

    if (nmi_pending_) {
        nmi_pending_ = false;
        service_interrupt(kNmiVector, false);
        total_cycles += 7;
        return 7;
    }

    if ((irq_pending_ || irq_line_) && !get_flag(Interrupt)) {
        irq_pending_ = false;
        service_interrupt(kIrqVector, false);
        total_cycles += 7;
        return 7;
    }

    const std::uint8_t opcode = read(pc++);
    const Instruction& inst = lookup_[opcode];

    accumulator_mode_ = false;
    const std::uint8_t addr_penalty = (this->*(inst.addr_mode))();
    const std::uint8_t op_penalty = (this->*(inst.operate))();

    // Stores don't get an extra page-cross read cycle on top of their table cost.
    const bool is_store =
        (inst.operate == &CPU6502::op_sta) ||
        (inst.operate == &CPU6502::op_stx) ||
        (inst.operate == &CPU6502::op_sty) ||
        (inst.operate == &CPU6502::op_sax);

    const std::uint8_t extra = is_store ? op_penalty : static_cast<std::uint8_t>(addr_penalty + op_penalty);
    const std::uint8_t elapsed = static_cast<std::uint8_t>(inst.cycles + extra);
    total_cycles += elapsed;
    return elapsed;
}

std::uint8_t CPU6502::addr_imp() {
    return 0;
}

std::uint8_t CPU6502::addr_acc() {
    accumulator_mode_ = true;
    return 0;
}

std::uint8_t CPU6502::addr_imm() {
    addr_abs_ = pc++;
    return 0;
}

std::uint8_t CPU6502::addr_zp0() {
    addr_abs_ = read(pc++);
    addr_abs_ &= 0x00FF;
    return 0;
}

std::uint8_t CPU6502::addr_zpx() {
    addr_abs_ = static_cast<std::uint16_t>((read(pc++) + x) & 0x00FF);
    return 0;
}

std::uint8_t CPU6502::addr_zpy() {
    addr_abs_ = static_cast<std::uint16_t>((read(pc++) + y) & 0x00FF);
    return 0;
}

std::uint8_t CPU6502::addr_rel() {
    addr_rel_ = read(pc++);
    if (addr_rel_ & 0x80) {
        addr_rel_ |= 0xFF00;
    }
    return 0;
}

std::uint8_t CPU6502::addr_abs() {
    const std::uint16_t lo = read(pc++);
    const std::uint16_t hi = read(pc++);
    addr_abs_ = static_cast<std::uint16_t>((hi << 8) | lo);
    return 0;
}

std::uint8_t CPU6502::addr_abx() {
    const std::uint16_t lo = read(pc++);
    const std::uint16_t hi = read(pc++);
    const std::uint16_t base = static_cast<std::uint16_t>((hi << 8) | lo);
    addr_abs_ = static_cast<std::uint16_t>(base + x);
    return ((addr_abs_ & 0xFF00) != (base & 0xFF00)) ? 1 : 0;
}

std::uint8_t CPU6502::addr_aby() {
    const std::uint16_t lo = read(pc++);
    const std::uint16_t hi = read(pc++);
    const std::uint16_t base = static_cast<std::uint16_t>((hi << 8) | lo);
    addr_abs_ = static_cast<std::uint16_t>(base + y);
    return ((addr_abs_ & 0xFF00) != (base & 0xFF00)) ? 1 : 0;
}

std::uint8_t CPU6502::addr_ind() {
    const std::uint16_t ptr_lo = read(pc++);
    const std::uint16_t ptr_hi = read(pc++);
    const std::uint16_t ptr = static_cast<std::uint16_t>((ptr_hi << 8) | ptr_lo);

    // 6502 bug: JMP ($xxFF) grabs the high byte from $xx00 instead of crossing the page.
    if (ptr_lo == 0x00FF) {
        addr_abs_ = static_cast<std::uint16_t>((read(ptr & 0xFF00) << 8) | read(ptr));
    } else {
        addr_abs_ = static_cast<std::uint16_t>((read(static_cast<std::uint16_t>(ptr + 1)) << 8) | read(ptr));
    }
    return 0;
}

std::uint8_t CPU6502::addr_izx() {
    const std::uint16_t t = read(pc++);
    const std::uint16_t lo = read(static_cast<std::uint16_t>((t + x) & 0x00FF));
    const std::uint16_t hi = read(static_cast<std::uint16_t>((t + x + 1) & 0x00FF));
    addr_abs_ = static_cast<std::uint16_t>((hi << 8) | lo);
    return 0;
}

std::uint8_t CPU6502::addr_izy() {
    const std::uint16_t t = read(pc++);
    const std::uint16_t lo = read(t & 0x00FF);
    const std::uint16_t hi = read(static_cast<std::uint16_t>((t + 1) & 0x00FF));
    const std::uint16_t base = static_cast<std::uint16_t>((hi << 8) | lo);
    addr_abs_ = static_cast<std::uint16_t>(base + y);
    return ((addr_abs_ & 0xFF00) != (base & 0xFF00)) ? 1 : 0;
}

std::uint8_t CPU6502::op_nop() {
    return 0;
}

std::uint8_t CPU6502::op_lda() {
    a = read(addr_abs_);
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_ldx() {
    x = read(addr_abs_);
    set_flag(Zero, x == 0);
    set_flag(Negative, (x & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_ldy() {
    y = read(addr_abs_);
    set_flag(Zero, y == 0);
    set_flag(Negative, (y & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_lax() {
    const std::uint8_t value = read(addr_abs_);
    a = value;
    x = value;
    set_flag(Zero, value == 0);
    set_flag(Negative, (value & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_sta() {
    write(addr_abs_, a);
    return 0;
}

std::uint8_t CPU6502::op_stx() {
    write(addr_abs_, x);
    return 0;
}

std::uint8_t CPU6502::op_sty() {
    write(addr_abs_, y);
    return 0;
}

std::uint8_t CPU6502::op_sax() {
    write(addr_abs_, static_cast<std::uint8_t>(a & x));
    return 0;
}

std::uint8_t CPU6502::op_adc() {
    const std::uint16_t fetched = read(addr_abs_);
    const std::uint16_t carry_in = get_flag(Carry) ? 1U : 0U;
    const std::uint16_t sum = static_cast<std::uint16_t>(a) + fetched + carry_in;

    set_flag(Carry, sum > 0xFFU);
    set_flag(Zero, (sum & 0x00FFU) == 0);

    const std::uint8_t result = static_cast<std::uint8_t>(sum & 0x00FFU);
    const std::uint8_t overflow = static_cast<std::uint8_t>(
        (~(static_cast<std::uint16_t>(a) ^ fetched) & (static_cast<std::uint16_t>(a) ^ sum)) & 0x0080U);
    set_flag(Overflow, overflow != 0);
    set_flag(Negative, (result & 0x80U) != 0);

    a = result;
    return 0;
}

// Same adder path as ADC, just inverting the fetched operand.
std::uint8_t CPU6502::op_sbc() {
    const std::uint16_t fetched = static_cast<std::uint16_t>(read(addr_abs_)) ^ 0x00FFU;
    const std::uint16_t carry_in = get_flag(Carry) ? 1U : 0U;
    const std::uint16_t sum = static_cast<std::uint16_t>(a) + fetched + carry_in;

    set_flag(Carry, sum > 0xFFU);
    set_flag(Zero, (sum & 0x00FFU) == 0);

    const std::uint8_t result = static_cast<std::uint8_t>(sum & 0x00FFU);
    const std::uint8_t overflow = static_cast<std::uint8_t>(
        (~(static_cast<std::uint16_t>(a) ^ fetched) & (static_cast<std::uint16_t>(a) ^ sum)) & 0x0080U);
    set_flag(Overflow, overflow != 0);
    set_flag(Negative, (result & 0x80U) != 0);

    a = result;
    return 0;
}

std::uint8_t CPU6502::op_jmp() {
    pc = addr_abs_;
    return 0;
}

std::uint8_t CPU6502::op_jsr() {
    // Push pc - 1 (last byte of JSR) so RTS + 1 lands on the next op.
    push_u16(static_cast<std::uint16_t>(pc - 1));
    pc = addr_abs_;
    return 0;
}

std::uint8_t CPU6502::op_rts() {
    pc = static_cast<std::uint16_t>(pull_u16() + 1);
    return 0;
}

std::uint8_t CPU6502::op_rti() {
    status = static_cast<std::uint8_t>((pull_byte() & ~Break) | Unused);
    pc = pull_u16();
    return 0;
}

std::uint8_t CPU6502::op_brk() {
    pc = static_cast<std::uint16_t>(pc + 1);
    service_interrupt(kIrqVector, true);
    return 0;
}

std::uint8_t CPU6502::op_and() {
    a &= read(addr_abs_);
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_ora() {
    a |= read(addr_abs_);
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_eor() {
    a ^= read(addr_abs_);
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_bit() {
    const std::uint8_t value = read(addr_abs_);
    set_flag(Zero, (a & value) == 0);
    set_flag(Overflow, (value & Overflow) != 0);
    set_flag(Negative, (value & Negative) != 0);
    return 0;
}

std::uint8_t CPU6502::op_cmp() {
    const std::uint8_t value = read(addr_abs_);
    const std::uint16_t diff = static_cast<std::uint16_t>(a) - value;
    set_flag(Carry, a >= value);
    set_flag(Zero, (diff & 0x00FF) == 0);
    set_flag(Negative, (diff & 0x0080) != 0);
    return 0;
}

std::uint8_t CPU6502::op_cpx() {
    const std::uint8_t value = read(addr_abs_);
    const std::uint16_t diff = static_cast<std::uint16_t>(x) - value;
    set_flag(Carry, x >= value);
    set_flag(Zero, (diff & 0x00FF) == 0);
    set_flag(Negative, (diff & 0x0080) != 0);
    return 0;
}

std::uint8_t CPU6502::op_cpy() {
    const std::uint8_t value = read(addr_abs_);
    const std::uint16_t diff = static_cast<std::uint16_t>(y) - value;
    set_flag(Carry, y >= value);
    set_flag(Zero, (diff & 0x00FF) == 0);
    set_flag(Negative, (diff & 0x0080) != 0);
    return 0;
}

std::uint8_t CPU6502::op_asl() {
    if (accumulator_mode_) {
        set_flag(Carry, (a & 0x80) != 0);
        a = static_cast<std::uint8_t>(a << 1);
        set_flag(Zero, a == 0);
        set_flag(Negative, (a & 0x80) != 0);
        return 0;
    }

    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t shifted = static_cast<std::uint8_t>(value << 1);
    set_flag(Carry, (value & 0x80) != 0);
    set_flag(Zero, shifted == 0);
    set_flag(Negative, (shifted & 0x80) != 0);
    write(addr_abs_, shifted);
    return 0;
}

// Combo op: ASL mem, then ORA with A.
std::uint8_t CPU6502::op_slo() {
    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t shifted = static_cast<std::uint8_t>(value << 1);
    set_flag(Carry, (value & 0x80) != 0);
    write(addr_abs_, shifted);

    a |= shifted;
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_lsr() {
    if (accumulator_mode_) {
        set_flag(Carry, (a & 0x01) != 0);
        a = static_cast<std::uint8_t>(a >> 1);
        set_flag(Zero, a == 0);
        set_flag(Negative, false);
        return 0;
    }

    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t shifted = static_cast<std::uint8_t>(value >> 1);
    set_flag(Carry, (value & 0x01) != 0);
    set_flag(Zero, shifted == 0);
    set_flag(Negative, false);
    write(addr_abs_, shifted);
    return 0;
}

// Combo op: LSR mem, then EOR with A.
std::uint8_t CPU6502::op_sre() {
    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t shifted = static_cast<std::uint8_t>(value >> 1);
    set_flag(Carry, (value & 0x01) != 0);
    write(addr_abs_, shifted);

    a ^= shifted;
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_rol() {
    const std::uint8_t carry_in = get_flag(Carry) ? 1U : 0U;
    if (accumulator_mode_) {
        set_flag(Carry, (a & 0x80) != 0);
        a = static_cast<std::uint8_t>((a << 1) | carry_in);
        set_flag(Zero, a == 0);
        set_flag(Negative, (a & 0x80) != 0);
        return 0;
    }

    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t rotated = static_cast<std::uint8_t>((value << 1) | carry_in);
    set_flag(Carry, (value & 0x80) != 0);
    set_flag(Zero, rotated == 0);
    set_flag(Negative, (rotated & 0x80) != 0);
    write(addr_abs_, rotated);
    return 0;
}

// Combo op: ROL mem, then AND with A.
std::uint8_t CPU6502::op_rla() {
    const std::uint8_t carry_in = get_flag(Carry) ? 1U : 0U;
    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t rotated = static_cast<std::uint8_t>((value << 1) | carry_in);
    set_flag(Carry, (value & 0x80) != 0);
    write(addr_abs_, rotated);

    a &= rotated;
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_ror() {
    const std::uint8_t carry_in = get_flag(Carry) ? 0x80U : 0U;
    if (accumulator_mode_) {
        set_flag(Carry, (a & 0x01) != 0);
        a = static_cast<std::uint8_t>((a >> 1) | carry_in);
        set_flag(Zero, a == 0);
        set_flag(Negative, (a & 0x80) != 0);
        return 0;
    }

    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t rotated = static_cast<std::uint8_t>((value >> 1) | carry_in);
    set_flag(Carry, (value & 0x01) != 0);
    set_flag(Zero, rotated == 0);
    set_flag(Negative, (rotated & 0x80) != 0);
    write(addr_abs_, rotated);
    return 0;
}

// Combo op: ROR mem, then ADC with A using the new carry out.
std::uint8_t CPU6502::op_rra() {
    const std::uint8_t carry_in = get_flag(Carry) ? 0x80U : 0U;
    const std::uint8_t value = read(addr_abs_);
    const std::uint8_t rotated = static_cast<std::uint8_t>((value >> 1) | carry_in);
    set_flag(Carry, (value & 0x01) != 0);
    write(addr_abs_, rotated);

    const std::uint16_t fetched = rotated;
    const std::uint16_t adc_carry_in = get_flag(Carry) ? 1U : 0U;
    const std::uint16_t sum = static_cast<std::uint16_t>(a) + fetched + adc_carry_in;

    set_flag(Carry, sum > 0xFFU);
    set_flag(Zero, (sum & 0x00FFU) == 0);

    const std::uint8_t result = static_cast<std::uint8_t>(sum & 0x00FFU);
    const std::uint8_t overflow = static_cast<std::uint8_t>(
        (~(static_cast<std::uint16_t>(a) ^ fetched) & (static_cast<std::uint16_t>(a) ^ sum)) & 0x0080U);
    set_flag(Overflow, overflow != 0);
    set_flag(Negative, (result & 0x80U) != 0);

    a = result;
    return 0;
}

std::uint8_t CPU6502::op_inc() {
    const std::uint8_t value = static_cast<std::uint8_t>(read(addr_abs_) + 1);
    write(addr_abs_, value);
    set_flag(Zero, value == 0);
    set_flag(Negative, (value & 0x80) != 0);
    return 0;
}

// Combo op: INC mem, then SBC with A.
std::uint8_t CPU6502::op_isb() {
    const std::uint8_t value = static_cast<std::uint8_t>(read(addr_abs_) + 1);
    write(addr_abs_, value);

    const std::uint16_t fetched = static_cast<std::uint16_t>(value) ^ 0x00FFU;
    const std::uint16_t carry_in = get_flag(Carry) ? 1U : 0U;
    const std::uint16_t sum = static_cast<std::uint16_t>(a) + fetched + carry_in;

    set_flag(Carry, sum > 0xFFU);
    set_flag(Zero, (sum & 0x00FFU) == 0);

    const std::uint8_t result = static_cast<std::uint8_t>(sum & 0x00FFU);
    const std::uint8_t overflow = static_cast<std::uint8_t>(
        (~(static_cast<std::uint16_t>(a) ^ fetched) & (static_cast<std::uint16_t>(a) ^ sum)) & 0x0080U);
    set_flag(Overflow, overflow != 0);
    set_flag(Negative, (result & 0x80U) != 0);

    a = result;
    return 0;
}

std::uint8_t CPU6502::op_dec() {
    const std::uint8_t value = static_cast<std::uint8_t>(read(addr_abs_) - 1);
    write(addr_abs_, value);
    set_flag(Zero, value == 0);
    set_flag(Negative, (value & 0x80) != 0);
    return 0;
}

// Combo op: DEC mem, then CMP with A.
std::uint8_t CPU6502::op_dcp() {
    const std::uint8_t value = static_cast<std::uint8_t>(read(addr_abs_) - 1);
    write(addr_abs_, value);

    const std::uint16_t diff = static_cast<std::uint16_t>(a) - value;
    set_flag(Carry, a >= value);
    set_flag(Zero, (diff & 0x00FF) == 0);
    set_flag(Negative, (diff & 0x0080) != 0);
    return 0;
}

std::uint8_t CPU6502::op_inx() {
    x = static_cast<std::uint8_t>(x + 1);
    set_flag(Zero, x == 0);
    set_flag(Negative, (x & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_iny() {
    y = static_cast<std::uint8_t>(y + 1);
    set_flag(Zero, y == 0);
    set_flag(Negative, (y & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_dex() {
    x = static_cast<std::uint8_t>(x - 1);
    set_flag(Zero, x == 0);
    set_flag(Negative, (x & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_dey() {
    y = static_cast<std::uint8_t>(y - 1);
    set_flag(Zero, y == 0);
    set_flag(Negative, (y & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_tax() {
    x = a;
    set_flag(Zero, x == 0);
    set_flag(Negative, (x & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_tay() {
    y = a;
    set_flag(Zero, y == 0);
    set_flag(Negative, (y & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_txa() {
    a = x;
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_tya() {
    a = y;
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_tsx() {
    x = sp;
    set_flag(Zero, x == 0);
    set_flag(Negative, (x & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_txs() {
    sp = x;
    return 0;
}

std::uint8_t CPU6502::op_pha() {
    push_byte(a);
    return 0;
}

std::uint8_t CPU6502::op_pla() {
    a = pull_byte();
    set_flag(Zero, a == 0);
    set_flag(Negative, (a & 0x80) != 0);
    return 0;
}

std::uint8_t CPU6502::op_php() {
    push_byte(static_cast<std::uint8_t>(status | Break | Unused));
    return 0;
}

std::uint8_t CPU6502::op_plp() {
    status = static_cast<std::uint8_t>((pull_byte() & ~Break) | Unused);
    return 0;
}

std::uint8_t CPU6502::op_clc() { set_flag(Carry, false); return 0; }
std::uint8_t CPU6502::op_sec() { set_flag(Carry, true); return 0; }
std::uint8_t CPU6502::op_cli() { set_flag(Interrupt, false); return 0; }
std::uint8_t CPU6502::op_sei() { set_flag(Interrupt, true); return 0; }
std::uint8_t CPU6502::op_clv() { set_flag(Overflow, false); return 0; }
std::uint8_t CPU6502::op_cld() { set_flag(Decimal, false); return 0; }
std::uint8_t CPU6502::op_sed() { set_flag(Decimal, true); return 0; }

std::uint8_t CPU6502::op_bcc() { return branch_if(!get_flag(Carry), addr_rel_, pc); }
std::uint8_t CPU6502::op_bcs() { return branch_if(get_flag(Carry), addr_rel_, pc); }
std::uint8_t CPU6502::op_beq() { return branch_if(get_flag(Zero), addr_rel_, pc); }
std::uint8_t CPU6502::op_bmi() { return branch_if(get_flag(Negative), addr_rel_, pc); }
std::uint8_t CPU6502::op_bne() { return branch_if(!get_flag(Zero), addr_rel_, pc); }
std::uint8_t CPU6502::op_bpl() { return branch_if(!get_flag(Negative), addr_rel_, pc); }
std::uint8_t CPU6502::op_bvc() { return branch_if(!get_flag(Overflow), addr_rel_, pc); }
std::uint8_t CPU6502::op_bvs() { return branch_if(get_flag(Overflow), addr_rel_, pc); }