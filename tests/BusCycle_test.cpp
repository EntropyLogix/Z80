// Bus cycle notification, contended memory, contended I/O, interrupt, and HALT tests.
// Expected cycle sequences and timings are taken from:
// - https://sinclair.wiki.zxnet.co.uk/wiki/Contended_memory (Instruction breakdown, ULA column & Examples)
// - https://sinclair.wiki.zxnet.co.uk/wiki/Contended_I/O (C/N contention patterns)
// - Zilog Z80 CPU User Manual / Sean Young's "The Undocumented Z80 Documented" (NMI/IRQ/HALT/R behavior)

#include <Z80/CPU.h>
#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

static int tests_passed = 0;
static int tests_failed = 0;

static void check(bool condition, const std::string& name, const std::string& detail = "") {
    if (condition) {
        ++tests_passed;
    } else {
        std::cout << "[FAIL] " << name;
        if (!detail.empty())
            std::cout << " -- " << detail;
        std::cout << "\n";
        ++tests_failed;
    }
}

static const char* cycle_name(Z80::BusCycle c) {
    switch (c) {
    case Z80::BusCycle::OpcodeFetch: return "M1";
    case Z80::BusCycle::MemoryRead:  return "RD";
    case Z80::BusCycle::MemoryWrite: return "WR";
    case Z80::BusCycle::IORead:       return "IN";
    case Z80::BusCycle::IOWrite:      return "OUT";
    case Z80::BusCycle::Internal:     return "INT";
    case Z80::BusCycle::InterruptAck: return "INTACK";
    case Z80::BusCycle::OperandRead:  return "OP";
    case Z80::BusCycle::DiscardedFetch: return "M1X";
    }
    return "?";
}

struct BusEvent {
    Z80::BusCycle cycle;
    uint16_t address;
    long long tick;

    bool operator==(const BusEvent& other) const {
        return cycle == other.cycle && address == other.address && tick == other.tick;
    }
};

static std::string format_events(const std::vector<BusEvent>& events) {
    std::ostringstream oss;
    for (size_t i = 0; i < events.size(); ++i) {
        if (i) oss << ", ";
        oss << cycle_name(events[i].cycle) << "@0x" << std::hex << events[i].address
            << ":" << std::dec << events[i].tick;
    }
    return oss.str();
}

// Recording bus that logs every cycle notification, I/O T-state, and in/out call tick.
class RecordingBus {
public:
    using CpuType = Z80::CPU<RecordingBus>;

    std::vector<uint8_t> ram;
    std::vector<BusEvent> events;
    struct IoTickEvent {
        uint16_t port;
        uint8_t tstate;
        long long tick;

        bool operator==(const IoTickEvent& other) const {
            return port == other.port && tstate == other.tstate && tick == other.tick;
        }
    };
    std::vector<IoTickEvent> io_ticks;
    std::vector<std::pair<uint16_t, long long>> read_calls;
    std::vector<std::pair<uint16_t, long long>> in_calls;
    std::vector<std::tuple<uint16_t, uint8_t, long long>> out_calls;
    uint8_t in_value = 0x5A;
    bool time_dependent_in = false;

    bool emulate_48k_contention = false;
    bool contend_io = false;
    bool record_io_ticks = false;

    RecordingBus() : ram(0x10000, 0) {}

    template <typename TBus, typename TEvents, typename TDebugger, bool EnableNext>
    void connect(Z80::CPU<TBus, TEvents, TDebugger, EnableNext>* cpu) {
        m_cpu = cpu;
    }

    void reset() {
        std::fill(ram.begin(), ram.end(), 0);
        clear_log();
    }

    void clear_log() {
        events.clear();
        io_ticks.clear();
        read_calls.clear();
        in_calls.clear();
        out_calls.clear();
    }

    uint8_t read(uint16_t address) {
        read_calls.push_back({address, m_cpu->get_ticks()});
        return ram[address];
    }
    void write(uint16_t address, uint8_t value) { ram[address] = value; }
    uint8_t peek(uint16_t address) const { return ram[address]; }
    void poke(uint16_t address, uint8_t value) { ram[address] = value; }

    uint8_t in(uint16_t port) {
        long long t = m_cpu->get_ticks();
        in_calls.push_back({port, t});
        return time_dependent_in ? static_cast<uint8_t>(t & 0xFF) : in_value;
    }

    void out(uint16_t port, uint8_t value) {
        out_calls.push_back({port, value, m_cpu->get_ticks()});
    }

    void before_bus_cycle(Z80::BusCycle cycle, uint16_t address) {
        events.push_back({cycle, address, m_cpu->get_ticks()});
        if (emulate_48k_contention &&
            cycle != Z80::BusCycle::IORead &&
            cycle != Z80::BusCycle::IOWrite &&
            cycle != Z80::BusCycle::InterruptAck) {
            apply_48k_contention(address);
        }
    }

    void before_io_tstate(uint16_t port, uint8_t tstate) {
        if (record_io_ticks)
            io_ticks.push_back({port, tstate, m_cpu->get_ticks()});
        if (contend_io) {
            bool high_contended = (port >= 0x4000 && port < 0x8000);
            bool low_reset = (port & 0x0001) == 0;
            if (high_contended) {
                if (low_reset) {
                    if (tstate == 0 || tstate == 1) apply_delay(); // C:1, C:3
                } else {
                    apply_delay(); // C:1, C:1, C:1, C:1
                }
            } else if (low_reset) {
                if (tstate == 1) apply_delay(); // N:1, C:3
            }
            // else N:4
        }
    }

private:
    static int ula_delay_48k(long long tstate) {
        // https://sinclair.wiki.zxnet.co.uk/wiki/Contended_memory#16K_and_48K
        if (tstate < 14335) return 0;
        long long line_offset = tstate - 14335;
        long long line = line_offset / 224;
        long long col = line_offset % 224;
        if (line >= 192 || col >= 128) return 0;
        int phase = static_cast<int>(col % 8);
        return (phase < 6) ? (6 - phase) : 0;
    }

    void apply_delay() {
        int delay = ula_delay_48k(m_cpu->get_ticks());
        if (delay > 0) m_cpu->add_ticks(delay);
    }

    void apply_48k_contention(uint16_t address) {
        if (address >= 0x4000 && address < 0x8000) {
            apply_delay();
        }
    }

    Z80::ICPU* m_cpu = nullptr;
};

// Bus with NO notification methods (compile-time compatibility check).
class LegacyBus {
public:
    uint8_t ram[0x10000] = {};
    template <typename TBus, typename TEvents, typename TDebugger, bool EnableNext>
    void connect(Z80::CPU<TBus, TEvents, TDebugger, EnableNext>*) {}
    void reset() { std::memset(ram, 0, sizeof(ram)); }
    uint8_t read(uint16_t a) { return ram[a]; }
    void write(uint16_t a, uint8_t v) { ram[a] = v; }
    uint8_t peek(uint16_t a) const { return ram[a]; }
    void poke(uint16_t a, uint8_t v) { ram[a] = v; }
    uint8_t in(uint16_t) { return 0x42; }
    void out(uint16_t, uint8_t) {}
};

// Bus with ONLY before_bus_cycle (no before_io_tstate).
class OnlyCycleBus : public LegacyBus {
public:
    Z80::ICPU* cpu = nullptr;
    int count = 0;
    template <typename TBus, typename TEvents, typename TDebugger, bool EnableNext>
    void connect(Z80::CPU<TBus, TEvents, TDebugger, EnableNext>* c) { cpu = c; }
    void before_bus_cycle(Z80::BusCycle, uint16_t) { ++count; }
};

// Bus with ONLY before_io_tstate (no before_bus_cycle).
class OnlyIoTickBus : public LegacyBus {
public:
    Z80::ICPU* cpu = nullptr;
    std::vector<uint8_t> seen;
    template <typename TBus, typename TEvents, typename TDebugger, bool EnableNext>
    void connect(Z80::CPU<TBus, TEvents, TDebugger, EnableNext>* c) { cpu = c; }
    void before_io_tstate(uint16_t, uint8_t tstate) { seen.push_back(tstate); }
};

// Event helper that raises an IRQ at a specific tick.
class IrqAtTickEvents {
public:
    long long target = LLONG_MAX;
    uint8_t irq_data = 0xFF;
    bool fired = false;
    bool is_nmi = false;
    Z80::ICPU* m_cpu = nullptr;

    template <typename TBus, typename TEvents, typename TDebugger, bool EnableNext>
    void connect(const Z80::CPU<TBus, TEvents, TDebugger, EnableNext>* cpu) {
        m_cpu = const_cast<Z80::CPU<TBus, TEvents, TDebugger, EnableNext>*>(cpu);
    }
    void reset() {
        target = LLONG_MAX;
        fired = false;
        is_nmi = false;
    }
    long long get_event_limit() const { return fired ? LLONG_MAX : target; }
    void handle_event(long long) {
        fired = true;
        if (is_nmi)
            m_cpu->request_NMI();
        else
            m_cpu->request_interrupt(irq_data);
    }
};

using RecCPU = Z80::CPU<RecordingBus>;

struct Spec {
    Z80::BusCycle cycle;
    uint16_t addr;
    int duration;
};

static std::vector<BusEvent> build_expected(const std::vector<Spec>& specs, long long start_tick = 0) {
    std::vector<BusEvent> out;
    long long t = start_tick;
    for (const auto& s : specs) {
        out.push_back({s.cycle, s.addr, t});
        t += s.duration;
    }
    return out;
}

static long long total_duration(const std::vector<Spec>& specs) {
    long long t = 0;
    for (const auto& s : specs) t += s.duration;
    return t;
}

static void init_cpu(RecCPU& cpu, uint16_t pc, const std::vector<uint8_t>& code,
                     uint8_t i_reg = 0x55, uint8_t r_reg = 0x10) {
    cpu.reset();
    cpu.set_PC(pc);
    cpu.set_I(i_reg);
    cpu.set_R(r_reg);
    cpu.set_SP(0xC000);
    cpu.set_HL(0x8000);
    cpu.set_DE(0x9000);
    cpu.set_BC(0x20FE);
    cpu.set_IX(0x7000);
    cpu.set_IY(0x7100);
    cpu.set_A(0x33);
    cpu.set_F(0);
    for (size_t k = 0; k < code.size(); ++k)
        cpu.get_bus()->ram[static_cast<uint16_t>(pc + k)] = code[k];
    cpu.get_bus()->clear_log();
}

