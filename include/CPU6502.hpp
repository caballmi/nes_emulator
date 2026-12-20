#ifndef NES_CPU6502_HPP
#define NES_CPU6502_HPP

#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

// 2A03 CPU core (6502 without BCD). Uses bus callbacks so tests can mock memory.
class CPU6502 {
public:
    enum StatusFlag : std::uint8_t {
        Carry     = 1U << 0,
        Zero      = 1U << 1,
        Interrupt = 1U << 2,
        Decimal   = 1U << 3, // Stored for P/trace compatibility; 2A03 skips decimal mode.
        Break     = 1U << 4,
        Unused    = 1U << 5,
        Overflow  = 1U << 6,
        Negative  = 1U << 7,
    };

    using BusReadFn  = std::function<std::uint8_t(std::uint16_t addr)>;
    using BusWriteFn = std::function<void(std::uint16_t addr, std::uint8_t data)>;

    struct Instruction {
        using AddrModeFn  = std::uint8_t (CPU6502::*)();
        using OperationFn = std::uint8_t (CPU6502::*)();

        std::string_view mnemonic{"NOP"};
        AddrModeFn addr_mode{&CPU6502::addr_imp};
        OperationFn operate{&CPU6502::op_nop};
        std::uint8_t cycles{2};
    };

    CPU6502(BusReadFn read_fn, BusWriteFn write_fn);

    void reset();
    void nmi();
    void irq();              // Edge trigger for tests.
    void set_irq_line(bool); // Level hook for APU/mapper IRQs.
    void add_stall_cycles(std::uint8_t cycles); // DMC DMA stall injection.
    std::uint8_t step();     // Runs one op or interrupt; returns cycles spent.

    std::uint8_t a{0};
    std::uint8_t x{0};
    std::uint8_t y{0};
    std::uint8_t sp{0xFD};
    std::uint16_t pc{0};
    std::uint8_t status{Unused | Interrupt};
    std::uint64_t total_cycles{0};

private:
    BusReadFn bus_read_;
    BusWriteFn bus_write_;

    std::uint16_t addr_abs_{0};
    std::uint16_t addr_rel_{0};
    bool accumulator_mode_{false};
    bool nmi_pending_{false};
    bool irq_pending_{false};
    bool irq_line_{false};
    std::uint8_t stall_cycles_{0};

    // Unmapped slots stay NOP so stray bytes don't hit null pointers.
    static const std::array<Instruction, 256> lookup_;

    std::uint8_t read(std::uint16_t addr) const;
    void write(std::uint16_t addr, std::uint8_t data) const;
    void push_byte(std::uint8_t value);
    std::uint8_t pull_byte();
    void push_u16(std::uint16_t value);
    std::uint16_t pull_u16();
    void service_interrupt(std::uint16_t vector, bool set_break_flag);

    void set_flag(StatusFlag flag, bool enabled);
    bool get_flag(StatusFlag flag) const;

    // Indexed reads return 1 on a page cross.
    std::uint8_t addr_imp();
    std::uint8_t addr_acc();
    std::uint8_t addr_imm();
    std::uint8_t addr_zp0();
    std::uint8_t addr_zpx();
    std::uint8_t addr_zpy();
    std::uint8_t addr_rel();
    std::uint8_t addr_abs();
    std::uint8_t addr_abx();
    std::uint8_t addr_aby();
    std::uint8_t addr_ind();
    std::uint8_t addr_izx();
    std::uint8_t addr_izy();

    // Extra cycles returned by op handlers (stores/RMW/etc.).
    std::uint8_t op_nop();
    std::uint8_t op_lda();
    std::uint8_t op_ldx();
    std::uint8_t op_ldy();
    std::uint8_t op_lax();
    std::uint8_t op_sta();
    std::uint8_t op_stx();
    std::uint8_t op_sty();
    std::uint8_t op_sax();
    std::uint8_t op_adc();
    std::uint8_t op_sbc();
    std::uint8_t op_jmp();
    std::uint8_t op_jsr();
    std::uint8_t op_rts();
    std::uint8_t op_rti();
    std::uint8_t op_brk();

    // Logic, compares, shifts/rotates (includes unofficial combos).
    std::uint8_t op_and();
    std::uint8_t op_ora();
    std::uint8_t op_eor();
    std::uint8_t op_bit();
    std::uint8_t op_cmp();
    std::uint8_t op_cpx();
    std::uint8_t op_cpy();
    std::uint8_t op_asl();
    std::uint8_t op_slo();
    std::uint8_t op_lsr();
    std::uint8_t op_sre();
    std::uint8_t op_rol();
    std::uint8_t op_rla();
    std::uint8_t op_ror();
    std::uint8_t op_rra();

    // Inc/dec, transfers, stack, flags.
    std::uint8_t op_inc();
    std::uint8_t op_isb();
    std::uint8_t op_dec();
    std::uint8_t op_dcp();
    std::uint8_t op_inx();
    std::uint8_t op_iny();
    std::uint8_t op_dex();
    std::uint8_t op_dey();
    std::uint8_t op_tax();
    std::uint8_t op_tay();
    std::uint8_t op_txa();
    std::uint8_t op_tya();
    std::uint8_t op_tsx();
    std::uint8_t op_txs();
    std::uint8_t op_pha();
    std::uint8_t op_pla();
    std::uint8_t op_php();
    std::uint8_t op_plp();
    std::uint8_t op_clc();
    std::uint8_t op_sec();
    std::uint8_t op_cli();
    std::uint8_t op_sei();
    std::uint8_t op_clv();
    std::uint8_t op_cld();
    std::uint8_t op_sed();

    // Branches.
    std::uint8_t op_bcc();
    std::uint8_t op_bcs();
    std::uint8_t op_beq();
    std::uint8_t op_bmi();
    std::uint8_t op_bne();
    std::uint8_t op_bpl();
    std::uint8_t op_bvc();
    std::uint8_t op_bvs();
};

#endif