static uint16_t ir_after(uint8_t i_reg, uint8_t r_start, int m1_count) {
    uint8_t r = r_start;
    for (int k = 0; k < m1_count; ++k)
        r = static_cast<uint8_t>(((r + 1) & 0x7F) | (r & 0x80));
    return static_cast<uint16_t>((static_cast<uint16_t>(i_reg) << 8) | r);
}

static void check_instruction_cycles(const std::string& name,
                                     const std::vector<uint8_t>& code,
                                     const std::vector<Spec>& expected_specs,
                                     std::function<void(RecCPU&)> setup = nullptr,
                                     uint16_t pc = 0x1000,
                                     uint8_t i_reg = 0x55,
                                     uint8_t r_reg = 0x10) {
    RecCPU cpu;
    init_cpu(cpu, pc, code, i_reg, r_reg);
    if (setup) setup(cpu);
    cpu.get_bus()->clear_log();

    cpu.step();

    auto expected = build_expected(expected_specs);
    const auto& actual = cpu.get_bus()->events;
    bool ok = (actual == expected) && (cpu.get_ticks() == total_duration(expected_specs));
    std::string detail;
    if (!ok) {
        std::ostringstream oss;
        oss << "expected [" << format_events(expected) << "] (" << total_duration(expected_specs)
            << "T), got [" << format_events(actual) << "] (" << cpu.get_ticks() << "T)";
        detail = oss.str();
    }
    check(ok, name, detail);
}

static void append_internal(std::vector<Spec>& specs, uint16_t addr, int count) {
    for (int i = 0; i < count; ++i)
        specs.push_back({Z80::BusCycle::Internal, addr, 1});
}

static void test_all_table_groups() {
    using BC = Z80::BusCycle;
    const uint16_t PC = 0x1000;
    const uint8_t I = 0x55, R = 0x10;
    const uint16_t IR1 = ir_after(I, R, 1);
    const uint16_t IR2 = ir_after(I, R, 2);

    // 1. pc:4
    for (auto& p : std::vector<std::pair<std::string, uint8_t>>{
             {"NOP", 0x00}, {"LD B,C", 0x41}, {"ADD A,B", 0x80}, {"INC B", 0x04},
             {"EXX", 0xD9}, {"EX AF,AF'", 0x08}, {"EX DE,HL", 0xEB}, {"DAA", 0x27},
             {"CPL", 0x2F}, {"CCF", 0x3F}, {"SCF", 0x37}, {"DI", 0xF3}, {"EI", 0xFB},
             {"RLA", 0x17}, {"RRA", 0x1F}, {"RLCA", 0x07}, {"RRCA", 0x0F}, {"JP (HL)", 0xE9}}) {
        check_instruction_cycles("group pc:4 " + p.first, {p.second}, {{BC::OpcodeFetch, PC, 4}});
    }
    // Prefixed DD/FD on non-HL opcode and JP (IX/IY)
    check_instruction_cycles("DD NOP", {0xDD, 0x00}, {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}});
    check_instruction_cycles("FD JP (IY)", {0xFD, 0xE9}, {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}});

    // 2. pc:4, pc+1:4
    for (auto& p : std::vector<std::pair<std::string, std::vector<uint8_t>>>{
             {"NOPD (ED 77)", {0xED, 0x77}}, {"RLC B", {0xCB, 0x00}}, {"BIT 0,B", {0xCB, 0x40}},
             {"SET 0,B", {0xCB, 0xC0}}, {"RES 0,B", {0xCB, 0x80}}, {"NEG", {0xED, 0x44}},
             {"IM 0", {0xED, 0x46}}, {"IM 1", {0xED, 0x56}}, {"IM 2", {0xED, 0x5E}}}) {
        check_instruction_cycles("group pc:4,pc+1:4 " + p.first, p.second,
                                 {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}});
    }

    // 3. pc:4, pc+1:4, ir:1
    for (auto& p : std::vector<std::pair<std::string, uint8_t>>{
             {"LD A,I", 0x57}, {"LD A,R", 0x5F}, {"LD I,A", 0x47}, {"LD R,A", 0x4F}}) {
        check_instruction_cycles("group ir:1 " + p.first, {0xED, p.second},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::Internal, IR2, 1}});
    }

    // 4. pc:4, ir:1 x2
    for (auto& p : std::vector<std::pair<std::string, uint8_t>>{
             {"INC BC", 0x03}, {"DEC BC", 0x0B}, {"INC DE", 0x13}, {"DEC DE", 0x1B},
             {"INC HL", 0x23}, {"DEC HL", 0x2B}, {"INC SP", 0x33}, {"DEC SP", 0x3B},
             {"LD SP,HL", 0xF9}}) {
        check_instruction_cycles("group ir:1x2 " + p.first, {p.second},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1}, {BC::Internal, IR1, 1}});
    }
    check_instruction_cycles("DD INC IX", {0xDD, 0x23},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::Internal, IR2, 1}, {BC::Internal, IR2, 1}});

    // 5. ADD HL,dd: pc:4, ir:1 x7
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}};
        append_internal(s, IR1, 7);
        check_instruction_cycles("ADD HL,BC", {0x09}, s);
        check_instruction_cycles("ADD HL,SP", {0x39}, s);
        std::vector<Spec> sdd = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}};
        append_internal(sdd, IR2, 7);
        check_instruction_cycles("DD ADD IX,DE", {0xDD, 0x19}, sdd);
    }

    // 6. ADC/SBC HL,dd: pc:4, pc+1:4, ir:1 x7
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}};
        append_internal(s, IR2, 7);
        check_instruction_cycles("ADC HL,BC", {0xED, 0x4A}, s);
        check_instruction_cycles("SBC HL,DE", {0xED, 0x52}, s);
        check_instruction_cycles("ADC HL,HL", {0xED, 0x6A}, s);
        check_instruction_cycles("SBC HL,SP", {0xED, 0x72}, s);
    }

    // 7. pc:4, pc+1:3
    check_instruction_cycles("LD B,n", {0x06, 0x12}, {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}});
    check_instruction_cycles("ADD A,n", {0xC6, 0x34}, {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}});

    // 8. pc:4, ss:3 / hl:3
    check_instruction_cycles("LD A,(BC)", {0x0A}, {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0x20FE, 3}});
    check_instruction_cycles("LD (DE),A", {0x12}, {{BC::OpcodeFetch, PC, 4}, {BC::MemoryWrite, 0x9000, 3}});
    check_instruction_cycles("ADD A,(HL)", {0x86}, {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0x8000, 3}});

    // 9. LD r,(ii+n) / LD (ii+n),r / alo A,(ii+n)
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::OperandRead, PC + 2, 3}};
        append_internal(s, PC + 2, 5);
        s.push_back({BC::MemoryRead, 0x7005, 3});
        check_instruction_cycles("LD B,(IX+5)", {0xDD, 0x46, 0x05}, s);

        std::vector<Spec> sw = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::OperandRead, PC + 2, 3}};
        append_internal(sw, PC + 2, 5);
        sw.push_back({BC::MemoryWrite, 0x6FFD, 3}); // 0x7000 + (-3)
        check_instruction_cycles("LD (IX-3),B", {0xDD, 0x70, 0xFD}, sw);

        std::vector<Spec> sa = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::OperandRead, PC + 2, 3}};
        append_internal(sa, PC + 2, 5);
        sa.push_back({BC::MemoryRead, 0x7102, 3});
        check_instruction_cycles("ADD A,(IY+2)", {0xFD, 0x86, 0x02}, sa);
    }

    // 10. BIT b,(HL)
    check_instruction_cycles("BIT 3,(HL)", {0xCB, 0x5E},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::MemoryRead, 0x8000, 3}, {BC::Internal, 0x8000, 1}});

    // 11. BIT b,(ii+n)
    check_instruction_cycles("BIT 5,(IX+4)", {0xDD, 0xCB, 0x04, 0x6E},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                              {BC::Internal, PC + 3, 1}, {BC::Internal, PC + 3, 1},
                              {BC::MemoryRead, 0x7004, 3}, {BC::Internal, 0x7004, 1}});

    // 12. LD dd,nn / JP nn / JP cc,nn
    check_instruction_cycles("LD BC,nn", {0x01, 0x34, 0x12},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3}});
    check_instruction_cycles("JP nn", {0xC3, 0x00, 0x20},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3}});
    check_instruction_cycles("JP NZ,nn", {0xC2, 0x00, 0x20},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3}});

    // 13. LD (HL),n
    check_instruction_cycles("LD (HL),n", {0x36, 0x77},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::MemoryWrite, 0x8000, 3}});

    // 14. LD (ii+n),n
    check_instruction_cycles("LD (IX+2),n", {0xDD, 0x36, 0x02, 0x99},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                              {BC::Internal, PC + 3, 1}, {BC::Internal, PC + 3, 1},
                              {BC::MemoryWrite, 0x7002, 3}});

    // 15. LD A,(nn) / LD (nn),A
    check_instruction_cycles("LD A,(nn)", {0x3A, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3},
                              {BC::MemoryRead, 0x8150, 3}});
    check_instruction_cycles("LD (nn),A", {0x32, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3},
                              {BC::MemoryWrite, 0x8150, 3}});

    // 16. LD HL,(nn) / LD (nn),HL (unprefixed + DD/FD)
    check_instruction_cycles("LD HL,(nn)", {0x2A, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3},
                              {BC::MemoryRead, 0x8150, 3}, {BC::MemoryRead, 0x8151, 3}});
    check_instruction_cycles("FD LD (nn),IY", {0xFD, 0x22, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                              {BC::MemoryWrite, 0x8150, 3}, {BC::MemoryWrite, 0x8151, 3}});

    // 17. ED LD dd,(nn) / LD (nn),dd
    check_instruction_cycles("ED LD BC,(nn)", {0xED, 0x4B, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                              {BC::MemoryRead, 0x8150, 3}, {BC::MemoryRead, 0x8151, 3}});
    check_instruction_cycles("ED LD (nn),DE", {0xED, 0x53, 0x50, 0x81},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                              {BC::MemoryWrite, 0x8150, 3}, {BC::MemoryWrite, 0x8151, 3}});

    // 18. INC/DEC (HL)
    check_instruction_cycles("INC (HL)", {0x34},
                             {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0x8000, 3},
                              {BC::Internal, 0x8000, 1}, {BC::MemoryWrite, 0x8000, 3}});
    check_instruction_cycles("DEC (HL)", {0x35},
                             {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0x8000, 3},
                              {BC::Internal, 0x8000, 1}, {BC::MemoryWrite, 0x8000, 3}});

    // 19. SET/RES/sro (HL)
    for (auto& p : std::vector<std::pair<std::string, uint8_t>>{
             {"RLC (HL)", 0x06}, {"RES 1,(HL)", 0x8E}, {"SET 2,(HL)", 0xD6}}) {
        check_instruction_cycles(p.first, {0xCB, p.second},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                                  {BC::MemoryRead, 0x8000, 3}, {BC::Internal, 0x8000, 1},
                                  {BC::MemoryWrite, 0x8000, 3}});
    }

    // 20. INC/DEC (ii+n)
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::OperandRead, PC + 2, 3}};
        append_internal(s, PC + 2, 5);
        s.push_back({BC::MemoryRead, 0x7001, 3});
        s.push_back({BC::Internal, 0x7001, 1});
        s.push_back({BC::MemoryWrite, 0x7001, 3});
        check_instruction_cycles("INC (IX+1)", {0xDD, 0x34, 0x01}, s);
    }

    // 21. SET/RES/sro (ii+n) incl. undocumented DDCB RLC (IX+d),B
    for (auto& p : std::vector<std::pair<std::string, uint8_t>>{
             {"SET 2,(IX+1)", 0xD6}, {"RES 3,(IX+1)", 0x9E}, {"SRL (IX+1)", 0x3E}, {"RLC (IX+1),B", 0x00}}) {
        check_instruction_cycles(p.first, {0xDD, 0xCB, 0x01, p.second},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                                  {BC::OperandRead, PC + 2, 3}, {BC::OperandRead, PC + 3, 3},
                                  {BC::Internal, PC + 3, 1}, {BC::Internal, PC + 3, 1},
                                  {BC::MemoryRead, 0x7001, 3}, {BC::Internal, 0x7001, 1},
                                  {BC::MemoryWrite, 0x7001, 3}});
    }

    // 22. POP dd / RET
    check_instruction_cycles("POP BC", {0xC1},
                             {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3}});
    check_instruction_cycles("RET", {0xC9},
                             {{BC::OpcodeFetch, PC, 4}, {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3}});

    // 23. RETI / RETN
    check_instruction_cycles("RETI", {0xED, 0x4D},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3}});
    check_instruction_cycles("RETN", {0xED, 0x45},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3}});

    // 24. RET cc (taken & not taken)
    check_instruction_cycles("RET NZ (taken)", {0xC0},
                             {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1},
                              {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3}});
    check_instruction_cycles("RET Z (not taken)", {0xC8},
                             {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1}});

    // 25. PUSH dd / RST n
    check_instruction_cycles("PUSH BC", {0xC5},
                             {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1},
                              {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3}});
    check_instruction_cycles("RST 38H", {0xFF},
                             {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1},
                              {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3}});
    check_instruction_cycles("FD PUSH IY", {0xFD, 0xE5},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::Internal, IR2, 1},
                              {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3}});

    // 26. CALL nn / CALL cc,nn
    check_instruction_cycles("CALL nn", {0xCD, 0x00, 0x20},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3},
                              {BC::Internal, PC + 2, 1},
                              {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3}});
    check_instruction_cycles("CALL NZ,nn (taken)", {0xC4, 0x00, 0x20},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3},
                              {BC::Internal, PC + 2, 1},
                              {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3}});
    check_instruction_cycles("CALL Z,nn (not taken)", {0xCC, 0x00, 0x20},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::OperandRead, PC + 2, 3}});

    // 27. JR n / JR cc,n
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}};
        append_internal(s, PC + 1, 5);
        check_instruction_cycles("JR d", {0x18, 0x05}, s);
        check_instruction_cycles("JR NZ,d (taken)", {0x20, 0x05}, s);
        check_instruction_cycles("JR Z,d (not taken)", {0x28, 0x05},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}});
    }

    // 28. DJNZ n (taken & not taken)
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1}, {BC::OperandRead, PC + 1, 3}};
        append_internal(s, PC + 1, 5);
        check_instruction_cycles("DJNZ (taken)", {0x10, 0x04}, s,
                                 [](RecCPU& c) { c.set_B(2); });
        check_instruction_cycles("DJNZ (not taken)", {0x10, 0x04},
                                 {{BC::OpcodeFetch, PC, 4}, {BC::Internal, IR1, 1}, {BC::OperandRead, PC + 1, 3}},
                                 [](RecCPU& c) { c.set_B(1); });
    }

    // 29. RLD / RRD
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::MemoryRead, 0x8000, 3}};
        append_internal(s, 0x8000, 4);
        s.push_back({BC::MemoryWrite, 0x8000, 3});
        check_instruction_cycles("RLD", {0xED, 0x6F}, s);
        check_instruction_cycles("RRD", {0xED, 0x67}, s);
    }

    // 30. IN A,(n) / OUT (n),A
    check_instruction_cycles("IN A,(n)", {0xDB, 0xFE},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::IORead, 0x33FE, 4}});
    check_instruction_cycles("OUT (n),A", {0xD3, 0xFE},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OperandRead, PC + 1, 3}, {BC::IOWrite, 0x33FE, 4}});

    // 31. IN r,(C) / OUT (C),r
    check_instruction_cycles("IN B,(C)", {0xED, 0x40},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::IORead, 0x20FE, 4}});
    check_instruction_cycles("OUT (C),B", {0xED, 0x41},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4}, {BC::IOWrite, 0x20FE, 4}});

    // 32. EX (SP),HL (+ DD EX (SP),IX)
    check_instruction_cycles("EX (SP),HL", {0xE3},
                             {{BC::OpcodeFetch, PC, 4},
                              {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3},
                              {BC::Internal, 0xC001, 1},
                              {BC::MemoryWrite, 0xC001, 3}, {BC::MemoryWrite, 0xC000, 3},
                              {BC::Internal, 0xC000, 1}, {BC::Internal, 0xC000, 1}});
    check_instruction_cycles("DD EX (SP),IX", {0xDD, 0xE3},
                             {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                              {BC::MemoryRead, 0xC000, 3}, {BC::MemoryRead, 0xC001, 3},
                              {BC::Internal, 0xC001, 1},
                              {BC::MemoryWrite, 0xC001, 3}, {BC::MemoryWrite, 0xC000, 3},
                              {BC::Internal, 0xC000, 1}, {BC::Internal, 0xC000, 1}});

    // 33. LDI/LDD/LDIR/LDDR
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                               {BC::MemoryRead, 0x8000, 3}, {BC::MemoryWrite, 0x9000, 3}};
        append_internal(s, 0x9000, 2);
        check_instruction_cycles("LDI", {0xED, 0xA0}, s);
        check_instruction_cycles("LDD", {0xED, 0xA8}, s);
        check_instruction_cycles("LDIR (final)", {0xED, 0xB0}, s, [](RecCPU& c) { c.set_BC(1); });
        check_instruction_cycles("LDDR (final)", {0xED, 0xB8}, s, [](RecCPU& c) { c.set_BC(1); });
        append_internal(s, 0x9000, 5);
        check_instruction_cycles("LDIR (repeat)", {0xED, 0xB0}, s, [](RecCPU& c) { c.set_BC(2); });
        check_instruction_cycles("LDDR (repeat)", {0xED, 0xB8}, s, [](RecCPU& c) { c.set_BC(2); });
    }

    // 34. CPI/CPD/CPIR/CPDR
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                               {BC::MemoryRead, 0x8000, 3}};
        append_internal(s, 0x8000, 5);
        check_instruction_cycles("CPI", {0xED, 0xA1}, s);
        check_instruction_cycles("CPD", {0xED, 0xA9}, s);
        check_instruction_cycles("CPIR (final)", {0xED, 0xB1}, s, [](RecCPU& c) { c.set_BC(1); });
        check_instruction_cycles("CPDR (final)", {0xED, 0xB9}, s, [](RecCPU& c) { c.set_BC(1); });
        append_internal(s, 0x8000, 5);
        check_instruction_cycles("CPIR (repeat)", {0xED, 0xB1}, s, [](RecCPU& c) {
            c.set_BC(2); c.set_A(0x99); c.get_bus()->ram[0x8000] = 0x11;
        });
        check_instruction_cycles("CPDR (repeat)", {0xED, 0xB9}, s, [](RecCPU& c) {
            c.set_BC(2); c.set_A(0x99); c.get_bus()->ram[0x8000] = 0x11;
        });
    }

    // 35. INI/IND/INIR/INDR
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                               {BC::Internal, IR2, 1}, {BC::IORead, 0x01FE, 4},
                               {BC::MemoryWrite, 0x8000, 3}};
        check_instruction_cycles("INI", {0xED, 0xA2}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("IND", {0xED, 0xAA}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("INIR (final)", {0xED, 0xB2}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("INDR (final)", {0xED, 0xBA}, s, [](RecCPU& c) { c.set_BC(0x01FE); });

        std::vector<Spec> sr = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                                {BC::Internal, IR2, 1}, {BC::IORead, 0x02FE, 4},
                                {BC::MemoryWrite, 0x8000, 3}};
        append_internal(sr, 0x8000, 5);
        check_instruction_cycles("INIR (repeat)", {0xED, 0xB2}, sr, [](RecCPU& c) { c.set_BC(0x02FE); });
        check_instruction_cycles("INDR (repeat)", {0xED, 0xBA}, sr, [](RecCPU& c) { c.set_BC(0x02FE); });
    }

    // 36. OUTI/OUTD/OTIR/OTDR
    {
        std::vector<Spec> s = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                               {BC::Internal, IR2, 1}, {BC::MemoryRead, 0x8000, 3},
                               {BC::IOWrite, 0x00FE, 4}};
        check_instruction_cycles("OUTI", {0xED, 0xA3}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("OUTD", {0xED, 0xAB}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("OTIR (final)", {0xED, 0xB3}, s, [](RecCPU& c) { c.set_BC(0x01FE); });
        check_instruction_cycles("OTDR (final)", {0xED, 0xBB}, s, [](RecCPU& c) { c.set_BC(0x01FE); });

        std::vector<Spec> sr = {{BC::OpcodeFetch, PC, 4}, {BC::OpcodeFetch, PC + 1, 4},
                                {BC::Internal, IR2, 1}, {BC::MemoryRead, 0x8000, 3},
                                {BC::IOWrite, 0x01FE, 4}};
        append_internal(sr, 0x01FE, 5);
        check_instruction_cycles("OTIR (repeat)", {0xED, 0xB3}, sr, [](RecCPU& c) { c.set_BC(0x02FE); });
        check_instruction_cycles("OTDR (repeat)", {0xED, 0xBB}, sr, [](RecCPU& c) { c.set_BC(0x02FE); });
    }
}

static std::string format_io_ticks(const std::vector<RecordingBus::IoTickEvent>& ticks) {
    std::ostringstream oss;
    for (size_t i = 0; i < ticks.size(); ++i) {
        if (i) oss << ", ";
        oss << "(0x" << std::hex << ticks[i].port << ", T" << std::dec << (int)ticks[i].tstate
            << ", " << ticks[i].tick << ")";
    }
    return oss.str();
}

static std::string format_reads(const std::vector<std::pair<uint16_t, long long>>& reads) {
    std::ostringstream oss;
    for (size_t i = 0; i < reads.size(); ++i) {
        if (i) oss << ", ";
        oss << "read@0x" << std::hex << reads[i].first << ":" << std::dec << reads[i].second;
    }
    return oss.str();
}

static void test_interrupt_acceptance() {
    using BC = Z80::BusCycle;
    const uint16_t PC = 0x1000;
    const uint8_t I = 0x40, R = 0x85; // high bit set to verify bit-7 preservation
    const uint16_t IR1 = ir_after(I, R, 1);

    // NMI: 11 T-states: M1(pc):4 (reads PC at T1+2, ignores byte), ir:1, sp-1:3, sp-2:3, then NOP at 0x0066
    {
        RecCPU cpu;
        init_cpu(cpu, 0x1234, {0xA5}, I, R); // 0xA5 = AND L (must NOT execute)
        cpu.set_A(0xFF);
        cpu.set_L(0x00);
        cpu.get_bus()->ram[0x0066] = 0x00; // NOP
        cpu.request_NMI();
        cpu.get_bus()->clear_log();
        cpu.step();
        auto expected = build_expected({
            {BC::DiscardedFetch, 0x1234, 4}, {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3},
            {BC::OpcodeFetch, 0x0066, 4}
        });
        std::vector<std::pair<uint16_t, long long>> expected_reads = {{0x1234, 2}, {0x0066, 13}};
        check(cpu.get_bus()->events == expected && cpu.get_ticks() == 15 && cpu.get_R() == 0x87,
              "NMI acceptance cycles (11T) + R increment + NOP at 0x0066 (4T)",
              format_events(cpu.get_bus()->events));
        check(cpu.get_bus()->read_calls == expected_reads && cpu.get_A() == 0xFF &&
                  cpu.get_bus()->ram[0xBFFF] == 0x12 && cpu.get_bus()->ram[0xBFFE] == 0x34,
              "NMI performs ignored M1 read of PC at +2T before handler and pushes PC",
              format_reads(cpu.get_bus()->read_calls));
    }

    // IM 0 (RST 10H): 13 T-states: InterruptAck(pc):6, ir:1, sp-1:3, sp-2:3 (no OpcodeFetch/read at PC)
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(0);
        cpu.request_interrupt(0xD7);
        cpu.get_bus()->clear_log();
        cpu.step();
        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3},
            {BC::OpcodeFetch, 0x0010, 4}
        });
        std::vector<std::pair<uint16_t, long long>> expected_reads = {{0x0010, 15}};
        check(cpu.get_bus()->events == expected && cpu.get_bus()->read_calls == expected_reads &&
                  cpu.get_ticks() == 17 && cpu.get_R() == 0x87 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false,
              "IM 0 acceptance cycles (6T InterruptAck + 1T Internal + 6T push = 13T) + NOP at 0x0010 (4T)",
              format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // IM 1: 13 T-states: InterruptAck(pc):6, ir:1, sp-1:3, sp-2:3
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(1);
        cpu.request_interrupt(0xFF);
        cpu.get_bus()->clear_log();
        cpu.step();
        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3},
            {BC::OpcodeFetch, 0x0038, 4}
        });
        std::vector<std::pair<uint16_t, long long>> expected_reads = {{0x0038, 15}};
        check(cpu.get_bus()->events == expected && cpu.get_bus()->read_calls == expected_reads &&
                  cpu.get_ticks() == 17 && cpu.get_R() == 0x87 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false,
              "IM 1 acceptance cycles (6T InterruptAck + 1T Internal + 6T push = 13T) + NOP at 0x0038 (4T)",
              format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // IM 2: 19 T-states: InterruptAck(pc):6, ir:1, sp-1:3, sp-2:3, vec:3, vec+1:3
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(2);
        cpu.get_bus()->ram[0x4004] = 0x34;
        cpu.get_bus()->ram[0x4005] = 0x12;
        cpu.request_interrupt(0x04);
        cpu.get_bus()->clear_log();
        cpu.step();
        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3}, {BC::MemoryWrite, 0xBFFE, 3},
            {BC::MemoryRead, 0x4004, 3}, {BC::MemoryRead, 0x4005, 3},
            {BC::OpcodeFetch, 0x1234, 4}
        });
        std::vector<std::pair<uint16_t, long long>> expected_reads = {
            {0x4004, 15}, {0x4005, 18}, {0x1234, 21}
        };
        check(cpu.get_bus()->events == expected && cpu.get_bus()->read_calls == expected_reads &&
                  cpu.get_ticks() == 23 && cpu.get_R() == 0x87 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false,
              "IM 2 acceptance cycles (6T InterruptAck + 1T Internal + 6T push + 6T vec = 19T) + NOP at 0x1234 (4T)",
              format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // Contended IRQ at t=14335 (PC=0x4000, I=0x41, R=0x15, SP=0xA000):
    // bus delays memory & Internal cycles per 48K table, NOT InterruptAck.
    // InterruptAck(0x4000)@14335 (6T -> 14341), Internal(0x4116)@14341 (phase 6, delay 0 -> 14342),
    // stack write begins at 14342.
    for (uint8_t mode : {0, 1, 2}) {
        RecCPU cpu;
        init_cpu(cpu, 0x4000, {0x00}, 0x41, 0x15);
        cpu.set_SP(0xA000);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(mode);
        cpu.set_ticks(14335);
        cpu.get_bus()->emulate_48k_contention = true;
        cpu.get_bus()->ram[0x4104] = 0x00;
        cpu.get_bus()->ram[0x4105] = 0x80;
        cpu.request_interrupt(mode == 2 ? 0x04 : 0xFF);
        cpu.get_bus()->clear_log();
        cpu.step();
        const auto& ev = cpu.get_bus()->events;
        bool ok = ev.size() >= 3 &&
                  ev[0] == BusEvent{BC::InterruptAck, 0x4000, 14335} &&
                  ev[1] == BusEvent{BC::Internal, 0x4116, 14341} &&
                  ev[2] == BusEvent{BC::MemoryWrite, 0x9FFF, 14342};
        check(ok, "Contended IRQ IM " + std::to_string(mode) + " (no InterruptAck delay) writes stack at 14342",
              format_events(ev));
    }
}

static void test_memory_contention_examples() {
    // Source: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_memory#Examples
    // Example 1: PC=25000, HL=26000, LD (HL),A at tick 14335 -> ends at 14352
    {
        RecCPU cpu;
        cpu.reset();
        cpu.get_bus()->emulate_48k_contention = true;
        cpu.get_bus()->ram[25000] = 0x77; // LD (HL),A
        cpu.set_PC(25000);
        cpu.set_HL(26000);
        cpu.set_ticks(14335);
        cpu.step();
        check(cpu.get_ticks() == 14352, "Contended memory Example 1 (PC=25000, HL=26000, t=14335 -> 14352)",
              "got " + std::to_string(cpu.get_ticks()));
    }
    // Example 2: PC=40000, HL=26000, LD (HL),A at tick 14335 -> ends at 14344
    {
        RecCPU cpu;
        cpu.reset();
        cpu.get_bus()->emulate_48k_contention = true;
        cpu.get_bus()->ram[40000] = 0x77; // LD (HL),A
        cpu.set_PC(40000);
        cpu.set_HL(26000);
        cpu.set_ticks(14335);
        cpu.step();
        check(cpu.get_ticks() == 14344, "Contended memory Example 2 (PC=40000, HL=26000, t=14335 -> 14344)",
              "got " + std::to_string(cpu.get_ticks()));
    }
}

static void test_io_contention_and_timing() {
    // Source: https://sinclair.wiki.zxnet.co.uk/wiki/Contended_I/O
    // Test IN B,(C) (ED 40: 4+4=8T prefix+op, then 4T I/O) and OUT (C),B (ED 41)
    struct Case {
        const char* label;
        uint16_t port;
        long long start_tick;
        long long expected_io_end;
        long long expected_in_tick;
        std::vector<RecordingBus::IoTickEvent> expected_io_ticks;
    };
    // Calculations from t=14335 with 6,5,4,3,2,1,0,0 repeating every 8 from 14335:
    // - 0x00FE (N:1, C:3) @14335: T1=14335 (+0->14336), T2=14336 (+5->14341,+1=14342),
    //                             T3=14342 (+1=14343), T4=14343 (IN@14343, +1=14344, OUT@14344)
    // - 0x00FF (N:4)      @14335: T1..T4=14335..14338, IN@14338, OUT@14339
    // - 0x40FE (C:1, C:3) @14335: T1=14335 (+6->14341,+1=14342), T2=14342 (+0,+1=14343),
    //                             T3=14343 (+1=14344), T4=14344 (IN@14344, +1=14345, OUT@14345)
    // - 0x40FF (C:1x4)    @14335: T1=14335 (+6->14341,+1=14342), T2=14342 (+0,+1=14343),
    //                             T3=14343 (+6->14349,+1=14350), T4=14350 (+0, IN@14350, +1=14351, OUT@14351)
    // - 0x40FF (C:1x4)    @14342: T1=14342 (+0,+1=14343), T2=14343 (+6->14349,+1=14350),
    //                             T3=14350 (+0,+1=14351), T4=14351 (+6->14357, IN@14357, +1=14358, OUT@14358)
    std::vector<Case> cases = {
        {"N:1,C:3 (0x00FE) @14335", 0x00FE, 14327, 14344, 14343,
         {{0x00FE, 0, 14335}, {0x00FE, 1, 14336}, {0x00FE, 2, 14342}, {0x00FE, 3, 14343}}},
        {"N:4 (0x00FF) @14335",     0x00FF, 14327, 14339, 14338,
         {{0x00FF, 0, 14335}, {0x00FF, 1, 14336}, {0x00FF, 2, 14337}, {0x00FF, 3, 14338}}},
        {"C:1,C:3 (0x40FE) @14335", 0x40FE, 14327, 14345, 14344,
         {{0x40FE, 0, 14335}, {0x40FE, 1, 14342}, {0x40FE, 2, 14343}, {0x40FE, 3, 14344}}},
        {"C:1x4 (0x40FF) @14335",   0x40FF, 14327, 14351, 14350,
         {{0x40FF, 0, 14335}, {0x40FF, 1, 14342}, {0x40FF, 2, 14343}, {0x40FF, 3, 14350}}},
        {"C:1x4 (0x40FF) @14342 (delayed T4)", 0x40FF, 14334, 14358, 14357,
         {{0x40FF, 0, 14342}, {0x40FF, 1, 14343}, {0x40FF, 2, 14350}, {0x40FF, 3, 14351}}},
    };

    for (const auto& c : cases) {
        // IN B,(C)
        {
            RecCPU cpu;
            init_cpu(cpu, 0x8000, {0xED, 0x40});
            cpu.set_BC(c.port);
            cpu.set_ticks(c.start_tick);
            cpu.get_bus()->contend_io = true;
            cpu.get_bus()->record_io_ticks = true;
            cpu.get_bus()->time_dependent_in = true;
            cpu.step();
            uint8_t expected_val = static_cast<uint8_t>(c.expected_in_tick & 0xFF);
            check(cpu.get_ticks() == c.expected_io_end, std::string("IO IN ") + c.label + " end tick",
                  "got " + std::to_string(cpu.get_ticks()));
            check(cpu.get_bus()->in_calls.size() == 1 &&
                      cpu.get_bus()->in_calls[0].first == c.port &&
                      cpu.get_bus()->in_calls[0].second == c.expected_in_tick &&
                      cpu.get_B() == expected_val,
                  std::string("IO IN ") + c.label + " sampled in last T-state (value matches tick)",
                  cpu.get_bus()->in_calls.empty()
                      ? "no call"
                      : "got tick=" + std::to_string(cpu.get_bus()->in_calls[0].second) +
                            " B=" + std::to_string(cpu.get_B()));
            check(cpu.get_bus()->io_ticks == c.expected_io_ticks,
                  std::string("IO IN ") + c.label + " (port, tstate, tick) triples",
                  format_io_ticks(cpu.get_bus()->io_ticks));
        }
        // OUT (C),B
        {
            RecCPU cpu;
            init_cpu(cpu, 0x8000, {0xED, 0x41});
            cpu.set_BC(c.port);
            cpu.set_ticks(c.start_tick);
            cpu.get_bus()->contend_io = true;
            cpu.get_bus()->record_io_ticks = true;
            cpu.step();
            uint8_t expected_out_val = static_cast<uint8_t>(c.port >> 8);
            check(cpu.get_ticks() == c.expected_io_end, std::string("IO OUT ") + c.label + " end tick",
                  "got " + std::to_string(cpu.get_ticks()));
            check(cpu.get_bus()->out_calls.size() == 1 &&
                      cpu.get_bus()->out_calls[0] == std::make_tuple(c.port, expected_out_val, c.expected_io_end),
                  std::string("IO OUT ") + c.label + " takes effect at cycle end",
                  cpu.get_bus()->out_calls.empty()
                      ? "no call"
                      : "got tick=" + std::to_string(std::get<2>(cpu.get_bus()->out_calls[0])));
            check(cpu.get_bus()->io_ticks == c.expected_io_ticks,
                  std::string("IO OUT ") + c.label + " (port, tstate, tick) triples",
                  format_io_ticks(cpu.get_bus()->io_ticks));
        }
    }

    // Uncontended IN A,(n) and OUT (n),A exact sampling/effect moments
    {
        RecCPU cpu;
        init_cpu(cpu, 0x8000, {0xDB, 0xFE}); // IN A,(0xFE): M1(4) + RD(3) + IO(4) = 11
        cpu.set_ticks(100);
        cpu.step();
        check(cpu.get_bus()->in_calls.size() == 1 && cpu.get_bus()->in_calls[0].second == 110 && cpu.get_ticks() == 111,
              "Uncontended IN A,(n) sampled at start+10 (T4), ends at start+11");
    }
    {
        RecCPU cpu;
        init_cpu(cpu, 0x8000, {0xD3, 0xFE}); // OUT (0xFE),A: M1(4) + RD(3) + IO(4) = 11
        cpu.set_ticks(100);
        cpu.step();
        check(cpu.get_bus()->out_calls.size() == 1 && std::get<2>(cpu.get_bus()->out_calls[0]) == 111 &&
              cpu.get_ticks() == 111,
              "Uncontended OUT (n),A takes effect at start+11 (cycle end)");
    }
}

static void test_halt_and_run_step_equivalence() {
    // 1. HALT steps by 4T, fetches at PC (after HALT), increments R preserving bit 7, keeps PC constant
    {
        RecCPU cpu_step, cpu_run;
        init_cpu(cpu_step, 0x8000, {0x76, 0x00}, 0x00, 0x80);
        init_cpu(cpu_run,  0x8000, {0x76, 0x00}, 0x00, 0x80);

        // Execute HALT + 4 dummy NOP cycles (limit 17 -> 4 + 4 + 4 + 4 + 4 = 20)
        cpu_run.run(17);
        for (int i = 0; i < 5; ++i) cpu_step.step();

        check(cpu_step.get_ticks() == 20 && cpu_run.get_ticks() == 20,
              "HALT run(17) and 5x step() both advance to tick 20",
              "step=" + std::to_string(cpu_step.get_ticks()) + " run=" + std::to_string(cpu_run.get_ticks()));
        check(cpu_step.get_PC() == 0x8001 && cpu_run.get_PC() == 0x8001, "HALT keeps PC at HALT+1");
        check(cpu_step.get_R() == 0x85 && cpu_run.get_R() == 0x85,
              "HALT increments R each 4T step preserving bit 7",
              "step=" + std::to_string(cpu_step.get_R()) + " run=" + std::to_string(cpu_run.get_R()));
        check(cpu_step.get_bus()->events == cpu_run.get_bus()->events &&
                  cpu_step.get_bus()->read_calls == cpu_run.get_bus()->read_calls,
              "HALT bus events and reads match exactly between run() and step()",
              "step=[" + format_events(cpu_step.get_bus()->events) + "] run=[" +
                  format_events(cpu_run.get_bus()->events) + "]");
    }

    // 2. Interrupt fired mid-HALT (at tick 15) must be accepted at tick 16 in BOTH run() and step()
    {
        using EvCPU = Z80::CPU<RecordingBus, IrqAtTickEvents>;
        EvCPU cpu_step, cpu_run;
        for (EvCPU* c : {&cpu_step, &cpu_run}) {
            c->reset();
            c->get_bus()->ram[0x8000] = 0x76; // HALT
            c->get_bus()->ram[0x0038] = 0x00; // NOP in IM1 handler
            c->set_PC(0x8000);
            c->set_R(0x10);
            c->set_IFF1(true);
            c->set_IRQ_mode(1);
            c->get_events()->target = 15;
            c->get_events()->irq_data = 0xFF;
            c->get_bus()->clear_log();
        }

        cpu_run.run(40);
        while (cpu_step.get_ticks() < 40) cpu_step.step();

        auto find_cycle_tick = [](const std::vector<BusEvent>& ev, Z80::BusCycle cyc) -> long long {
            for (const auto& e : ev)
                if (e.cycle == cyc) return e.tick;
            return -1;
        };
        long long ack_step_t = find_cycle_tick(cpu_step.get_bus()->events, Z80::BusCycle::InterruptAck);
        long long ack_run_t  = find_cycle_tick(cpu_run.get_bus()->events, Z80::BusCycle::InterruptAck);
        long long int_step_t = find_cycle_tick(cpu_step.get_bus()->events, Z80::BusCycle::Internal);
        long long int_run_t  = find_cycle_tick(cpu_run.get_bus()->events, Z80::BusCycle::Internal);
        // Tick 0: HALT (4T -> 4)
        // Tick 4: NOP  (4T -> 8)
        // Tick 8: NOP  (4T -> 12)
        // Tick 12: NOP (4T -> 16; IRQ event triggers at 15)
        // Tick 16: InterruptAck(6T -> 22), then Internal at 22!
        check(ack_step_t == 16 && ack_run_t == 16 && int_step_t == 22 && int_run_t == 22,
              "IRQ requested at tick 15 during HALT accepted at tick 16 (Internal at 22) in both run() and step()",
              "step ack=" + std::to_string(ack_step_t) + " int=" + std::to_string(int_step_t) +
                  " run ack=" + std::to_string(ack_run_t) + " int=" + std::to_string(int_run_t));
        check(cpu_step.get_ticks() == cpu_run.get_ticks() && cpu_step.get_R() == cpu_run.get_R() &&
              cpu_step.get_PC() == cpu_run.get_PC(),
              "State after HALT+IRQ matches between run() and step()");
    }

    // 3. Contended HALT across memory boundary (0x3FFF=HALT, 0x4000=0xA5, start t=14331, R=0xFE)
    // Verifies dummy M1 performs actual read(0x4000)@14343 after delay, puts 0xA5 on data bus without executing,
    // keeps PC at 0x4000, and increments R to 0x80 preserving bit 7.
    {
        RecCPU cpu;
        init_cpu(cpu, 0x3FFF, {0x76, 0xA5}, 0x00, 0xFE); // 0xA5 = AND L (must NOT execute)
        cpu.set_A(0xFF);
        cpu.set_L(0x00);
        cpu.get_bus()->emulate_48k_contention = true;
        cpu.set_ticks(14331);
        cpu.get_bus()->clear_log();
        cpu.step(); // HALT at 0x3FFF: read(0x3FFF)@14333, ends 14335, PC=0x4000, R=0xFF
        cpu.step(); // Dummy M1 at 0x4000: +6 -> 14341, read(0x4000)@14343, ends 14345, PC=0x4000, R=0x80
        std::vector<std::pair<uint16_t, long long>> expected_reads = {{0x3FFF, 14333}, {0x4000, 14343}};
        std::vector<BusEvent> expected_events = {
            {Z80::BusCycle::OpcodeFetch, 0x3FFF, 14331},
            {Z80::BusCycle::DiscardedFetch, 0x4000, 14335},
        };
        check(cpu.get_bus()->events == expected_events &&
                  cpu.get_bus()->read_calls == expected_reads &&
                  cpu.get_ticks() == 14345 &&
                  cpu.get_PC() == 0x4000 &&
                  cpu.get_R() == 0x80 &&
                  cpu.get_data_bus() == 0xA5 &&
                  cpu.get_A() == 0xFF &&
                  cpu.is_halted(),
              "Contended HALT boundary read(0x4000)@14343, data_bus=0xA5, not executed, R=0x80",
              format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls) +
                  " | data_bus=" + std::to_string(cpu.get_data_bus()) + " R=" + std::to_string(cpu.get_R()));
    }
}

// Explicit instantiations ensure legacy and partial-hook buses compile cleanly as full class templates.
template class Z80::CPU<Z80::StandardBus>;
template class Z80::CPU<LegacyBus>;
template class Z80::CPU<OnlyCycleBus>;
template class Z80::CPU<OnlyIoTickBus>;

static void test_compile_time_compatibility() {
    // Legacy bus with neither hook
    {
        Z80::CPU<LegacyBus> cpu;
        cpu.reset();
        cpu.get_bus()->ram[0x0000] = 0xDB; // IN A,(0x00)
        cpu.get_bus()->ram[0x0001] = 0x00;
        cpu.step();
        check(cpu.get_A() == 0x42 && cpu.get_ticks() == 11, "LegacyBus compiles and keeps 11T for IN A,(n)");
    }
    // Bus with only before_bus_cycle
    {
        Z80::CPU<OnlyCycleBus> cpu;
        cpu.reset();
        cpu.get_bus()->ram[0x0000] = 0x00; // NOP
        cpu.step();
        check(cpu.get_bus()->count == 1 && cpu.get_ticks() == 4, "OnlyCycleBus compiles and receives NOP fetch");
    }
    // Bus with only before_io_tstate (both IN and OUT)
    {
        Z80::CPU<OnlyIoTickBus> cpu;
        cpu.reset();
        cpu.get_bus()->ram[0x0000] = 0xDB; // IN A,(0x00)
        cpu.get_bus()->ram[0x0001] = 0x00;
        cpu.get_bus()->ram[0x0002] = 0xD3; // OUT (0x00),A
        cpu.get_bus()->ram[0x0003] = 0x00;
        cpu.step();
        std::vector<uint8_t> expected = {0, 1, 2, 3};
        check(cpu.get_bus()->seen == expected && cpu.get_ticks() == 11,
              "OnlyIoTickBus IN compiles and receives tstates 0..3");
        cpu.get_bus()->seen.clear();
        cpu.step();
        check(cpu.get_bus()->seen == expected && cpu.get_ticks() == 22,
              "OnlyIoTickBus OUT compiles and receives tstates 0..3");
    }
}

static bool states_equal(const Z80::ICPU::State& a, const Z80::ICPU::State& b) {
    return a.m_AF.w == b.m_AF.w && a.m_BC.w == b.m_BC.w && a.m_DE.w == b.m_DE.w && a.m_HL.w == b.m_HL.w &&
           a.m_IX.w == b.m_IX.w && a.m_IY.w == b.m_IY.w && a.m_SP.w == b.m_SP.w && a.m_PC.w == b.m_PC.w &&
           a.m_AFp.w == b.m_AFp.w && a.m_BCp.w == b.m_BCp.w && a.m_DEp.w == b.m_DEp.w && a.m_HLp.w == b.m_HLp.w &&
           a.m_WZ.w == b.m_WZ.w && a.m_I == b.m_I && a.m_R == b.m_R && a.m_Q == b.m_Q &&
           a.m_IFF1 == b.m_IFF1 && a.m_IFF2 == b.m_IFF2 && a.m_halted == b.m_halted &&
           a.m_NMI_pending == b.m_NMI_pending && a.m_IRQ_request == b.m_IRQ_request &&
           a.m_EI_executed == b.m_EI_executed && a.m_RETI_signaled == b.m_RETI_signaled &&
           a.m_IRQ_data == b.m_IRQ_data && a.m_flags_modified == b.m_flags_modified &&
           a.m_IRQ_mode == b.m_IRQ_mode && a.m_index_mode == b.m_index_mode && a.m_ticks == b.m_ticks;
}

struct TraceDebugger {
    int before_step_calls = 0;
    int after_step_calls = 0;
    int before_nmi_calls = 0;
    int after_nmi_calls = 0;
    int before_irq_calls = 0;
    int after_irq_calls = 0;

    template <typename T> void connect(const T*) {}
    void reset() { *this = TraceDebugger{}; }
    void before_step() { ++before_step_calls; }
    void after_step() { ++after_step_calls; }
    void before_NMI() { ++before_nmi_calls; }
    void after_NMI() { ++after_nmi_calls; }
    void before_IRQ() { ++before_irq_calls; }
    void after_IRQ() { ++after_irq_calls; }
};

static void test_accept_pending_interrupt() {
    using BC = Z80::BusCycle;
    const uint16_t PC = 0x1234;
    const uint16_t SP = 0xC000;
    const uint8_t I = 0x40;
    const uint8_t R = 0x85; // high bit set to verify bit-7 preservation
    const uint16_t IR1 = ir_after(I, R, 1);

    // 1. NMI acceptance (normal and from HALT): handler instruction must not execute
    for (bool halted : {false, true}) {
        for (bool iff1 : {false, true}) {
            RecCPU cpu;
            init_cpu(cpu, PC, {0xA5}, I, R); // 0xA5 = AND L (must NOT execute)
            cpu.set_SP(SP);
            cpu.set_A(0xFF);
            cpu.set_L(0x00);
            cpu.set_IFF1(iff1);
            cpu.set_IFF2(!iff1);
            cpu.set_halted(halted);
            cpu.get_bus()->ram[0x0066] = 0x3E; // LD A, 0x99 (must NOT execute)
            cpu.get_bus()->ram[0x0067] = 0x99;
            cpu.request_NMI();
            cpu.get_bus()->clear_log();

            Z80::ICPU* icpu = &cpu;
            bool accepted = icpu->accept_pending_interrupt();

            auto expected = build_expected({
                {BC::DiscardedFetch, PC, 4},
                {BC::Internal, IR1, 1},
                {BC::MemoryWrite, 0xBFFF, 3},
                {BC::MemoryWrite, 0xBFFE, 3}
            });
            std::vector<std::pair<uint16_t, long long>> expected_reads = {{PC, 2}};
            std::string tag = std::string("accept NMI (halted=") + (halted ? "1" : "0") +
                              ", iff1=" + (iff1 ? "1" : "0") + ")";
            check(accepted && cpu.get_PC() == 0x0066 && cpu.get_WZ() == 0x0066 &&
                      cpu.get_SP() == 0xBFFE && cpu.get_R() == 0x86 &&
                      cpu.get_IFF1() == false && cpu.get_IFF2() == iff1 &&
                      !cpu.is_NMI_pending() && !cpu.is_halted() &&
                      cpu.get_ticks() == 11 && cpu.get_A() == 0xFF &&
                      cpu.get_bus()->ram[0xBFFF] == 0x12 && cpu.get_bus()->ram[0xBFFE] == 0x34 &&
                      cpu.get_bus()->events == expected && cpu.get_bus()->read_calls == expected_reads,
                  tag, format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
        }
    }

    // 2. IRQ IM 0 (RST 10H), normal and from HALT
    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_A(0xAA);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(0);
        cpu.set_halted(halted);
        cpu.get_bus()->ram[0x0010] = 0x3E; // LD A, 0x55 (must NOT execute)
        cpu.get_bus()->ram[0x0011] = 0x55;
        cpu.request_interrupt(0xD7); // RST 10H
        cpu.get_bus()->clear_log();

        bool accepted = cpu.accept_pending_interrupt();

        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3},
            {BC::MemoryWrite, 0xBFFE, 3}
        });
        std::string tag = std::string("accept IRQ IM 0 (halted=") + (halted ? "1" : "0") + ")";
        check(accepted && cpu.get_PC() == 0x0010 && cpu.get_WZ() == 0x0010 &&
                  cpu.get_SP() == 0xBFFE && cpu.get_R() == 0x86 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false &&
                  !cpu.is_IRQ_requested() && !cpu.is_halted() &&
                  cpu.get_ticks() == 13 && cpu.get_A() == 0xAA &&
                  cpu.get_bus()->ram[0xBFFF] == 0x12 && cpu.get_bus()->ram[0xBFFE] == 0x34 &&
                  cpu.get_bus()->events == expected && cpu.get_bus()->read_calls.empty(),
              tag, format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // 3. IRQ IM 1, normal and from HALT
    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_A(0xAB);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(1);
        cpu.set_halted(halted);
        cpu.get_bus()->ram[0x0038] = 0x3E; // LD A, 0x77 (must NOT execute)
        cpu.get_bus()->ram[0x0039] = 0x77;
        cpu.request_interrupt(0xFF);
        cpu.get_bus()->clear_log();

        bool accepted = cpu.accept_pending_interrupt();

        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3},
            {BC::MemoryWrite, 0xBFFE, 3}
        });
        std::string tag = std::string("accept IRQ IM 1 (halted=") + (halted ? "1" : "0") + ")";
        check(accepted && cpu.get_PC() == 0x0038 && cpu.get_WZ() == 0x0038 &&
                  cpu.get_SP() == 0xBFFE && cpu.get_R() == 0x86 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false &&
                  !cpu.is_IRQ_requested() && !cpu.is_halted() &&
                  cpu.get_ticks() == 13 && cpu.get_A() == 0xAB &&
                  cpu.get_bus()->ram[0xBFFF] == 0x12 && cpu.get_bus()->ram[0xBFFE] == 0x34 &&
                  cpu.get_bus()->events == expected && cpu.get_bus()->read_calls.empty(),
              tag, format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // 4. IRQ IM 2, normal and from HALT
    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_A(0xAC);
        cpu.set_IFF1(true);
        cpu.set_IFF2(true);
        cpu.set_IRQ_mode(2);
        cpu.set_halted(halted);
        cpu.get_bus()->ram[0x4004] = 0x78;
        cpu.get_bus()->ram[0x4005] = 0x56;
        cpu.get_bus()->ram[0x5678] = 0x3E; // LD A, 0x33 (must NOT execute)
        cpu.get_bus()->ram[0x5679] = 0x33;
        cpu.request_interrupt(0x04);
        cpu.get_bus()->clear_log();

        bool accepted = cpu.accept_pending_interrupt();

        auto expected = build_expected({
            {BC::InterruptAck, PC, 6},
            {BC::Internal, IR1, 1},
            {BC::MemoryWrite, 0xBFFF, 3},
            {BC::MemoryWrite, 0xBFFE, 3},
            {BC::MemoryRead, 0x4004, 3},
            {BC::MemoryRead, 0x4005, 3}
        });
        std::vector<std::pair<uint16_t, long long>> expected_reads = {{0x4004, 15}, {0x4005, 18}};
        std::string tag = std::string("accept IRQ IM 2 (halted=") + (halted ? "1" : "0") + ")";
        check(accepted && cpu.get_PC() == 0x5678 && cpu.get_WZ() == 0x5678 &&
                  cpu.get_SP() == 0xBFFE && cpu.get_R() == 0x86 &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == false &&
                  !cpu.is_IRQ_requested() && !cpu.is_halted() &&
                  cpu.get_ticks() == 19 && cpu.get_A() == 0xAC &&
                  cpu.get_bus()->ram[0xBFFF] == 0x12 && cpu.get_bus()->ram[0xBFFE] == 0x34 &&
                  cpu.get_bus()->events == expected && cpu.get_bus()->read_calls == expected_reads,
              tag, format_events(cpu.get_bus()->events) + " | " + format_reads(cpu.get_bus()->read_calls));
    }

    // 5. No-op cases: no interrupt (normal/halted), IRQ with IFF1=0 (normal/halted), immediately after EI
    auto check_no_effect = [](RecCPU& cpu, const std::string& label) {
        cpu.get_bus()->clear_log();
        auto before_state = cpu.save_state();
        auto before_ram = cpu.get_bus()->ram;
        bool accepted = cpu.accept_pending_interrupt();
        auto after_state = cpu.save_state();
        check(!accepted && states_equal(before_state, after_state) &&
                  cpu.get_bus()->ram == before_ram &&
                  cpu.get_bus()->events.empty() && cpu.get_bus()->read_calls.empty(),
              label);
    };

    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_IFF1(true);
        cpu.set_halted(halted);
        check_no_effect(cpu, std::string("accept no-op without interrupt (halted=") + (halted ? "1" : "0") + ")");
    }
    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_IFF1(false);
        cpu.set_IRQ_mode(1);
        cpu.set_halted(halted);
        cpu.request_interrupt(0xFF);
        check_no_effect(cpu, std::string("accept no-op IRQ with IFF1=0 (halted=") + (halted ? "1" : "0") + ")");
    }
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0xFB, 0x00}, I, R); // EI; NOP
        cpu.set_IRQ_mode(1);
        cpu.step(); // executes EI -> IFF1=true, EI_executed=true
        cpu.request_interrupt(0xFF);
        check(cpu.is_EI_executed() && cpu.get_IFF1(), "precondition: EI sets IFF1 and EI_executed");
        check_no_effect(cpu, "accept no-op immediately after EI leaves EI_executed intact and adds no ticks");
    }
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0xFB, 0x00}, I, R); // EI; NOP (no IRQ requested)
        cpu.step();
        check(cpu.is_EI_executed(), "precondition: EI sets EI_executed without IRQ");
        check_no_effect(cpu, "accept no-op after EI without IRQ leaves EI_executed intact");
    }

    // 6. Priority: NMI takes precedence over IRQ (normal, halted, and after EI)
    for (bool halted : {false, true}) {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IFF2(false);
        cpu.set_IRQ_mode(1);
        cpu.set_halted(halted);
        cpu.get_bus()->ram[0x0066] = 0x3E; // LD A, 0x11 (must NOT execute)
        cpu.get_bus()->ram[0x0067] = 0x11;
        cpu.request_interrupt(0xFF);
        cpu.request_NMI();
        cpu.get_bus()->clear_log();

        bool accepted = cpu.accept_pending_interrupt();
        std::string tag = std::string("NMI takes priority over IRQ (halted=") + (halted ? "1" : "0") + ")";
        check(accepted && cpu.get_PC() == 0x0066 && cpu.get_ticks() == 11 &&
                  !cpu.is_NMI_pending() && cpu.is_IRQ_requested() &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == true &&
                  !cpu.is_halted() && cpu.get_A() == 0x33,
              tag);
    }
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0xFB, 0x00}, I, R); // EI; NOP
        cpu.set_SP(SP);
        cpu.set_IRQ_mode(1);
        cpu.step(); // EI
        cpu.request_interrupt(0xFF);
        cpu.request_NMI();
        cpu.get_bus()->clear_log();

        bool accepted = cpu.accept_pending_interrupt();
        check(accepted && cpu.get_PC() == 0x0066 && cpu.get_ticks() == 15 &&
                  !cpu.is_NMI_pending() && cpu.is_IRQ_requested() &&
                  cpu.get_IFF1() == false && cpu.get_IFF2() == true &&
                  cpu.is_EI_executed() == true,
              "NMI accepted immediately after EI (matches operate() NMI-first order)");
    }

    // 7. Equivalence: accept_pending_interrupt() followed by step() matches direct step()
    auto assert_equiv = [](const std::string& label,
                           const std::function<void(RecCPU&)>& setup,
                           bool expect_accepted) {
        RecCPU a, b;
        setup(a);
        setup(b);
        a.get_bus()->clear_log();
        b.get_bus()->clear_log();

        bool accepted = a.accept_pending_interrupt();
        a.step();
        b.step();

        auto sa = a.save_state();
        auto sb = b.save_state();
        check(accepted == expect_accepted &&
                  states_equal(sa, sb) &&
                  a.get_ticks() == b.get_ticks() &&
                  a.get_bus()->events == b.get_bus()->events &&
                  a.get_bus()->read_calls == b.get_bus()->read_calls &&
                  a.get_bus()->ram == b.get_bus()->ram,
              label,
              format_events(a.get_bus()->events) + " vs " + format_events(b.get_bus()->events));
    };

    assert_equiv("equiv: NMI (normal)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.get_bus()->ram[0x0066] = 0x3C; // INC A
        cpu.request_NMI();
    }, true);
    assert_equiv("equiv: NMI (halted)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_halted(true);
        cpu.get_bus()->ram[0x0066] = 0x3C;
        cpu.request_NMI();
    }, true);
    assert_equiv("equiv: IRQ IM 0 (normal)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(0);
        cpu.get_bus()->ram[0x0010] = 0x3C;
        cpu.request_interrupt(0xD7);
    }, true);
    assert_equiv("equiv: IRQ IM 0 (halted)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(0);
        cpu.set_halted(true);
        cpu.get_bus()->ram[0x0010] = 0x3C;
        cpu.request_interrupt(0xD7);
    }, true);
    assert_equiv("equiv: IRQ IM 1 (normal)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(1);
        cpu.get_bus()->ram[0x0038] = 0x3C;
        cpu.request_interrupt(0xFF);
    }, true);
    assert_equiv("equiv: IRQ IM 1 (halted)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(1);
        cpu.set_halted(true);
        cpu.get_bus()->ram[0x0038] = 0x3C;
        cpu.request_interrupt(0xFF);
    }, true);
    assert_equiv("equiv: IRQ IM 2 (normal)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(2);
        cpu.get_bus()->ram[0x4004] = 0x78;
        cpu.get_bus()->ram[0x4005] = 0x56;
        cpu.get_bus()->ram[0x5678] = 0x3C;
        cpu.request_interrupt(0x04);
    }, true);
    assert_equiv("equiv: IRQ IM 2 (halted)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(2);
        cpu.set_halted(true);
        cpu.get_bus()->ram[0x4004] = 0x78;
        cpu.get_bus()->ram[0x4005] = 0x56;
        cpu.get_bus()->ram[0x5678] = 0x3C;
        cpu.request_interrupt(0x04);
    }, true);
    assert_equiv("equiv: NMI + IRQ both pending", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(1);
        cpu.get_bus()->ram[0x0066] = 0x3C;
        cpu.request_interrupt(0xFF);
        cpu.request_NMI();
    }, true);
    assert_equiv("equiv: no pending interrupt (normal instruction)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x3E, 0x42}, I, R); // LD A, 0x42
    }, false);
    assert_equiv("equiv: no pending interrupt (halted cycle)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x00}, I, R);
        cpu.set_halted(true);
    }, false);
    assert_equiv("equiv: IRQ requested with IFF1=0", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0x3C}, I, R); // INC A
        cpu.set_IFF1(false);
        cpu.set_IRQ_mode(1);
        cpu.request_interrupt(0xFF);
    }, false);
    assert_equiv("equiv: after EI with IRQ pending (next instruction runs first)", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0xFB, 0x3C}, I, R); // EI; INC A
        cpu.set_SP(SP);
        cpu.set_IRQ_mode(1);
        cpu.get_bus()->ram[0x0038] = 0x00;
        cpu.step(); // EI
        cpu.request_interrupt(0xFF);
    }, false);
    assert_equiv("equiv: after EI followed by HALT with IRQ pending", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0xFB, 0x76}, I, R); // EI; HALT
        cpu.set_SP(SP);
        cpu.set_IRQ_mode(1);
        cpu.get_bus()->ram[0x0038] = 0x00;
        cpu.step(); // EI
        cpu.request_interrupt(0xFF);
    }, false);
    assert_equiv("equiv: after EI with no interrupt", [&](RecCPU& cpu) {
        init_cpu(cpu, PC, {0xFB, 0x3C}, I, R); // EI; INC A
        cpu.step(); // EI
    }, false);

    // 8. After EI + deferred step(), the next accept_pending_interrupt() accepts the IRQ
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0xFB, 0x3C}, I, R); // EI; INC A
        cpu.set_SP(SP);
        cpu.set_IRQ_mode(1);
        cpu.get_bus()->ram[0x0038] = 0x3D; // DEC A (must NOT execute)
        cpu.step(); // EI
        cpu.request_interrupt(0xFF);
        bool first = cpu.accept_pending_interrupt();
        cpu.step(); // executes INC A, clears EI_executed
        bool second = cpu.accept_pending_interrupt();
        check(!first && second && cpu.get_PC() == 0x0038 && cpu.get_A() == 0x34 && !cpu.is_EI_executed(),
              "after EI + one instruction, subsequent accept_pending_interrupt() takes IRQ");
    }

    // 9. Debugger hooks: before/after NMI/IRQ fire, before/after step do NOT fire
    {
        using DbgCPU = Z80::CPU<RecordingBus, Z80::StandardEvents, TraceDebugger>;
        DbgCPU cpu;
        cpu.reset();
        cpu.set_PC(PC);
        cpu.set_SP(SP);
        cpu.set_IFF1(true);
        cpu.set_IRQ_mode(1);
        cpu.request_NMI();
        cpu.get_debugger()->reset();
        bool nmi_ok = cpu.accept_pending_interrupt();
        check(nmi_ok && cpu.get_debugger()->before_nmi_calls == 1 && cpu.get_debugger()->after_nmi_calls == 1 &&
                  cpu.get_debugger()->before_step_calls == 0 && cpu.get_debugger()->after_step_calls == 0,
              "accept NMI calls before_NMI/after_NMI and not before_step/after_step");

        cpu.set_IFF1(true);
        cpu.request_interrupt(0xFF);
        cpu.get_debugger()->reset();
        bool irq_ok = cpu.accept_pending_interrupt();
        check(irq_ok && cpu.get_debugger()->before_irq_calls == 1 && cpu.get_debugger()->after_irq_calls == 1 &&
                  cpu.get_debugger()->before_step_calls == 0 && cpu.get_debugger()->after_step_calls == 0,
              "accept IRQ calls before_IRQ/after_IRQ and not before_step/after_step");

        cpu.get_debugger()->reset();
        bool none_ok = cpu.accept_pending_interrupt();
        check(!none_ok && cpu.get_debugger()->before_nmi_calls == 0 && cpu.get_debugger()->after_nmi_calls == 0 &&
                  cpu.get_debugger()->before_irq_calls == 0 && cpu.get_debugger()->after_irq_calls == 0 &&
                  cpu.get_debugger()->before_step_calls == 0 && cpu.get_debugger()->after_step_calls == 0,
              "accept no-op calls no debugger hooks");
    }
}

static void test_z80n_jp_c_io_cycle() {
    using NextRecCPU = Z80::CPU<RecordingBus, Z80::StandardEvents, Z80::StandardDebugger, true>;
    NextRecCPU cpu;
    cpu.reset();
    cpu.get_bus()->ram[0x8000] = 0xED;
    cpu.get_bus()->ram[0x8001] = 0x98;
    cpu.set_PC(0x8000);
    cpu.set_BC(0xAB34);
    cpu.set_A(0x11);
    cpu.set_F(0xA5);
    cpu.set_I(0x55);
    cpu.set_R(0x10);
    cpu.get_bus()->in_value = 0x12;
    cpu.get_bus()->clear_log();

    int ticks = cpu.step();

    check(ticks == 13, "JP (C) total ticks 13", "got " + std::to_string(ticks));
    check(cpu.get_PC() == 0x8480, "JP (C) target uses port data and post-fetch PC");
    check(cpu.get_F() == 0xA5, "JP (C) preserves F");
    check(cpu.get_C() == 0x34, "JP (C) preserves C");
    check(cpu.get_bus()->in_calls.size() == 1, "JP (C) calls in once");
    if (cpu.get_bus()->in_calls.size() == 1)
        check(cpu.get_bus()->in_calls[0].first == 0xAB34 && cpu.get_bus()->in_calls[0].second == 11,
              "JP (C) reads full BC port through normal I/O path",
              "got " + std::to_string(cpu.get_bus()->in_calls[0].first) +
                  " at " + std::to_string(cpu.get_bus()->in_calls[0].second));

    int io_reads = 0;
    bool io_port_ok = false;
    bool memory_write_seen = false;
    bool io_write_seen = false;
    for (const auto& ev : cpu.get_bus()->events) {
        if (ev.cycle == Z80::BusCycle::IORead) {
            ++io_reads;
            io_port_ok = (ev.address == 0xAB34);
        }
        if (ev.cycle == Z80::BusCycle::MemoryWrite)
            memory_write_seen = true;
        if (ev.cycle == Z80::BusCycle::IOWrite)
            io_write_seen = true;
    }
    check(io_reads == 1 && io_port_ok, "JP (C) emits one IORead notification on port BC",
          format_events(cpu.get_bus()->events));
    check(!memory_write_seen && !io_write_seen, "JP (C) performs no writes",
          format_events(cpu.get_bus()->events));
}

struct MemoryCycle {
    Z80::BusCycle cycle;
    uint16_t address;

    bool operator==(const MemoryCycle& other) const {
        return cycle == other.cycle && address == other.address;
    }
};

static std::vector<MemoryCycle> memory_cycles(const std::vector<BusEvent>& events) {
    std::vector<MemoryCycle> out;
    for (const auto& ev : events)
        if (ev.cycle != Z80::BusCycle::Internal)
            out.push_back({ev.cycle, ev.address});
    return out;
}

static std::string format_memory_cycles(const std::vector<MemoryCycle>& cycles) {
    std::ostringstream oss;
    for (size_t i = 0; i < cycles.size(); ++i) {
        if (i) oss << ", ";
        oss << cycle_name(cycles[i].cycle) << "@0x" << std::hex << cycles[i].address;
    }
    return oss.str();
}

static void check_cycle_kinds(const std::string& name, RecCPU& cpu, const std::vector<MemoryCycle>& expected) {
    auto actual = memory_cycles(cpu.get_bus()->events);
    check(actual == expected, "cycle kinds: " + name,
          "expected [" + format_memory_cycles(expected) + "], got [" + format_memory_cycles(actual) + "]");
}

static void check_step_cycle_kinds(const std::string& name, const std::vector<uint8_t>& code,
                                   const std::vector<MemoryCycle>& expected) {
    RecCPU cpu;
    init_cpu(cpu, 0x1000, code);
    cpu.step();
    check_cycle_kinds(name, cpu, expected);
}

static void test_cycle_kinds() {
    using BC = Z80::BusCycle;
    const uint16_t PC = 0x1000;

    check_step_cycle_kinds("opcode", {0x00}, {{BC::OpcodeFetch, PC}});
    check_step_cycle_kinds("CB prefix", {0xCB, 0x00}, {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1}});
    check_step_cycle_kinds("ED prefix", {0xED, 0x44}, {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1}});
    check_step_cycle_kinds("DD prefix", {0xDD, 0x23}, {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1}});
    check_step_cycle_kinds("FD prefix", {0xFD, 0x23}, {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1}});

    check_step_cycle_kinds("DDCB displacement and last byte", {0xDD, 0xCB, 0x04, 0x46},
                           {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1},
                            {BC::OperandRead, PC + 2}, {BC::OperandRead, PC + 3},
                            {BC::MemoryRead, 0x7004}});
    check_step_cycle_kinds("FDCB displacement and last byte", {0xFD, 0xCB, 0x02, 0xC6},
                           {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1},
                            {BC::OperandRead, PC + 2}, {BC::OperandRead, PC + 3},
                            {BC::MemoryRead, 0x7102}, {BC::MemoryWrite, 0x7102}});
    check_step_cycle_kinds("DD displacement", {0xDD, 0x46, 0x05},
                           {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1},
                            {BC::OperandRead, PC + 2}, {BC::MemoryRead, 0x7005}});

    check_step_cycle_kinds("8-bit operand", {0x06, 0x12}, {{BC::OpcodeFetch, PC}, {BC::OperandRead, PC + 1}});
    check_step_cycle_kinds("16-bit operand", {0x01, 0x34, 0x12},
                           {{BC::OpcodeFetch, PC}, {BC::OperandRead, PC + 1}, {BC::OperandRead, PC + 2}});
    check_step_cycle_kinds("ED 16-bit operand and data", {0xED, 0x4B, 0x50, 0x81},
                           {{BC::OpcodeFetch, PC}, {BC::OpcodeFetch, PC + 1},
                            {BC::OperandRead, PC + 2}, {BC::OperandRead, PC + 3},
                            {BC::MemoryRead, 0x8150}, {BC::MemoryRead, 0x8151}});
    check_step_cycle_kinds("16-bit operand then data", {0x3A, 0x50, 0x81},
                           {{BC::OpcodeFetch, PC}, {BC::OperandRead, PC + 1}, {BC::OperandRead, PC + 2},
                            {BC::MemoryRead, 0x8150}});

    check_step_cycle_kinds("read through (HL)", {0x7E}, {{BC::OpcodeFetch, PC}, {BC::MemoryRead, 0x8000}});
    check_step_cycle_kinds("read from stack", {0xC1},
                           {{BC::OpcodeFetch, PC}, {BC::MemoryRead, 0xC000}, {BC::MemoryRead, 0xC001}});

    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x76, 0x00});
        cpu.step();
        cpu.step();
        cpu.step();
        check_cycle_kinds("HALT", cpu,
                          {{BC::OpcodeFetch, PC}, {BC::DiscardedFetch, PC + 1}, {BC::DiscardedFetch, PC + 1}});
    }
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x00});
        cpu.get_bus()->ram[0x0066] = 0x00;
        cpu.request_NMI();
        cpu.step();
        check_cycle_kinds("NMI", cpu,
                          {{BC::DiscardedFetch, PC}, {BC::MemoryWrite, 0xBFFF}, {BC::MemoryWrite, 0xBFFE},
                           {BC::OpcodeFetch, 0x0066}});
    }
    {
        RecCPU cpu;
        init_cpu(cpu, PC, {0x76, 0x00});
        cpu.get_bus()->ram[0x0066] = 0x00;
        cpu.step();
        cpu.step();
        cpu.request_NMI();
        cpu.step();
        check_cycle_kinds("NMI during HALT", cpu,
                          {{BC::OpcodeFetch, PC}, {BC::DiscardedFetch, PC + 1}, {BC::DiscardedFetch, PC + 1},
                           {BC::MemoryWrite, 0xBFFF}, {BC::MemoryWrite, 0xBFFE}, {BC::OpcodeFetch, 0x0066}});
    }
}

int main() {
    std::cout << "Running Z80 Bus Cycle / IO / HALT Tests...\n";

    test_all_table_groups();
    test_interrupt_acceptance();
    test_accept_pending_interrupt();
    test_memory_contention_examples();
    test_io_contention_and_timing();
    test_halt_and_run_step_equivalence();
    test_compile_time_compatibility();
    test_z80n_jp_c_io_cycle();
    test_cycle_kinds();

    std::cout << "Tests passed: " << tests_passed << "\n";
    std::cout << "Tests failed: " << tests_failed << "\n";
    return tests_failed > 0 ? 1 : 0;
}
