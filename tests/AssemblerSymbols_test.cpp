// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

namespace {
struct OrderCompiledProgram {
    bool success = false;
    std::string error;
    uint16_t start_address = 0;
    std::vector<uint8_t> bytes;
    std::map<std::string, Z80::Assembler<Z80::StandardBus>::SymbolInfo> symbols;
};

OrderCompiledProgram compile_order_program(const std::string& code, const Z80::Assembler<Z80::StandardBus>::Config& config = Z80::Assembler<Z80::StandardBus>::Config(), const std::map<std::string, std::vector<uint8_t>>& binaries = {}) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    for (const auto& entry : binaries)
        file_provider.add_binary_source(entry.first, entry.second);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
    OrderCompiledProgram result;
    try {
        assembler.compile("main.asm", 0x0000);
        result.success = true;
    } catch (const std::runtime_error& e) {
        result.error = e.what();
        return result;
    }
    auto blocks = assembler.get_blocks();
    if (!blocks.empty()) {
        result.start_address = blocks[0].start_address;
        uint16_t next = result.start_address;
        for (const auto& block : blocks) {
            if (block.start_address != next)
                break;
            for (size_t i = 0; i < block.size; ++i)
                result.bytes.push_back(bus.peek(static_cast<uint16_t>(next + i)));
            next = static_cast<uint16_t>(next + block.size);
        }
    }
    result.symbols = assembler.get_symbols();
    return result;
}

std::string first_error_line(const std::string& error) {
    const size_t newline = error.find('\n');
    return newline == std::string::npos ? error : error.substr(0, newline);
}

bool has_order_symbol(const OrderCompiledProgram& program, const std::string& name, int64_t value, bool label) {
    auto it = program.symbols.find(name);
    return it != program.symbols.end() && it->second.value == value && it->second.label == label;
}

using OrderPassPoint = std::pair<int, size_t>;

bool compile_order_trace(const std::string& code, const Z80::Assembler<Z80::StandardBus>::Config& config, std::vector<OrderPassPoint>& trace, std::string& error) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    TestAssembler assembler(&bus, &file_provider, config);
    assembler.public_add_custom_directive("TRACE", [&](TestAssembler::IPhasePolicy& policy, const std::vector<TestAssembler::Strings::Tokens::Token>&) {
        trace.push_back({policy.context().phase_index, policy.context().source.current_pass});
    });
    try {
        assembler.compile("main.asm", 0x0000);
        return true;
    } catch (const std::runtime_error& e) {
        error = e.what();
        return false;
    }
}
}

TEST_CASE(LabelsAndExpressions) {
    std::string code = R"(
        ORG 0x100
    START:
        LD A, 5
        LD B, A
        ADD A, B
        LD (VALUE), A ; VALUE is at 0x10A (physical)
        JP FINISH     ; FINISH is at 0x10B (physical)
    VALUE:
        DB 0
    FINISH:
        HALT
    )";
    std::vector<uint8_t> expected = {
        0x3E, 0x05,       // LD A, 5
        0x47,             // LD B, A
        0x80,             // ADD A, B
        0x32, 0x0A, 0x01, // LD (VALUE), A
        0xC3, 0x0B, 0x01, // JP END
        0x00,             // DB 0
        0x76              // HALT
    };

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    bool success = assembler.compile("main.asm");
    assert(success && "Compilation with labels failed");

    auto blocks = assembler.get_blocks();
    
    // Calculate total size of contiguous blocks
    size_t total_size = 0;
    if (!blocks.empty()) {
        assert(blocks[0].start_address == 0x100 && "Block should start at 0x100");
        for(const auto& b : blocks) total_size += b.size;
    } else {
        assert(false && "No blocks generated");
    }

    assert(total_size == expected.size() && "Incorrect compiled size");

    bool mismatch = false;
    for (size_t i = 0; i < expected.size(); ++i) {
        if (bus.peek(0x100 + i) != expected[i]) {
            mismatch = true;
            break;
        }
    }

    if (mismatch) {
        std::cerr << "Assertion failed: Byte mismatch for 'LabelsAndExpressions' test\n";
        std::cerr << "  Expected: ";
        for (uint8_t byte : expected) std::cerr << std::hex << std::setw(2) << std::setfill('0') << (int)byte << " ";
        std::cerr << "\n  Got:      ";
        for (size_t i = 0; i < expected.size(); ++i) std::cerr << std::hex << std::setw(2) << std::setfill('0') << (int)bus.peek(0x100 + i) << " ";
        std::cerr << std::dec << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }
}

TEST_CASE(EQUAndSETDirectives) {
    ASSERT_CODE(R"(
        PORTA EQU 0x10
        VAL EQU 5
        LD A, VAL
        OUT (PORTA), A
    )", {
        0x3E, 0x05, // LD A, 5
        0xD3, 0x10  // OUT (0x10), A
    });

    // Test redefinition with EQU should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        VALUE EQU 10
        VALUE EQU 20
    )", "Duplicate symbol definition: VALUE");
}

TEST_CASE(LabelWithColonAndAssignment) {
    // EQU with colon
    ASSERT_CODE(R"(
        MY_CONST: EQU 0x55
        LD A, MY_CONST
    )", {0x3E, 0x55});

    // SET with colon
    ASSERT_CODE(R"(
        MY_VAR: SET 0xAA
        LD B, MY_VAR
    )", {0x06, 0xAA});

    // = with colon
    ASSERT_CODE(R"(
        MY_VAL: = 0x33
        LD C, MY_VAL
    )", {0x0E, 0x33});

    // DEFL with colon
    ASSERT_CODE(R"(
        MY_DEFL: DEFL 0x44
        LD D, MY_DEFL
    )", {0x16, 0x44});
}

TEST_CASE(SETDirective) {
    // Basic SET
    ASSERT_CODE(R"(
        VALUE SET 10
        LD A, VALUE
    )", {0x3E, 10});

    // Redefinition with SET
    ASSERT_CODE(R"(
        VALUE SET 10
        VALUE SET 20
        LD A, VALUE
    )", {0x3E, 20});

    // SET with forward reference
    ASSERT_CODE(R"(
        VALUE_A SET VALUE_B + 1
        LD A, VALUE_A
        VALUE_B SET 5
    )", {0x3E, 6});

    // Mixing EQU and SET (should fail if EQU is redefined)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("VAL EQU 1\nVAL SET 2", "Cannot redefine constant symbol: VAL");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("VAL SET 1\nVAL EQU 2", "Duplicate symbol definition: VAL");
}

// B53 regression: symbols defined before the error leaked; only LeakSanitizer shows it.
TEST_CASE(SymbolsAreReleasedWhenAnyPhaseFails) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("START EQU 1\nVAL EQU 1\nVAL SET 2", "Cannot redefine constant symbol: VAL");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("START EQU 1\nLD A, START\nIF 1", "Unterminated conditional compilation block (missing ENDIF).");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("START EQU 1\nLD A, START\nJP NOWHERE", "Invalid expression or unknown operand: 'NOWHERE'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("START: NOP\nJR START+200", "JR jump target out of range.");
}

namespace {
std::string compile_outcome(TestAssembler& assembler, Z80::StandardBus& bus, MockFileProvider& file_provider, const std::string& code, const Z80::Assembler<Z80::StandardBus>::InstructionOptions* options = nullptr) {
    file_provider.add_source("main.asm", code);
    std::ostringstream outcome;
    try {
        assembler.compile("main.asm", 0x8000, options);
    } catch (const std::runtime_error& e) {
        return std::string("error: ") + e.what();
    }
    for (const auto& block : assembler.get_blocks()) {
        outcome << "block " << block.start_address << " " << block.is_code << ":";
        for (size_t i = 0; i < block.size; ++i)
            outcome << " " << int(bus.peek(static_cast<uint16_t>(block.start_address + i)));
        outcome << "\n";
    }
    for (const auto& symbol : assembler.get_symbols())
        outcome << "symbol " << symbol.first << " " << symbol.second.value << " " << symbol.second.label << "\n";
    for (const auto& line : assembler.get_listing()) {
        outcome << "listing " << line.address << " " << line.source_line.line_number << ":";
        for (uint8_t byte : line.bytes)
            outcome << " " << int(byte);
        outcome << "\n";
    }
    return outcome.str();
}

void ASSERT_SECOND_COMPILE_MATCHES_NEW_ASSEMBLER(const std::string& first, const std::string& second) {
    Z80::StandardBus reused_bus;
    MockFileProvider reused_files;
    TestAssembler reused(&reused_bus, &reused_files);
    compile_outcome(reused, reused_bus, reused_files, first);
    const std::string reused_outcome = compile_outcome(reused, reused_bus, reused_files, second);
    Z80::StandardBus new_bus;
    MockFileProvider new_files;
    TestAssembler fresh(&new_bus, &new_files);
    const std::string new_outcome = compile_outcome(fresh, new_bus, new_files, second);
    CHECK_TEST(reused_outcome == new_outcome, "Second compile after:\n" + first + "\n---\nof:\n" + second + "\n---\nreused: " + reused_outcome + "\nnew: " + new_outcome);
}
}

TEST_CASE(SecondCompileOnSameAssemblerMatchesNewAssembler) {
    const std::vector<std::string> programs = {
        "L1: NOP\nM MACRO\n    REPT 2\n    DB 1/0\n    ENDR\n    ENDM\n    M\n",
        "L1: NOP\nM MACRO\n    REPT 2\n    DB 1\n    ENDR\n    ENDM\n    M\n",
        "NOP\n",
        "/* open\nNOP\n",
        "INCLUDE \"missing.asm\"\n",
        "VAL EQU 1\nVAL SET 2\n",
        "IF 1\nNOP\n",
        "JP NOWHERE\n",
        "P1 PROC\nY: NOP\n LD A, 1/0\n ENDP\n",
        "P1 PROC\nY: NOP\n ENDP\nY: NOP\nJP Y\n",
        "CNT = 0\n WHILE CNT < 3\nCNT = CNT + 1\n DB CNT\n DB 1/(CNT-2)\n ENDW\n",
        "CNT = 0\n WHILE CNT < 3\nCNT = CNT + 1\n DB CNT\n ENDW\n",
        "OPTION PUSH\nOPTION +Z80N\nNOP\nJP NOWHERE\n",
        "OPTIMIZE PUSH\nOPTIMIZE SIZE\nLD A,0\nJP NOWHERE\n",
        "SWAPNIB\nLD A,0\n",
        "St STRUCT\n x BYTE 1\n y BYTE 1/0\nSt ENDS\n",
        "St STRUCT\n x BYTE 1\nSt ENDS\ninst St\n",
        "N MACRO\n IF 1\n DB 1/0\n ENDIF\n ENDM\nO MACRO\n N\n ENDM\n O\n",
        "N MACRO\n IF 1\n DB 2\n ENDIF\n ENDM\nO MACRO\n N\n ENDM\n O\n",
        "G1: NOP\n.l: DB 1/0\n",
        ".l: NOP\nJP .l\n",
        "W = 0\n WHILE W < 2\n REPT 2\n DB W/0\n ENDR\nW = W + 1\n ENDW\n",
    };
    for (const auto& first : programs)
        for (const auto& second : programs)
            ASSERT_SECOND_COMPILE_MATCHES_NEW_ASSEMBLER(first, second);
}

TEST_CASE(SecondCompileKeepsCustomDefinitionsAndUsesItsOwnOptions) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    TestAssembler assembler(&bus, &file_provider);
    assembler.public_add_custom_constant("MY_CONST", 123.0);
    assembler.public_add_custom_directive("FOURTY_TWO", &TestAssembler::fourty_two_handler);
    Z80::Assembler<Z80::StandardBus>::InstructionOptions z80n;
    z80n.enable_z80n = true;
    compile_outcome(assembler, bus, file_provider, "L1: NOP\nM MACRO\n    REPT 2\n    DB 1/0\n    ENDR\n    ENDM\n    M\n");
    const std::string outcome = compile_outcome(assembler, bus, file_provider, "DB MY_CONST\nFOURTY_TWO\nSWAPNIB\n", &z80n);
    CHECK_TEST(outcome == "block 32768 0: 123 42\nblock 32770 1: 237 35\nlisting 32768 1: 123\nlisting 32770 3: 237 35\n", "Custom constant, custom directive and options after a failed compile: " + outcome);
}

TEST_CASE(EqualsAsSetDirective) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.directives.constants.assignments_as_set = true;

    // 1. Basic usage of '=' as SET
    ASSERT_CODE_WITH_OPTS(R"( 
        VALUE = 15
        LD A, VALUE
    )", {0x3E, 15}, config);

    // 2. Redefinition using '='
    ASSERT_CODE_WITH_OPTS(R"(
        VALUE = 10
        VALUE = 20
        LD A, VALUE
    )", {0x3E, 20}, config);

    // 3. Mixing SET and '='
    ASSERT_CODE_WITH_OPTS(R"(
        VALUE SET 5
        VALUE = 10 ; Redefine with =
        LD A, VALUE
        VALUE SET 15 ; Redefine with SET
        LD B, VALUE
    )", {0x3E, 10, 0x06, 15}, config);

    // 4. Mixing EQU and '=' (should fail)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VAL EQU 1\nVAL = 2", config, "Cannot redefine constant symbol: VAL");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VAL = 1\nVAL EQU 2", config, "Duplicate symbol definition: VAL");
}

TEST_CASE(EqualsAsEquDirective) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.directives.constants.assignments_as_set = false;

    // 1. Basic usage of '=' as EQU
    ASSERT_CODE_WITH_OPTS(R"(
        VALUE = 15
        LD A, VALUE
    )", {0x3E, 15}, config);

    // 2. Redefinition using '=' should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS(R"(
        VALUE = 10
        VALUE = 20
    )", config, "Duplicate symbol definition: VALUE");

    // 3. Mixing SET and '=' should fail on redefinition
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE SET 5\nVALUE = 10", config, "Duplicate symbol definition: VALUE");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE = 10\nVALUE SET 5", config, "Cannot redefine constant symbol: VALUE");

    // 4. Using '==' (comparison) in an IF directive (true case)
    ASSERT_CODE(R"(
        VAL1 EQU 10
        VAL2 SET 10
        IF VAL1 == VAL2
            LD A, 1
        ELSE
            LD A, 0
        ENDIF
    )", {0x3E, 1});

    // 5. Using '==' (comparison) in an IF directive (false case)
    ASSERT_CODE(R"(
        VAL1 EQU 10
        VAL2 SET 11
        IF VAL1 == VAL2
            LD A, 1
        ELSE
            LD A, 0
        ENDIF
    )", {0x3E, 0});

    // 6. Using '==' (comparison) directly in a constant definition
    ASSERT_CODE(R"(
        IS_EQUAL EQU (10 == 10)
        LD A, IS_EQUAL
    )", {0x3E, 1});
}

TEST_CASE(CaseSensitivity) {
    // 1. Built-in functions and constants are case-insensitive.
    // Functions
    ASSERT_CODE("LD A, ROUND(9.5)", {0x3E, 10});
    ASSERT_CODE("LD A, round(9.5)", {0x3E, 10});
    ASSERT_CODE("LD A, RoUnD(9.5)", {0x3E, 10});
    ASSERT_CODE("LD A, SIN(0)", {0x3E, 0});
    ASSERT_CODE("LD A, sin(0)", {0x3E, 0});
    ASSERT_CODE("LD A, sIn(0)", {0x3E, 0});

    // Constants
    ASSERT_CODE("LD A, TRUE", {0x3E, 1});
    ASSERT_CODE("LD A, true", {0x3E, 1});
    ASSERT_CODE("LD A, TrUe", {0x3E, 1});
    ASSERT_CODE("LD A, MATH_PI", {0x3E, 3});
    ASSERT_CODE("LD A, math_pi", {0x3E, 3});
    ASSERT_CODE("LD A, MaTh_Pi", {0x3E, 3});

    // 2. User-defined symbols (EQU, SET, labels) are case-sensitive.
    // EQU
    ASSERT_CODE(R"(
        MyConst EQU 123
        LD A, MyConst
    )", {0x3E, 123});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyConst EQU 123\nLD A, myconst", "Invalid expression or unknown operand: 'myconst'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyConst EQU 123\nLD A, MYCONST", "Invalid expression or unknown operand: 'MYCONST'");

    // SET
    ASSERT_CODE(R"(
        MyVar SET 55
        LD A, MyVar
    )", {0x3E, 55});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyVar SET 55\nLD A, myvar", "Invalid expression or unknown operand: 'myvar'");

    // Labels
    ASSERT_CODE("MyLabel: NOP\nJP MyLabel", {0x00, 0xC3, 0x00, 0x00});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyLabel: NOP\nJP mylabel", "Invalid expression or unknown operand: 'mylabel'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyLabel: NOP\nJP MYLABEL", "Invalid expression or unknown operand: 'MYLABEL'");
}

TEST_CASE(ForwardReferences) {
    std::string code = R"(
        JP TARGET
        NOP
        NOP
    TARGET:
        LD A, 1
    )";
    std::vector<uint8_t> expected = {
        0xC3, 0x05, 0x00, // JP 0x0005
        0x00,
        0x00,
        0x3E, 0x01
    };
    ASSERT_CODE(code, expected);
}

TEST_CASE(CyclicDependency) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        VAL1 EQU VAL2
        VAL2 EQU VAL1
        LD A, VAL1
    )", "Failed to resolve all symbols after 10 passes. Undefined symbol(s): VAL1, VAL2. This may be due to circular dependencies or not enough passes.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        VAL1 EQU VAL2 + 1
        VAL2 EQU VAL1 - 1
        LD A, VAL1
    )", "Failed to resolve all symbols after 10 passes. Undefined symbol(s): VAL1, VAL2. This may be due to circular dependencies or not enough passes.");
}

TEST_CASE(ComplexForwardReferences) {
    std::string code = R"(
        ORG 0x8000

STACK_SIZE      SET 256
STACK_BASE      SET STACK_TOP - STACK_SIZE

START:
                DI                      ; F3
                LD SP, STACK_TOP        ; 31 00 90
                LD A, 10101010b         ; 3E AA
                LD A, 2*8+1             ; 3E 11
                DS COUNT                ; DS 100 -> 100 bytes of 00

; --- Stack definition ---
                DS 10                   ; 10 bytes of 00
                ORG STACK_BASE
                DS STACK_SIZE, 0xFF     ; DS 256, 0xFF
STACK_TOP:
COUNT           SET 10
                NOP
                DS COUNT, 0xAA
COUNT           SET 100
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    bool success = assembler.compile("main.asm");
    assert(success && "Complex forward reference compilation failed");

    auto symbols = assembler.get_symbols();
    assert(symbols["STACK_TOP"].value == 0x8176);
    assert(symbols["STACK_BASE"].value == 0x8076);
    assert(symbols["STACK_SIZE"].value == 0x0100);
    assert(symbols["COUNT"].value == 100);
    assert(symbols["START"].value == 0x8000);

    // Check the compiled code and data
    assert(bus.peek(0x8001) == 0x31 && bus.peek(0x8002) == 0x76 && bus.peek(0x8003) == 0x81); // LD SP, STACK_TOP (0x8176)
    assert(bus.peek(0x8008) == 0x00 && bus.peek(0x8008 + 99) == 0x00); // DS COUNT (100 bytes of 0x00)
    assert(bus.peek(0x8076) == 0xFF && bus.peek(0x8175) == 0xFF); // DS STACK_SIZE, 0xFF (256 bytes of 0xFF)
    assert(bus.peek(0x8176) == 0x00); // NOP
    assert(bus.peek(0x8177) == 0xAA && bus.peek(0x8180) == 0xAA); // DS COUNT, 0xAA (10 bytes of 0xAA)
    tests_passed++;
}

TEST_CASE(LocalLabels) {
    // Test 1: Basic forward jump to a local label
    ASSERT_CODE(R"(
        GLOBAL_START:
            NOP
            JR .local_target
            NOP
        .local_target:
            HALT
    )", {0x00, 0x18, 0x01, 0x00, 0x76});

    // Test 2: Basic backward jump to a local label
    ASSERT_CODE(R"(
        GLOBAL_START:
        .local_target:
            NOP
            JR .local_target
    )", {0x00, 0x18, 0xFD}); // JR -3 -> 0 - (0+2) = -2 (FE), but NOP is 1 byte, so 1 - (1+2) = -2 (FE). Wait, the address of JR is 1. Target is 0. 0 - (1+2) = -3 = FD. Correct.

    // Test 3: Multiple local labels within one global scope
    ASSERT_CODE(R"(
        GLOBAL_MAIN:
            .loop1:
                NOP
                JR .loop2 ; target is at 0x03, instruction is at 0x01. offset = 0x03 - (0x01+2) = 0
            .loop2:
                INC A
                JR .loop1 ; target is at 0x00, instruction is at 0x04. offset = 0x00 - (0x04+2) = -6 = 0xFA
    )", {0x00, 0x18, 0x00, 0x3C, 0x18, 0xFA});
        
    // Test 4: Reusing local label names in different global scopes
    ASSERT_CODE(R"(
        GLOBAL_ONE:
            .local_label:
                LD A, 1
                JP GLOBAL_TWO.local_label
        GLOBAL_TWO:
            .local_label:
                LD A, 2
    )", {0x3E, 0x01, 0xC3, 0x05, 0x00, 0x3E, 0x02});

    // Test 5: Attempt to define a local label without a preceding global label (should fail)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        .local_orphan:
            NOP
    )", "Local label '.local_orphan' used without a preceding global label.");

    // Test 6: Using a local label in an expression (forward reference)
    ASSERT_CODE(R"(
        GLOBAL_START:
            LD A, .data_val + 1
        .data_val:
                DB 0xAA
    )", {0x3E, 0x03, 0xAA}); // .data_val is at 0x02. .data_val+1 = 3. Correct.

    // Test 7: Redefining a local label within the same scope (should fail)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        GLOBAL_SCOPE:
            .local: NOP
            .local: NOP
    )", "Duplicate symbol definition: GLOBAL_SCOPE.local");

    // Test 8: Jump to a local label from another scope (qualified vs. unqualified)
    ASSERT_CODE(R"(
        GLOBAL_ONE:
            .local: NOP
            JP .local ; Jump to GLOBAL_ONE.local
        GLOBAL_TWO:
            .local: NOP
            JP .local ; Jump to GLOBAL_TWO.local
            JP GLOBAL_ONE.local
    )", {0x00, 0xC3, 0x00, 0x00, 0x00, 0xC3, 0x04, 0x00, 0xC3, 0x00, 0x00});

    // Test 9: Nested forward references
    ASSERT_CODE(R"(
        START:
            LD HL, .data1
            JP .end
        .data1: DB 0x11
        .data2: DB 0x22
        .end:
            LD A, .data2
    )", {
        0x21, 0x06, 0x00, // LD HL, .data1 (0x0006)
        0xC3, 0x08, 0x00, // JP .end (0x0008)
        0x11,             // .data1
        0x22,             // .data2
        0x3E, 0x07        // LD A, .data2 (value of .data2 is its address 0x07)
    });

    // Test 10: Simple local EQU
    ASSERT_CODE(R"(
        GLOBAL_SCOPE:
            .val EQU 123
            LD A, .val
    )", {0x3E, 123});

    // Test 11: Simple local SET
    ASSERT_CODE(R"(
        GLOBAL_SCOPE:
            .val SET 45
            LD A, .val
    )", {0x3E, 45});

    // Test 12: Redefining local SET
    ASSERT_CODE(R"(
        GLOBAL_SCOPE:
            .val SET 10
            LD A, .val
            .val SET 20
            LD B, .val
    )", {0x3E, 10, 0x06, 20});

    // Test 13: Reusing local EQU name in different scopes
    ASSERT_CODE(R"(
        SCOPE_A:
            .val EQU 1
            LD A, .val
        SCOPE_B:
            .val EQU 2
            LD B, .val
    )", {0x3E, 1, 0x06, 2});

    // Test 14: Using local constant outside its scope (unqualified)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        SCOPE_A:
            .val EQU 1
        SCOPE_B:
            LD A, .val ; This should resolve to SCOPE_B.val, which is not defined
    )", "Invalid expression or unknown operand: '.val' (resolved to 'SCOPE_B.val')");

    // Test 15: Using local constant with qualified name
    ASSERT_CODE(R"(
        SCOPE_A:
            .val EQU 128
        SCOPE_B:
            LD A, SCOPE_A.val
    )", {0x3E, 128});

    // Test 16: Attempt to define local EQU without a global scope
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        .my_const EQU 10
        NOP
    )", "Local label '.my_const' used without a preceding global label.");

    // Test 17: Attempt to redefine local EQU with SET
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        SCOPE_A:
            .val EQU 10
            .val SET 20
    )", "Cannot redefine constant symbol: SCOPE_A.val");
}

TEST_CASE(ForwardReferenceWithSet) {
    ASSERT_CODE(R"(
            JP TARGET
 GLOBAL_SCOPE:
            val SET 10
            LD A, val
            val SET 20
            LD B, val
TARGET:     NOP
    )", {
        0xC3, 0x07, 0x00, // JP 0x0007
        0x3E, 10,         // LD A, 10
        0x06, 20,         // LD B, 20
        0x00              // NOP
    });
}

TEST_CASE(PhaseDephaseDirectives) {
    // Test 1: Basic PHASE/DEPHASE functionality
    // Label inside PHASE should have a logical address.
    // Code should be generated at the physical address.
    std::string code1 = R"(
        ORG 0x1000
        LD A, 1         ; Physical: 0x1000, Logical: 0x1000

        PHASE 0x8000
    LOGICAL_START:      ; Should be 0x8000
        LD B, 2         ; Physical: 0x1002, Logical: 0x8000
        LD C, 3         ; Physical: 0x1004, Logical: 0x8002

        DEPHASE
    PHYSICAL_CONTINUE:  ; Should be 0x1006 (synced with physical)
        LD D, 4         ; Physical: 0x1006, Logical: 0x1006
    )";
    const std::vector<uint8_t> expected1 = {
        0x3E, 0x01, // LD A, 1 at 0x1000
        0x06, 0x02, // LD B, 2 at 0x1002
        0x0E, 0x03, // LD C, 3 at 0x1004
        0x16, 0x04  // LD D, 4 at 0x1006
    };
    Z80::StandardBus bus1;
    MockFileProvider sp1;
    sp1.add_source("main.asm", code1); // Use MockFileProvider
    Z80::Assembler<Z80::StandardBus> assembler1(&bus1, &sp1);
    assert(assembler1.compile("main.asm") && "Phase/Dephase test 1 compilation failed");
    auto symbols1 = assembler1.get_symbols();
    assert(symbols1["LOGICAL_START"].value == 0x8000);
    assert(symbols1["PHYSICAL_CONTINUE"].value == 0x1006);
    tests_passed++;

    // Test 2: Using phased labels
    std::string code2 = R"(
        ORG 0x1000
        JP LOGICAL_TARGET ; Should jump to the logical address 0x9000
        
        ORG 0x2000      ; Move physical address somewhere else
    LOGICAL_TARGET_PHYSICAL_LOCATION:
        PHASE 0x9000    ; But assemble as if it's at 0x9000
    LOGICAL_TARGET:
        NOP             ; Physical: 0x2000, Logical: 0x9000
    )";

    std::map<uint16_t, std::vector<uint8_t>> expected_blocks = {
        {0x1000, {0xC3, 0x00, 0x90}}, // JP 0x9000
        {0x2000, {0x00}}              // NOP
    };

    ASSERT_BLOCKS(code2, expected_blocks);
    
    // Test 3: DEPHASE without PHASE should not cause issues
    ASSERT_CODE("ORG 0x100\nDEPHASE\nNOP", {0x00});

    // Test 4: Check '$' and '$$' behavior
    ASSERT_CODE(R"(
        ORG 0x1000
        PHASE 0x8000
        DB $ / 256      ; Logical address high byte (0x8000 -> 0x80)
        DB $$ / 256     ; Physical address high byte (0x1000 -> 0x10)
        DEPHASE
        DB $ / 256      ; Logical address high byte (0x1002 -> 0x10)
        DB $$ / 256     ; Physical address high byte (0x1002 -> 0x10)
    )", {
        0x80, 0x10, // Inside PHASE: $ is 0x8000, $$ is 0x1000
        0x10, 0x10  // Outside PHASE: $ and $$ are both 0x1002
    });
}

TEST_CASE(ProcEndpDirectives) {
    // Test 1: Simple procedure definition and call
    ASSERT_CODE(R"(
        MyProc PROC
            LD A, 42
            RET
        ENDP
        CALL MyProc
    )", {0x3E, 42, 0xC9, 0xCD, 0x00, 0x00});

    // Test 2: Dot label inside a procedure
    ASSERT_CODE(R"(
        MyProc PROC
            JR .skip
            HALT
        .skip:
            NOP
            RET
        ENDP
        CALL MyProc
    )", {0x18, 0x01, 0x76, 0x00, 0xC9, 0xCD, 0x00, 0x00});

    // Test 3: Nested procedures and label resolution
    ASSERT_CODE(R"(
        Outer PROC
        LOCAL Inner
            LD A, 1
            CALL Outer.Inner
            RET
            Inner:
                LD B, 2
                RET
        ENDP
        CALL Outer
    )", {0x3E, 0x01, 0xCD, 0x06, 0x00, 0xC9, 0x06, 0x02, 0xC9, 0xCD, 0x00, 0x00});

    // Test 4: Dot labels refer to the nearest procedure scope
    ASSERT_CODE(R"(
        ; This test checks that a .local label refers to its own
        ; procedure scope, not an outer one.
        Outer PROC
            CALL Inner    ; Call the nested procedure
            .target:      ; This is Outer.target
                HALT
        ENDP

        Inner PROC
            JR .target    ; This should jump to Inner.target, not Outer.target
            .target:      ; This is Inner.target
                NOP
                RET
        ENDP
    )", {
        0xCD, 0x04, 0x00, // Outer: CALL Inner (to address 0x0004)
        0x76,             // Outer.target: HALT
        0x18, 0x00,       // Inner: JR .target (to address 0x0006)
        0x00,             // Inner.target: NOP
        0xC9              // RET
    });

    // Test 5: Error cases for mismatched directives
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyProc PROC", "Unterminated PROC block (missing ENDP)."); // Missing ENDP
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ENDP", "Mismatched ENDP."); // ENDP without PROC
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 1\nMyProc PROC\nENDIF\nENDP", "Mismatched ENDIF."); // Mismatched ENDIF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MyProc PROC\nIF 1\nENDP\nENDIF", "Mismatched ENDP."); // Mismatched ENDP

    // Test 6: Procedure label used in expression
    ASSERT_CODE(R"(
        MyProc PROC
            NOP
        ENDP
        LD HL, MyProc
    )", {0x00, 0x21, 0x00, 0x00});

    // Test 7: Global label, then procedure with same-named dot label
    ASSERT_CODE(R"(
        ; This test ensures that a .local label inside a PROC
        ; refers to its own scope, not a global one.
        Global:
            JP .local           ; Jumps to Global.local
        .local:
            NOP
            JP Proc             ; Jump to the procedure

        Proc PROC
            JP .local           ; Jumps to Proc.local
        .local:
            HALT
        ENDP
    )", {
        0xC3, 0x03, 0x00, // Global: JP .local (to 0x0003)
        0x00,             // Global.local: NOP
        0xC3, 0x07, 0x00, // JP Proc (to 0x0007)
        0xC3, 0x0A, 0x00, // Proc: JP .local (to 0x000A)
        0x76              // Proc.local: HALT
    });
}

TEST_CASE(ProcEndpNameValidation) {
    // 1. Simple matching names
    ASSERT_CODE(R"(
        Main PROC
            NOP
        Main ENDP
    )", {0x00});

    // 2. Mismatched names (Error)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        Main PROC
            NOP
        Other ENDP
    )", "ENDP name 'Other' does not match current procedure 'Main'.");

    // 3. Nested procedures - Simple names
    ASSERT_CODE(R"(
        Outer PROC
            Inner PROC
                NOP
            Inner ENDP
        Outer ENDP
    )", {0x00});

    // 4. Nested procedures - Local names with dot
    ASSERT_CODE(R"(
        Outer PROC
            .Inner PROC
                NOP
            .Inner ENDP
        Outer ENDP
    )", {0x00});

    // 4b. Nested procedures - Local names with dot (Full name in ENDP)
    ASSERT_CODE(R"(
        Outer PROC
            .Inner PROC
                NOP
            Outer.Inner ENDP
        Outer ENDP
    )", {0x00});

    // 5. Nested procedures - LOCAL names
    ASSERT_CODE(R"(
        Outer PROC
            LOCAL Inner
            Inner PROC
                NOP
            Inner ENDP
        Outer ENDP
    )", {0x00});

    // 5b. Nested procedures - LOCAL names (Full name in ENDP)
    ASSERT_CODE(R"(
        Outer PROC
            LOCAL Inner
            Inner PROC
                NOP
            Outer.Inner ENDP
        Outer ENDP
    )", {0x00});

    // 6. Nested procedures - Global names
    ASSERT_CODE(R"(
        Outer PROC
            GlobalInner PROC
                NOP
            GlobalInner ENDP
        Outer ENDP
    )", {0x00});

    // 7. Mismatched nested
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        Outer PROC
            Inner PROC
                NOP
            Outer ENDP ; Should be Inner
        Outer ENDP
    )", "ENDP name 'Outer' does not match current procedure 'Inner'.");
}

TEST_CASE(PhaseVariable) {
    // Test 1: Check $PHASE in a simple expression
    // The value should be 2 in the final (code generation) phase.
    ASSERT_CODE("DB $PHASE", {2});

    ASSERT_CODE(R"(
        IF MY_VAL
            DB $PHASE
        ENDIF
        MY_VAL EQU 1
    )", {2});
}

TEST_CASE(PassVariable) {
    // In the final assembly pass (AssemblyPhase), $PASS is reset to 1.
    ASSERT_CODE("DB $PASS", {1});

    // Verify usage in conditional
    // Note: Using $PASS to change code structure between passes can lead to phase errors,
    // but here we just verify that $PASS is 1 during assembly.
    ASSERT_CODE(R"(
        IF $PASS == 1
            DB 0xAA
        ELSE
            DB 0xBB
        ENDIF
    )", {0xAA});
}

TEST_CASE(Align_Invalid_Expression) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ALIGN invalid_symbol", "Invalid ALIGN expression: invalid_symbol");
}

TEST_CASE(Phase_Expression_Stable) {
    std::string code = R"(
        VAL EQU 0x8000
        PHASE VAL
        DB 0
        DEPHASE
    )";
    ASSERT_CODE(code, {0x00});
}

TEST_CASE(Org_Invalid_Expression) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG invalid_symbol", "Invalid ORG expression: invalid_symbol");
}

TEST_CASE(Phase_Invalid_Expression) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("PHASE invalid_symbol", "Invalid PHASE expression: invalid_symbol");
}

TEST_CASE(LocalInvalidName) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        Test PROC
        LOCAL 123
        ENDP
    )", "Invalid symbol name in LOCAL directive: '123'");
}

TEST_CASE(AssemblerOrder_LineParserPrecedence) {
    ASSERT_CODE("DEFINE MY_INSN NOP\nMY_INSN", {0x00});
    ASSERT_CODE("DEFINE MY_DATA DB\nMY_DATA 0x99", {0x99});
    ASSERT_CODE("DUP 2\nDB 0x5A\nEDUP", {0x5A, 0x5A});
    ASSERT_CODE("IF 1\nDB 0xAA\nELSE\nDB 0xBB\nENDIF", {0xAA});
    ASSERT_CODE("IF 0\nDB: NOP\nENDIF\nNOP", {0x00});
    ASSERT_CODE("MYMAC MACRO\nDB 0x42\nENDM\nMYMAC", {0x42});

    auto lowercase_macro = compile_order_program("MYMAC MACRO\nDB 0x42\nENDM\nmymac\nDB 0x01");
    CHECK_TEST(lowercase_macro.success, "lowercase macro invocation compiles");
    CHECK_TEST(lowercase_macro.bytes == std::vector<uint8_t>{0x01}, "lowercase macro invocation is not expanded");
    CHECK_TEST(has_order_symbol(lowercase_macro, "mymac", 0, true), "lowercase macro invocation becomes a label");

    auto leading_define_label = compile_order_program("IGNORED DEFINE MYVAL 0x77\nDB MYVAL");
    CHECK_TEST(leading_define_label.success, "leading token before DEFINE compiles");
    CHECK_TEST(leading_define_label.bytes == std::vector<uint8_t>{0x77}, "leading token before DEFINE still defines key");
    CHECK_TEST(leading_define_label.symbols.count("IGNORED") == 0, "leading token before DEFINE is not a label symbol");

    auto colon_org = compile_order_program("Foo: ORG 0x100\nNOP");
    CHECK_TEST(colon_org.success, "colon label before ORG compiles");
    CHECK_TEST(colon_org.start_address == 0x100 && colon_org.bytes == std::vector<uint8_t>{0x00}, "colon label before ORG leaves code at origin");
    CHECK_TEST(has_order_symbol(colon_org, "Foo", 0, true), "colon label before ORG is defined at old address");

    auto plain_org = compile_order_program("Foo ORG 0x100\nNOP");
    CHECK_TEST(plain_org.success && plain_org.start_address == 0x100 && has_order_symbol(plain_org, "Foo", 0, true), "plain label before ORG has same order");

    auto colon_data = compile_order_program("Foo: DB 1");
    CHECK_TEST(colon_data.success && colon_data.bytes == std::vector<uint8_t>{0x01} && has_order_symbol(colon_data, "Foo", 0, true), "colon label before data directive");

    auto plain_data = compile_order_program("Foo DB 1");
    CHECK_TEST(plain_data.success && plain_data.bytes == std::vector<uint8_t>{0x01} && has_order_symbol(plain_data, "Foo", 0, true), "plain label before data directive");

    auto assignments = compile_order_program("SYM1 EQU 1\nSYM2 SET 2\nSYM3 DEFL 3\nSYM4 = 4\nDB SYM1, SYM2, SYM3, SYM4");
    CHECK_TEST(assignments.success && assignments.bytes == std::vector<uint8_t>{1, 2, 3, 4}, "assignment directive aliases");
    CHECK_TEST(has_order_symbol(assignments, "SYM1", 1, false) && has_order_symbol(assignments, "SYM2", 2, false) && has_order_symbol(assignments, "SYM3", 3, false) && has_order_symbol(assignments, "SYM4", 4, false), "assignment aliases are constants");

    auto colon_assignment = compile_order_program("Foo: EQU 5\nDB Foo");
    CHECK_TEST(colon_assignment.success && colon_assignment.bytes == std::vector<uint8_t>{5} && has_order_symbol(colon_assignment, "Foo", 5, false), "colon assignment is handled as constant directive");

    auto procedure = compile_order_program("Foo PROC\nNOP\nENDP");
    CHECK_TEST(procedure.success && procedure.bytes == std::vector<uint8_t>{0x00} && has_order_symbol(procedure, "Foo", 0, true), "name PROC is handled as procedure");

    auto colon_procedure = compile_order_program("Foo: PROC\nNOP\nENDP");
    CHECK_TEST(!colon_procedure.success && colon_procedure.error.find("Invalid instruction or operands for mnemonic: PROC") != std::string::npos, "colon label consumes procedure directive on same line");
}

TEST_CASE(AssemblerOrder_CustomDirectivesAndKeywords) {
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);
        assembler.public_add_custom_directive("NOP", &TestAssembler::fourty_two_handler);
        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "NOP", {42});
    }
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", "MYDIR: NOP");
        TestAssembler assembler(&bus, &file_provider);
        assembler.public_add_custom_directive("MYDIR", &TestAssembler::fourty_two_handler);
        std::string error;
        try {
            assembler.compile("main.asm", 0x0000);
        } catch (const std::runtime_error& e) {
            error = e.what();
        }
        CHECK_TEST(error.find("Invalid label name: 'MYDIR'") != std::string::npos, "custom directive name is reserved for labels");
    }
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);
        std::string error;
        try {
            assembler.public_add_custom_directive("ORG", &TestAssembler::fourty_two_handler);
        } catch (const std::runtime_error& e) {
            error = e.what();
        }
        CHECK_TEST(error.find("Cannot override built-in directive: ORG") != std::string::npos, "custom directive cannot override built-in directive");
    }
    const std::vector<std::pair<std::string, std::string>> reserved_labels = {
        {"DB:", "DB"}, {"DEFB:", "DEFB"}, {"LD:", "LD"}, {"A:", "A"}, {"DUP:", "DUP"}, {"ECHO:", "ECHO"}
    };
    for (const auto& item : reserved_labels) {
        auto result = compile_order_program(item.first + " NOP");
        CHECK_TEST(!result.success && result.error.find("Invalid label name: '" + item.second + "'") != std::string::npos, "reserved keyword rejected as label: " + item.second);
    }
    auto register_mnemonic = compile_order_program("A");
    CHECK_TEST(!register_mnemonic.success && register_mnemonic.error.find("Unknown mnemonic: A") != std::string::npos, "register in instruction position is unknown mnemonic");
    auto reserved_macro = compile_order_program("LD MACRO\nNOP\nENDM");
    CHECK_TEST(!reserved_macro.success && reserved_macro.error.find("Invalid macro name: 'LD'") != std::string::npos, "reserved keyword rejected as macro name");
    auto reserved_define_key = compile_order_program("DEFINE LD 1");
    CHECK_TEST(!reserved_define_key.success && reserved_define_key.error.find("Invalid key name for DEFINE directive: 'LD'") != std::string::npos, "reserved keyword rejected as DEFINE key");
    auto z80n_default_label = compile_order_program("NEXTREG: NOP");
    CHECK_TEST(!z80n_default_label.success && z80n_default_label.error.find("Invalid label name: 'NEXTREG'") != std::string::npos, "enabled Z80N mnemonic is reserved for labels");
    auto z80n_option_label = compile_order_program("OPTION -Z80N\nNEXTREG: NOP");
    CHECK_TEST(z80n_option_label.success && has_order_symbol(z80n_option_label, "NEXTREG", 0, true), "OPTION before label changes reserved mnemonic set");
    Z80::Assembler<Z80::StandardBus>::Config no_z80n;
    no_z80n.compilation.enable_z80n = false;
    auto z80n_disabled_label = compile_order_program("NEXTREG: NOP", no_z80n);
    CHECK_TEST(z80n_disabled_label.success && has_order_symbol(z80n_disabled_label, "NEXTREG", 0, true), "disabled Z80N mnemonic is valid label");
}

TEST_CASE(AssemblerOrder_DirectiveAliases) {
    ASSERT_CODE("DEFB 1\nBYTE 2\nDM 3\nDEFM 4", {1, 2, 3, 4});
    ASSERT_CODE("DEFW 0x1234\nWORD 0x5678", {0x34, 0x12, 0x78, 0x56});
    ASSERT_CODE("DEFS 2, 0xFF\nBLOCK 1, 0xEE", {0xFF, 0xFF, 0xEE});
    ASSERT_CODE("ASCIZ \"A\"", {'A', 0});
    ASSERT_CODE("DEFH \"0A0B\"\nHEX \"0C0D\"", {0x0A, 0x0B, 0x0C, 0x0D});
    ASSERT_CODE("DEFG \"10101010\"", {0xAA});
    ASSERT_CODE("DD 0x01020304\nDWORD 0x05060708", {4, 3, 2, 1, 8, 7, 6, 5});
    ASSERT_CODE("NOP\nEND\nHALT", {0x00});

    auto binary = compile_order_program("BINARY \"blob.bin\"", Z80::Assembler<Z80::StandardBus>::Config(), {{"blob.bin", {0xAA, 0xBB}}});
    CHECK_TEST(binary.success && binary.bytes == std::vector<uint8_t>{0xAA, 0xBB}, "BINARY alias handled by memory directives");

    auto unphase = compile_order_program("PHASE 0x8000\nLOGICAL: DB 1\nUNPHASE\nPHYSICAL: DB 2");
    CHECK_TEST(unphase.success && unphase.bytes == std::vector<uint8_t>{1, 2}, "UNPHASE alias bytes");
    CHECK_TEST(has_order_symbol(unphase, "LOGICAL", 0x8000, true), "PHASE label keeps logical address");
    CHECK_TEST(has_order_symbol(unphase, "PHYSICAL", 1, true), "UNPHASE restores physical address");

    std::ostringstream captured;
    std::streambuf* old_cout = std::cout.rdbuf(captured.rdbuf());
    auto echo = compile_order_program("ECHO \"ok\"\nDB 1");
    std::cout.rdbuf(old_cout);
    CHECK_TEST(echo.success && echo.bytes == std::vector<uint8_t>{1}, "ECHO alias emits no bytes");
    size_t echo_count = 0;
    for (size_t pos = 0; (pos = captured.str().find("> ok", pos)) != std::string::npos; pos += 4)
        echo_count++;
    CHECK_TEST(echo_count == 3, "ECHO runs in both symbols passes and assembly pass");

    auto error_directive = compile_order_program("ERROR \"boom\"");
    CHECK_TEST(!error_directive.success && first_error_line(error_directive.error) == "main.asm:1: error: ERROR: boom", "ERROR directive with quoted message reports message with file and line");
    auto assert_directive = compile_order_program("ASSERT 0");
    CHECK_TEST(!assert_directive.success && assert_directive.error.find("ASSERT failed: 0") != std::string::npos, "ASSERT directive");
}

TEST_CASE(AssemblerOrder_ErrorDirectiveMessages) {
    auto quoted_spaces = compile_order_program("ERROR \"boom boom\"");
    CHECK_TEST(!quoted_spaces.success && first_error_line(quoted_spaces.error) == "main.asm:1: error: ERROR: boom boom", "ERROR directive strips outer quotes from a multi-word string");

    auto quoted_collapsed_spaces = compile_order_program("ERROR \"boom   boom\"");
    CHECK_TEST(!quoted_collapsed_spaces.success && first_error_line(quoted_collapsed_spaces.error) == "main.asm:1: error: ERROR: boom boom", "ERROR directive collapses whitespace inside a string");

    auto unquoted = compile_order_program("ERROR zly   rozmiar");
    CHECK_TEST(!unquoted.success && first_error_line(unquoted.error) == "main.asm:1: error: ERROR: zly rozmiar", "ERROR directive merges unquoted argument tokens with single spaces");

    auto defined = compile_order_program("DEFINE MSG zly rozmiar\nERROR MSG");
    CHECK_TEST(!defined.success && first_error_line(defined.error) == "main.asm:2: error: ERROR: zly rozmiar", "ERROR directive uses argument after DEFINE substitution");

    auto quoted_and_more = compile_order_program("ERROR \"boom\" extra");
    CHECK_TEST(!quoted_and_more.success && first_error_line(quoted_and_more.error) == "main.asm:1: error: ERROR: \"boom\" extra", "ERROR directive keeps quotes when argument is not one string");

    auto multiple_strings = compile_order_program("ERROR \"a\" \"b\"");
    CHECK_TEST(!multiple_strings.success && first_error_line(multiple_strings.error) == "main.asm:1: error: ERROR: \"a\" \"b\"", "ERROR directive keeps quotes around multiple strings");

    auto single_quoted = compile_order_program("ERROR 'boom'");
    CHECK_TEST(!single_quoted.success && first_error_line(single_quoted.error) == "main.asm:1: error: ERROR: boom", "ERROR directive strips outer single quotes from a string");

    auto directive_word_string = compile_order_program("ERROR \"EQU 1\"");
    CHECK_TEST(!directive_word_string.success && first_error_line(directive_word_string.error) == "main.asm:1: error: ERROR: EQU 1", "ERROR directive keeps a quoted directive word as message text");

    auto crlf_quoted = compile_order_program("ERROR \"boom\"\r\n");
    CHECK_TEST(!crlf_quoted.success && first_error_line(crlf_quoted.error) == "main.asm:1: error: ERROR: boom", "ERROR directive treats CRLF as a line ending for a quoted message");

    auto crlf_unquoted = compile_order_program("ERROR zly rozmiar\r\n");
    CHECK_TEST(!crlf_unquoted.success && first_error_line(crlf_unquoted.error) == "main.asm:1: error: ERROR: zly rozmiar", "ERROR directive treats CRLF as a line ending for an unquoted message");

    auto colon_label = compile_order_program("Label: ERROR \"boom boom\"");
    CHECK_TEST(!colon_label.success && first_error_line(colon_label.error) == "main.asm:1: error: ERROR: boom boom", "ERROR directive omits a colon label from the message");

    auto plain_label = compile_order_program("Label2 ERROR zly\trozmiar");
    CHECK_TEST(!plain_label.success && first_error_line(plain_label.error) == "main.asm:1: error: ERROR: zly rozmiar", "ERROR directive omits a plain label and collapses tab whitespace");

    auto missing = compile_order_program("ERROR");
    CHECK_TEST(!missing.success && first_error_line(missing.error) == "main.asm:1: error: ERROR directive requires a message.", "ERROR directive without argument reports missing message");

    auto inactive_quoted = compile_order_program("IF 0\nERROR \"boom\"\nENDIF\nNOP");
    CHECK_TEST(inactive_quoted.success && inactive_quoted.bytes == std::vector<uint8_t>{0x00}, "ERROR directive in inactive conditional block has no effect");
    auto inactive_missing = compile_order_program("IF 0\nERROR\nENDIF\nNOP");
    CHECK_TEST(inactive_missing.success && inactive_missing.bytes == std::vector<uint8_t>{0x00}, "ERROR directive without argument in inactive conditional block has no effect");
}

TEST_CASE(AssemblerOrder_SymbolsPhasePasses) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    CHECK_TEST(config.compilation.max_passes == 10, "default max_passes is 10");

    std::vector<OrderPassPoint> trace;
    std::string error;
    CHECK_TEST(compile_order_trace("TRACE\nNOP", config, trace, error), "no-symbol program compiles");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {2, 1}}, "no-symbol pass trace has two symbols passes and one assembly pass");

    trace.clear();
    error.clear();
    CHECK_TEST(compile_order_trace("TRACE\nSYMLABEL:\nNOP", config, trace, error), "label program compiles");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {1, 3}, {2, 1}}, "new label needs three symbols passes");

    const std::string chain = "TRACE\nAA EQU BB + 1\nBB EQU CC + 1\nCC EQU 1\nDB AA, BB, CC";
    trace.clear();
    error.clear();
    CHECK_TEST(compile_order_trace(chain, config, trace, error), "forward EQU chain compiles with default limit");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 1}}, "forward EQU chain needs five symbols passes");
    auto chain_program = compile_order_program("AA EQU BB + 1\nBB EQU CC + 1\nCC EQU 1\nDB AA, BB, CC");
    CHECK_TEST(chain_program.success && chain_program.bytes == std::vector<uint8_t>{3, 2, 1}, "forward EQU chain values");

    Z80::Assembler<Z80::StandardBus>::Config four_passes = config;
    four_passes.compilation.max_passes = 4;
    trace.clear();
    error.clear();
    CHECK_TEST(!compile_order_trace(chain, four_passes, trace, error), "forward EQU chain stops at max_passes 4");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {1, 3}, {1, 4}}, "max_passes 4 runs exactly four symbols passes");
    CHECK_TEST(error.find("Failed to resolve all symbols after 4 passes. Symbols are defined but their values did not stabilize. Need more passes.") != std::string::npos, "max_passes 4 error message");

    Z80::Assembler<Z80::StandardBus>::Config five_passes = config;
    five_passes.compilation.max_passes = 5;
    trace.clear();
    error.clear();
    CHECK_TEST(compile_order_trace(chain, five_passes, trace, error), "forward EQU chain compiles at max_passes 5");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 1}}, "max_passes 5 runs confirmation pass");

    const std::string oscillating = "TRACE\nIF X1 == 0\n DB 0\nENDIF\nX1:";
    trace.clear();
    error.clear();
    CHECK_TEST(!compile_order_trace(oscillating, config, trace, error), "oscillating symbols reach pass limit");
    std::vector<OrderPassPoint> ten_passes;
    for (size_t pass = 1; pass <= 10; ++pass)
        ten_passes.push_back({1, pass});
    CHECK_TEST(trace == ten_passes, "oscillating symbols run ten symbols passes");
    CHECK_TEST(error.find("Failed to resolve all symbols after 10 passes. Symbols are defined but their values did not stabilize. Need more passes.") != std::string::npos, "oscillating symbols error message");

    const std::string circular = "TRACE\nAA EQU BB + 1\nBB EQU AA + 1\nDB AA";
    trace.clear();
    error.clear();
    CHECK_TEST(!compile_order_trace(circular, config, trace, error), "circular symbols reach pass limit");
    CHECK_TEST(trace == ten_passes, "circular symbols run ten symbols passes");
    CHECK_TEST(error.find("Failed to resolve all symbols after 10 passes. Undefined symbol(s): AA, BB. This may be due to circular dependencies or not enough passes.") != std::string::npos, "circular symbols error message");

    trace.clear();
    error.clear();
    CHECK_TEST(compile_order_trace("TRACE\nUNUSED EQU MISSING + 1\nNOP", config, trace, error), "unused undefined EQU is tolerated");
    CHECK_TEST(trace == std::vector<OrderPassPoint>{{1, 1}, {1, 2}, {1, 3}, {2, 1}}, "unused undefined EQU still runs confirmation pass");
    auto unused = compile_order_program("UNUSED EQU MISSING + 1\nNOP");
    CHECK_TEST(unused.success && unused.bytes == std::vector<uint8_t>{0} && unused.symbols.count("UNUSED") == 0, "unused undefined EQU is omitted from symbol table");
}

TEST_CASE(AssemblerOrder_DefineReplacementRegression) {
    auto undefine = compile_order_program("DEFINE SYM 1\nUNDEFINE SYM\nDB DEFINED(\"SYM\")\nIFDEF SYM\nDB 1\nELSE\nDB 2\nENDIF\nIFNDEF SYM\nDB 3\nELSE\nDB 4\nENDIF");
    CHECK_TEST(undefine.success, "UNDEFINE program compiles");
    CHECK_TEST(undefine.bytes == std::vector<uint8_t>{0, 2, 3}, "UNDEFINE removes key for DEFINED, IFDEF and IFNDEF");
    auto redefine = compile_order_program("DEFINE SYM 1\nUNDEFINE SYM\nDEFINE SYM 2\nDB SYM");
    CHECK_TEST(redefine.success, "re-DEFINE after UNDEFINE compiles");
    CHECK_TEST(redefine.bytes == std::vector<uint8_t>{2}, "re-DEFINE after UNDEFINE stores new value");
    auto overwrite = compile_order_program("DEFINE SYM 1\nDEFINE SYM 2\nDB SYM");
    CHECK_TEST(overwrite.success && overwrite.bytes == std::vector<uint8_t>{2}, "DEFINE overwrites existing key without UNDEFINE");
    auto ifdef = compile_order_program("DEFINE FLAG 1\nIFDEF FLAG\nDB 1\nELSE\nDB 2\nENDIF");
    CHECK_TEST(ifdef.success && ifdef.bytes == std::vector<uint8_t>{1}, "IFDEF sees DEFINE key instead of value");
    auto ifndef = compile_order_program("DEFINE FLAG 1\nIFNDEF FLAG\nDB 1\nELSE\nDB 2\nENDIF");
    CHECK_TEST(ifndef.success && ifndef.bytes == std::vector<uint8_t>{2}, "IFNDEF sees DEFINE key instead of value");
    auto colon_label_undefine = compile_order_program("DEFINE SYM 1\nLabel: UNDEFINE SYM\nDB DEFINED(\"SYM\")\nDEFINE SYM 2\nDB SYM");
    CHECK_TEST(colon_label_undefine.success && colon_label_undefine.bytes == std::vector<uint8_t>{0, 2}, "colon label before UNDEFINE removes key and allows re-DEFINE");
    auto plain_label_undefine = compile_order_program("DEFINE SYM 1\nLabel2 UNDEFINE SYM\nDB DEFINED(\"SYM\")\nDEFINE SYM 2\nDB SYM");
    CHECK_TEST(plain_label_undefine.success && plain_label_undefine.bytes == std::vector<uint8_t>{0, 2}, "plain label before UNDEFINE removes key and allows re-DEFINE");
    auto leading = compile_order_program("DEFINE MYVAL 1\nIGNORED DEFINE MYVAL 0x77\nDB MYVAL");
    CHECK_TEST(leading.success && leading.bytes == std::vector<uint8_t>{0x77}, "leading word before DEFINE keeps key name");
    CHECK_TEST(leading.symbols.count("IGNORED") == 0, "leading word before DEFINE is not a label symbol");
}

TEST_CASE(AssemblerOrder_DefineKeyRecognition) {
    const std::string macro_argument = "UNDEFINE 7";
    std::vector<uint8_t> expected_macro(macro_argument.begin(), macro_argument.end());
    expected_macro.push_back(7);
    const std::string macro_program = R"(DEFINE SYM 7
EMIT MACRO
DB "\1"
ENDM
EMIT UNDEFINE SYM
DB SYM)";
    auto macro_call = compile_order_program(macro_program);
    CHECK_TEST(macro_call.success && macro_call.bytes == expected_macro, "macro call argument keeps DEFINE substitution");
    const std::string undefine_macro_program = R"(DEFINE SYM 7
undefine MACRO
DB "\1"
ENDM
undefine SYM
DB SYM
UNDEFINE SYM
DB DEFINED("SYM"))";
    auto undefine_macro_call = compile_order_program(undefine_macro_program);
    CHECK_TEST(undefine_macro_call.success, "macro named undefine program compiles");
    CHECK_TEST(undefine_macro_call.bytes == std::vector<uint8_t>{55, 7, 0}, "direct macro call named undefine keeps substitution and differently cased directive removes key");
}

TEST_CASE(AssemblerOrder_DefineKeysAndValues) {
    auto value_at_definition = compile_order_program("DEFINE SYM_A 1\nDEFINE SYM_B SYM_A\nUNDEFINE SYM_A\nDB SYM_B, DEFINED(\"SYM_A\"), DEFINED(\"SYM_B\")");
    CHECK_TEST(value_at_definition.success, "DEFINE value snapshot program compiles");
    CHECK_TEST(value_at_definition.bytes == std::vector<uint8_t>{1, 0, 1}, "DEFINE value is replaced at definition time");
    auto if_expression = compile_order_program("DEFINE FLAG 1\nIF FLAG == 1\nDB 0x11\nELSE\nDB 0x22\nENDIF");
    CHECK_TEST(if_expression.success && if_expression.bytes == std::vector<uint8_t>{0x11}, "IF expression still replaces DEFINE keys");
    auto cycle = compile_order_program("DEFINE SYM_A SYM_B\nDEFINE SYM_B SYM_A\nDB SYM_A");
    CHECK_TEST(!cycle.success && cycle.error.find("Circular DEFINE reference detected") != std::string::npos, "circular DEFINE reference is still detected");
}

TEST_CASE(AssemblerOrder_DefineKeysInRepeatAndMacro) {
    auto repeat = compile_order_program("DEFINE SYM 0\nREPT 3\nUNDEFINE SYM\nDB DEFINED(\"SYM\")\nDEFINE SYM \\@\nDB SYM\nENDR");
    CHECK_TEST(repeat.success, "REPT with UNDEFINE and re-DEFINE compiles");
    CHECK_TEST(repeat.bytes == std::vector<uint8_t>{0, 1, 0, 2, 0, 3}, "REPT observes missing key after UNDEFINE and new value after re-DEFINE each iteration");
    auto macro = compile_order_program("DEFINE SYM 0\nSETVAL MACRO\nUNDEFINE SYM\nDB DEFINED(\"SYM\")\nDEFINE SYM \\1\nDB SYM\nENDM\nSETVAL 9");
    CHECK_TEST(macro.success, "macro with UNDEFINE and re-DEFINE compiles");
    CHECK_TEST(macro.bytes == std::vector<uint8_t>{0, 9}, "macro observes missing key after UNDEFINE and new value after re-DEFINE");
}
TEST_CASE(PassVariableInSymbolsPhase) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    Z80::Assembler<Z80::StandardBus>::Config config;
    TestAssembler assembler(&bus, &file_provider, config);
    std::vector<std::pair<int, int64_t>> observed;
    assembler.public_add_custom_directive("PASSTRACE", [&](TestAssembler::IPhasePolicy& policy, const std::vector<TestAssembler::Strings::Tokens::Token>&) {
        TestAssembler::Expressions expressions(policy);
        int64_t value = 0;
        if (!expressions.evaluate("$PASS", value))
            throw std::runtime_error("Cannot evaluate $PASS");
        observed.push_back({policy.context().phase_index, value});
    });
    file_provider.add_source("main.asm", "SYMLABEL:\nPASSTRACE\nNOP");
    bool success = true;
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::exception&) {
        success = false;
    }
    CHECK_TEST(success, "PASS trace program compiles");
    CHECK_TEST(observed == std::vector<std::pair<int, int64_t>>{{1, 1}, {1, 2}, {1, 3}, {2, 1}}, "$PASS grows through symbols passes");
}

TEST_CASE(LabelOptions) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.labels.enabled = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("START: NOP", config, "Unknown mnemonic: START:");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.labels.allow_colon = false;
    ASSERT_CODE_WITH_OPTS("START NOP\nJP START", {0x00, 0xC3, 0x00, 0x00}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("START: NOP", config, "Invalid label name: 'START:'");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.labels.allow_no_colon = false;
    ASSERT_CODE_WITH_OPTS("START: NOP\nJP START", {0x00, 0xC3, 0x00, 0x00}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("START NOP", config, "Unknown mnemonic: START");
}

TEST_CASE(LocalInvalidNameRejectsDot) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("Outer PROC\nLOCAL a.b\nENDP", "Invalid symbol name in LOCAL directive: 'a.b'");
}

TEST_CASE(ProcLocalNameQualification) {
    auto program = compile_order_program("Outer PROC\nLOCAL Inner\nInner PROC\nLOCAL Y\nY: NOP\nENDP\nENDP\nDW Outer.Inner.Y");
    CHECK_TEST(program.success, "nested LOCAL procedure compiles");
    CHECK_TEST(has_order_symbol(program, "Outer.Inner.Y", 0, true), "nested LOCAL label keeps qualified full name");
    CHECK_TEST(program.bytes == std::vector<uint8_t>{0x00, 0x00, 0x00}, "qualified label emits address");
}

TEST_CASE(ProcLocalScopeResolution) {
    ASSERT_CODE(R"(
        Outer PROC
        LOCAL X
        X EQU 1
        DB LOW(X)
        Inner PROC
        LOCAL X
        X EQU 2
        DB LOW(X)
        ENDP
        DB LOW(X)
        ENDP
    )", {0x01, 0x02, 0x01});
}

TEST_CASE(AlignFromAlignedAddress) {
    ASSERT_CODE("ORG 0x100\nALIGN 4\nDB 1", {0x01});
    ASSERT_CODE("ORG 0x100\nDB 1\nALIGN 4\nDB 2", {0x01, 0x00, 0x00, 0x00, 0x02});
    ASSERT_CODE("ORG 0x101\nALIGN 8\nDB 2", {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02});
}

TEST_CASE(PhaseWithMacroLabel) {
    ASSERT_CODE(R"(
        LBL_MACRO MACRO
        LOCAL target
        target:
            NOP
            JP target
        ENDM
        ORG 0x100
        PHASE 0x8000
        LBL_MACRO
        DEPHASE
    )", {0x00, 0xC3, 0x00, 0x80});
}


TEST_CASE(LabelAddressCheckReportsMemoryConditionMismatch) {
    const std::string program = R"(
        ORG 0x100
        DB 0x55
        IF MEM(0x100) == 0x55
            DB 0xAA
        ENDIF
        TARGET: DB 0xBB
            DW TARGET
    )";
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(program, "Label 'TARGET' address mismatch: symbol table 0x0101, assembly pass 0x0102.");
    const std::string brace_program = R"(
        ORG 0x100
        DB 0x55
        IF {0x100} == 0x55
            DB 0xAA
        ENDIF
        TARGET: DB 0xBB
            DW TARGET
    )";
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(brace_program, "Label 'TARGET' address mismatch: symbol table 0x0101, assembly pass 0x0102.");
}

TEST_CASE(LabelAddressCheckReportsPhaseAndPassConditionMismatch) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF $PHASE == 1
            DB 0xAA
        ENDIF
        TARGET: DB 0xBB
            DW TARGET
    )", "Label 'TARGET' address mismatch: symbol table 0x0001, assembly pass 0x0000.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF $PASS == 1
            DB 0xAA
        ENDIF
        TARGET: DB 0xBB
            DW TARGET
    )", "Label 'TARGET' address mismatch: symbol table 0x0000, assembly pass 0x0001.");
}

TEST_CASE(MemoryAccessRejectedInEquAndSet) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x100\nDB 0x55\nV EQU MEM(0x100)\nDB V", "Memory access MEM() is not allowed in EQU or SET.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x100\nDB 0x55\nV EQU {0x100}\nDB V", "Memory access {address} is not allowed in EQU or SET.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x100\nDB 0x55\nV SET MEM(0x100)\nDB V", "Memory access MEM() is not allowed in EQU or SET.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x100\nDB 0x55\nV SET {0x100}\nDB V", "Memory access {address} is not allowed in EQU or SET.");
    ASSERT_CODE("ORG 0x100\nDB 0x55\nDB MEM(0x100)\nLD A, MEM(0x100)\nLD B, {0x100}", {0x55, 0x55, 0x3E, 0x55, 0x06, 0x55});
}

TEST_CASE(LabelAddressCheckAllowsStablePrograms) {
    ASSERT_CODE("ORG 0x100\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET: NOP", {0x18, 0x00, 0x00});
    ASSERT_CODE(R"(
        ORG 0x100
        PHASE 0x8000
    PHASE_TARGET:
        NOP
        JP PHASE_TARGET
        DEPHASE
    AFTER:
        NOP
    )", {0x00, 0xC3, 0x00, 0x80, 0x00});
    ASSERT_CODE(R"(
        Main PROC
        LOCAL Loop
    Loop:
        DJNZ Loop
        ENDP
        JP Main.Loop
    )", {0x10, 0xFE, 0xC3, 0x00, 0x00});
    ASSERT_CODE("JP TARGET\nLD A, VALUE\nVALUE EQU 7\nTARGET: NOP", {0xC3, 0x05, 0x00, 0x3E, 0x07, 0x00});
    ASSERT_CODE("ORG 0x100\nCONST EQU 0x12\nVAR SET 0x34\nDB CONST\nDW VAR", {0x12, 0x34, 0x00});
}

TEST_CASE(TypedEquSetConstants) {
    ASSERT_CODE("TEXT EQU \"AB\"\nDB TEXT", {0x41, 0x42});
    ASSERT_CODE("LETTER EQU \"A\"\nLD A, LETTER", {0x3E, 0x41});
    ASSERT_CODE("F EQU 1.5\nDB F*2", {0x03});
    ASSERT_CODE("COUNT EQU 42\nDB COUNT", {42});

    ASSERT_CODE("TEXT SET \"AB\"\nDB TEXT", {0x41, 0x42});
    ASSERT_CODE("LETTER SET \"A\"\nDB LETTER", {0x41});
    ASSERT_CODE("F SET 1.5\nDB F*2", {0x03});
    ASSERT_CODE("COUNT SET 42\nDB COUNT", {42});
    ASSERT_CODE("T SET \"A\"\nT SET T+\"B\"\nDB T", {0x41, 0x42});

    ASSERT_CODE("TEXT DEFL \"AB\"\nDB TEXT", {0x41, 0x42});
    ASSERT_CODE("LETTER DEFL \"A\"\nDB LETTER", {0x41});
    ASSERT_CODE("F DEFL 1.5\nDB F*2", {0x03});
    ASSERT_CODE("COUNT DEFL 42\nDB COUNT", {42});

    ASSERT_CODE("DB FORWARD\nFORWARD EQU \"XY\"", {0x58, 0x59});
    ASSERT_CODE("DB F_FORWARD*2\nF_FORWARD EQU 1.5", {0x03});
    ASSERT_CODE("DB COUNT_FORWARD\nCOUNT_FORWARD EQU 7", {7});
    ASSERT_CODE("BASE EQU \"A\"\nDERIVED EQU BASE+\"B\"\nDB DERIVED", {0x41, 0x42});
    ASSERT_CODE("BASE SET \"A\"\nDERIVED EQU BASE+\"B\"\nBASE SET \"C\"\nDB DERIVED, BASE", {0x41, 0x42, 0x43});
    ASSERT_CODE("BASE SET 1.5\nDERIVED SET BASE*2\nBASE SET 3.5\nDB DERIVED, BASE*2", {0x03, 0x07});
}

TEST_CASE(NanConstantStabilizes) {
    ASSERT_CODE("N EQU SQRT(-1)\nDB 1", {0x01});
}

TEST_CASE(ForwardTextConstantWithLabelAndWord) {
    ASSERT_CODE("ORG 0x8000\nDB T\nTARGET: DB 1\nDW TARGET\nT EQU \"ABC\"", {0x41, 0x42, 0x43, 0x01, 0x03, 0x80});
}

TEST_CASE(IfdefAndIfndefSeeTypedConstants) {
    ASSERT_CODE("F EQU 1.5\nIFDEF F\nDB 1\nENDIF\nDB 9", {0x01, 0x09});
    ASSERT_CODE("F EQU 1.5\nIFNDEF F\nDB 1\nELSE\nDB 2\nENDIF\nDB 9", {0x02, 0x09});
    ASSERT_CODE("T EQU \"ABC\"\nIFDEF T\nDB 1\nENDIF\nDB 9", {0x01, 0x09});
    ASSERT_CODE("T EQU \"ABC\"\nIFNDEF T\nDB 1\nELSE\nDB 2\nENDIF\nDB 9", {0x02, 0x09});
    ASSERT_CODE("ORG 0x8000\nF EQU 1.5\nIFDEF F\nDB 1\nENDIF\nAFTER: DB 2\nDW F\nDW AFTER", {0x01, 0x02, 0x01, 0x00, 0x01, 0x80});
    ASSERT_CODE("ORG 0x8000\nT EQU \"ABC\"\nIFDEF T\nDB 1\nENDIF\nAFTER: DB 2\nDB T\nDW AFTER", {0x01, 0x02, 0x41, 0x42, 0x43, 0x01, 0x80});
}

TEST_CASE(InactiveBranchConstantsKeepLastValue) {
    auto lib_program = compile_order_program(
        "    ORG 0x8000\n"
        "    IFNDEF LIB\n"
        "LIB EQU 1\n"
        "    ENDIF\n"
        "    DB LIB\n");
    CHECK_TEST(lib_program.success, "IFNDEF default constant program compiles");
    CHECK_TEST(lib_program.bytes == std::vector<uint8_t>{0x01}, "IFNDEF default constant emits 01");
    auto lib_symbol = lib_program.symbols.find("LIB");
    CHECK_TEST(lib_symbol != lib_program.symbols.end() && lib_symbol->second.value == 1, "LIB in symbol table has value 1");

    ASSERT_CODE(
        "    IFNDEF OPT\n"
        "OPT EQU 5\n"
        "    ENDIF\n"
        "    IF OPT == 5\n"
        "    DB 5\n"
        "    ELSE\n"
        "    DB 6\n"
        "    ENDIF\n", {0x05});
    ASSERT_CODE(
        "    IFNDEF OPT\n"
        "OPT EQU \"FAST\"\n"
        "    ENDIF\n"
        "    IF OPT == \"FAST\"\n"
        "    DB 5\n"
        "    ELSE\n"
        "    DB 6\n"
        "    ENDIF\n", {0x05});
    ASSERT_CODE(
        "    IF DEBUG\n"
        "K1 EQU 7\n"
        "    ELSE\n"
        "K2 EQU 5\n"
        "    ENDIF\n"
        "    DB K1\n"
        "DEBUG EQU 1\n", {0x07});
}

TEST_CASE(IfdefAndIfndefSeeOnlySymbolsDefinedAboveInSamePass) {
    auto guard = compile_order_program(
        "    ORG 0x8000\n"
        "    IFNDEF LIB\n"
        "LIB EQU 1\n"
        "SUB1: DB 7\n"
        "    ENDIF\n"
        "    DB 2\n"
        "    DW SUB1\n");
    CHECK_TEST(guard.success, "IFNDEF guard program compiles");
    CHECK_TEST(guard.bytes == std::vector<uint8_t>({0x07, 0x02, 0x00, 0x80}), "IFNDEF guard keeps guarded code: 07 02 00 80");
    CHECK_TEST(has_order_symbol(guard, "SUB1", 0x8000, true), "SUB1 is at 8000");

    ASSERT_CODE("ABOVE EQU 1\nIFDEF ABOVE\nDB 1\nELSE\nDB 2\nENDIF", {0x01});
    ASSERT_CODE("ABOVE EQU 1\nIFNDEF ABOVE\nDB 1\nELSE\nDB 2\nENDIF", {0x02});
    ASSERT_CODE("ABOVE: NOP\nIFDEF ABOVE\nDB 1\nELSE\nDB 2\nENDIF", {0x00, 0x01});

    ASSERT_CODE("IFDEF LATER\nDB 1\nELSE\nDB 2\nENDIF\nLATER EQU 1", {0x02});
    ASSERT_CODE("IFNDEF LATER\nDB 1\nELSE\nDB 2\nENDIF\nLATER EQU 1", {0x01});
    ASSERT_CODE("IFDEF LATER\nDB 1\nELSE\nDB 2\nENDIF\nLATER: NOP", {0x02, 0x00});

    ASSERT_CODE("IF 0\nHIDDEN EQU 1\nENDIF\nIFDEF HIDDEN\nDB 1\nELSE\nDB 2\nENDIF", {0x02});
    ASSERT_CODE("IF 0\nHIDDEN EQU 1\nENDIF\nIFNDEF HIDDEN\nDB 1\nELSE\nDB 2\nENDIF", {0x01});
    ASSERT_CODE("ABOVE EQU 1\nIF 0\nIFDEF ABOVE\nDB 1\nENDIF\nENDIF\nDB 9", {0x09});
    ASSERT_CODE("IF 0\nIFNDEF MISSING\nDB 1\nENDIF\nENDIF\nDB 9", {0x09});

    ASSERT_CODE("IFNDEF X\nX EQU 1\nENDIF\nDB X", {0x01});
    ASSERT_CODE("X EQU 5\nIFNDEF X\nX EQU 1\nENDIF\nDB X", {0x05});

    const std::string library =
        "    IFNDEF LIB_INC\n"
        "LIB_INC EQU 1\n"
        "Point STRUCT\n"
        "    x BYTE 1\n"
        "    y WORD 2\n"
        "Point ENDS\n"
        "    ENDIF\n";
    auto included = compile_order_program(
        "    ORG 0x8000\n"
        "    INCLUDE \"lib.asm\"\n"
        "p Point\n"
        "    DB Point.y\n",
        Z80::Assembler<Z80::StandardBus>::Config(),
        {{"lib.asm", std::vector<uint8_t>(library.begin(), library.end())}});
    CHECK_TEST(included.success, "guarded include with STRUCT compiles: " + included.error);
    CHECK_TEST(included.bytes == std::vector<uint8_t>({0x01, 0x02, 0x00, 0x01}), "guarded include with STRUCT keeps the structure");
    CHECK_TEST(has_order_symbol(included, "p.y", 0x8001, true), "instance field p.y is at 8001");
}

TEST_CASE(DefinedUsesSameRuleAsIfdef) {
    ASSERT_CODE("    ORG 0x8000\n    DB DEFINED(\"LATER\")\nLATER EQU 1", {0x00});
    ASSERT_CODE("    ORG 0x8000\nLATER EQU 1\n    DB DEFINED(\"LATER\")", {0x01});

    ASSERT_CODE("ABOVE EQU 1\nDB DEFINED(\"ABOVE\")\nIFDEF ABOVE\nDB 1\nELSE\nDB 0\nENDIF", {0x01, 0x01});
    ASSERT_CODE("ABOVE: NOP\nDB DEFINED(\"ABOVE\")\nIFDEF ABOVE\nDB 1\nELSE\nDB 0\nENDIF", {0x00, 0x01, 0x01});

    ASSERT_CODE("DB DEFINED(\"LATER\")\nIFDEF LATER\nDB 1\nELSE\nDB 0\nENDIF\nLATER EQU 1", {0x00, 0x00});
    ASSERT_CODE("DB DEFINED(\"LATER\")\nIFDEF LATER\nDB 1\nELSE\nDB 0\nENDIF\nLATER: NOP", {0x00, 0x00, 0x00});

    ASSERT_CODE("DEFINE KEY 1\nDB DEFINED(\"KEY\")\nIFDEF KEY\nDB 1\nELSE\nDB 0\nENDIF", {0x01, 0x01});

    ASSERT_CODE("IF 0\nHIDDEN EQU 1\nENDIF\nDB DEFINED(\"HIDDEN\")\nIFDEF HIDDEN\nDB 1\nELSE\nDB 0\nENDIF", {0x00, 0x00});

    ASSERT_CODE("IF DEFINED(\"LATER\")\nDB 1\nELSE\nDB 0\nENDIF\nLATER EQU 1", {0x00});
}

TEST_CASE(SymbolInfoKeepsTypedValuesAndSourceCompatibility) {
    auto program = compile_order_program(
        "INT EQU 42\n"
        "NEG_FRAC EQU -1.5\n"
        "POS_FRAC EQU 1.5\n"
        "TEXT EQU \"AB\"\n"
        "CH EQU \"A\"\n"
        "LABEL: NOP\n");
    CHECK_TEST(program.success, "SymbolInfo typed program compiles");
    const auto& symbols = program.symbols;
    CHECK_TEST(symbols.at("INT").value == 42, "SymbolInfo.value keeps integer constants");
    CHECK_TEST(!symbols.at("INT").label, "SymbolInfo.label is false for integer constants");
    CHECK_TEST(std::holds_alternative<std::monostate>(symbols.at("INT").extra), "SymbolInfo.extra is empty for integer constants");
    CHECK_TEST(symbols.at("TEXT").value == 0, "SymbolInfo.value is zero for multi-character text");
    CHECK_TEST(std::holds_alternative<std::string>(symbols.at("TEXT").extra), "SymbolInfo.extra holds multi-character text");
    CHECK_TEST(std::get<std::string>(symbols.at("TEXT").extra) == "AB", "SymbolInfo.extra multi-character text value");
    CHECK_TEST(symbols.at("CH").value == 0x41, "SymbolInfo.value keeps single-character text code");
    CHECK_TEST(std::holds_alternative<std::string>(symbols.at("CH").extra), "SymbolInfo.extra holds single-character text");
    CHECK_TEST(std::get<std::string>(symbols.at("CH").extra) == "A", "SymbolInfo.extra single-character text value");
    CHECK_TEST(symbols.at("POS_FRAC").value == 1, "SymbolInfo.value truncates positive fraction");
    CHECK_TEST(std::holds_alternative<double>(symbols.at("POS_FRAC").extra), "SymbolInfo.extra holds positive fraction");
    CHECK_TEST(std::get<double>(symbols.at("POS_FRAC").extra) == 1.5, "SymbolInfo.extra positive fraction value");
    CHECK_TEST(symbols.at("NEG_FRAC").value == -1, "SymbolInfo.value truncates negative fraction toward zero");
    CHECK_TEST(std::holds_alternative<double>(symbols.at("NEG_FRAC").extra), "SymbolInfo.extra holds negative fraction");
    CHECK_TEST(std::get<double>(symbols.at("NEG_FRAC").extra) == -1.5, "SymbolInfo.extra negative fraction value");
    CHECK_TEST(symbols.at("LABEL").value == 0 && symbols.at("LABEL").label, "SymbolInfo.label keeps label values");
    CHECK_TEST(std::holds_alternative<std::monostate>(symbols.at("LABEL").extra), "SymbolInfo.extra is empty for labels");

    Z80::Assembler<Z80::StandardBus>::SymbolInfo legacy{"LEGACY", 7, false};
    CHECK_TEST(legacy.name == "LEGACY" && legacy.value == 7 && !legacy.label, "SymbolInfo keeps original three-field aggregate initialization");
    CHECK_TEST(std::holds_alternative<std::monostate>(legacy.extra), "SymbolInfo leaves extra empty for legacy initialization");
    int64_t legacy_value = legacy.value;
    CHECK_TEST(legacy_value == 7, "SymbolInfo.value remains integer for existing consumers");
}

TEST_CASE(StructureFieldSymbolsAndSizes) {
    auto program = compile_order_program(R"(
        Point STRUCT
            x BYTE 1
            y WORD 2
        Point ENDS
        Sprite STRUCT
            pos Point
            hp  BYTE 100
        Sprite ENDS
    )");
    CHECK_TEST(program.success, "structure definition program compiles");
    CHECK_TEST(has_order_symbol(program, "Point", 3, false), "structure size symbol");
    CHECK_TEST(has_order_symbol(program, "Point.x", 0, false), "first field offset");
    CHECK_TEST(has_order_symbol(program, "Point.y", 1, false), "word field offset");
    CHECK_TEST(has_order_symbol(program, "Sprite", 4, false), "nested structure size");
    CHECK_TEST(has_order_symbol(program, "Sprite.pos", 0, false), "nested field offset");
    CHECK_TEST(has_order_symbol(program, "Sprite.pos.x", 0, false), "nested inner first offset");
    CHECK_TEST(has_order_symbol(program, "Sprite.pos.y", 1, false), "nested inner second offset");
    CHECK_TEST(has_order_symbol(program, "Sprite.hp", 3, false), "field after nested structure");
    auto block_fields = compile_order_program(R"(
        All STRUCT
            a BYTE
            b WORD
            c DWORD
            d DS 4, 0xAA
            e BLOCK 3
        All ENDS
    )");
    CHECK_TEST(block_fields.success, "structure with block fields compiles");
    CHECK_TEST(has_order_symbol(block_fields, "All", 14, false), "structure size with block fields");
    CHECK_TEST(has_order_symbol(block_fields, "All.a", 0, false), "byte field offset");
    CHECK_TEST(has_order_symbol(block_fields, "All.b", 1, false), "word field offset unaligned");
    CHECK_TEST(has_order_symbol(block_fields, "All.c", 3, false), "dword field offset unaligned");
    CHECK_TEST(has_order_symbol(block_fields, "All.d", 7, false), "DS field offset");
    CHECK_TEST(has_order_symbol(block_fields, "All.e", 11, false), "BLOCK field offset");
}

TEST_CASE(StructureInstancesLabelsAndLocalLabel) {
    auto program = compile_order_program(R"(
        ORG 0x100
        Point STRUCT
            x BYTE 1
            y WORD 2
        Point ENDS
        Sprite STRUCT
            pos Point
            hp  BYTE 100
        Sprite ENDS
        player Sprite
        .loop:
            NOP
        player2: Sprite
            LD HL, player.loop
            LD BC, player2.hp
    )");
    CHECK_TEST(program.success, "structure instances program compiles");
    std::vector<uint8_t> expected = {
        0x01, 0x02, 0x00, 0x64,
        0x00,
        0x01, 0x02, 0x00, 0x64,
        0x21, 0x04, 0x01,
        0x01, 0x08, 0x01
    };
    CHECK_TEST(program.bytes == expected, "structure instance defaults and labels produce expected bytes");
    CHECK_TEST(has_order_symbol(program, "player", 0x100, true), "instance label");
    CHECK_TEST(has_order_symbol(program, "player.pos", 0x100, true), "instance nested field label");
    CHECK_TEST(has_order_symbol(program, "player.pos.x", 0x100, true), "instance inner first label");
    CHECK_TEST(has_order_symbol(program, "player.pos.y", 0x101, true), "instance inner second label");
    CHECK_TEST(has_order_symbol(program, "player.hp", 0x103, true), "instance field label");
    CHECK_TEST(has_order_symbol(program, "player.loop", 0x104, true), "local label belongs to instance");
    CHECK_TEST(has_order_symbol(program, "player2", 0x105, true), "colon form instance label");
    CHECK_TEST(has_order_symbol(program, "player2.pos.x", 0x105, true), "colon form nested label");
    CHECK_TEST(has_order_symbol(program, "player2.pos.y", 0x106, true), "colon form nested inner label");
    CHECK_TEST(has_order_symbol(program, "player2.hp", 0x108, true), "colon form field label");
}

TEST_CASE(StructureDefaultsAndForwardReferences) {
    auto program = compile_order_program(R"(
        ORG 0x200
        Point STRUCT
            x BYTE LATER
            y WORD LATER * 2
            z DWORD LATER + 0x10000
        Point ENDS
        data Point
        LATER EQU 5
    )");
    CHECK_TEST(program.success, "structure forward default program compiles");
    std::vector<uint8_t> expected = {0x05, 0x0A, 0x00, 0x05, 0x00, 0x01, 0x00};
    CHECK_TEST(program.bytes == expected, "forward default expressions emit resolved bytes");
    CHECK_TEST(has_order_symbol(program, "data", 0x200, true), "default instance label");
    CHECK_TEST(has_order_symbol(program, "data.x", 0x200, true), "default instance byte field label");
    CHECK_TEST(has_order_symbol(program, "data.y", 0x201, true), "default instance word field label");
    CHECK_TEST(has_order_symbol(program, "data.z", 0x203, true), "default instance dword field label");
    ASSERT_CODE("VALUE SET 7\nSt STRUCT\n x BYTE VALUE\nSt ENDS\nVALUE SET 9\ninst St", {0x07});
}

TEST_CASE(StructureForwardConstantsInExpressions) {
    ASSERT_CODE(R"(
        LD A, St
        LD B, St.x
        LD C, St.y
        St STRUCT
            x BYTE 1
            y WORD 2
        St ENDS
    )", {0x3E, 0x03, 0x06, 0x00, 0x0E, 0x01});
}

TEST_CASE(StructureConditionalDefinitions) {
    auto skipped = compile_order_program(R"(
        IF 0
        Hidden STRUCT
            x NO_SUCH_TYPE 5
        Hidden ENDS
        ENDIF
        NOP
    )");
    CHECK_TEST(skipped.success && skipped.bytes == std::vector<uint8_t>{0x00}, "structure in inactive IF branch is ignored");

    auto true_branch = compile_order_program(R"(
        IF LATER
        St STRUCT
            x BYTE 1
        St ENDS
        ELSE
        St STRUCT
            y WORD 2
        St ENDS
        ENDIF
        inst St
        LATER EQU 1
    )");
    CHECK_TEST(true_branch.success && true_branch.bytes == std::vector<uint8_t>{0x01}, "later IF condition selects IF branch structure");
    CHECK_TEST(has_order_symbol(true_branch, "St", 1, false), "IF branch structure size symbol");
    CHECK_TEST(has_order_symbol(true_branch, "St.x", 0, false), "IF branch field symbol");
    CHECK_TEST(has_order_symbol(true_branch, "inst.x", 0, true), "IF branch instance field label");
    CHECK_TEST(has_order_symbol(true_branch, "St.y", 0, false), "ELSE branch field symbol keeps last known value");
    CHECK_TEST(has_order_symbol(true_branch, "inst.y", 0, true), "ELSE branch instance label keeps last known value");

    auto false_branch = compile_order_program(R"(
        IF LATER
        St STRUCT
            x BYTE 1
        St ENDS
        ELSE
        St STRUCT
            y WORD 2
        St ENDS
        ENDIF
        inst St
        LATER EQU 0
    )");
    CHECK_TEST(false_branch.success && false_branch.bytes == std::vector<uint8_t>{0x02, 0x00}, "later IF false condition selects ELSE branch structure");
    CHECK_TEST(has_order_symbol(false_branch, "St", 2, false), "ELSE branch structure size symbol");
    CHECK_TEST(has_order_symbol(false_branch, "St.y", 0, false), "ELSE branch field symbol");
    CHECK_TEST(has_order_symbol(false_branch, "inst.y", 0, true), "ELSE branch instance field label");
    CHECK_TEST(false_branch.symbols.count("St.x") == 0, "IF branch field symbol absent");
    CHECK_TEST(false_branch.symbols.count("inst.x") == 0, "IF branch instance label absent");
}

TEST_CASE(StructureConditionalErrorsOnlyInAssemblyPhase) {
    auto instance = compile_order_program(R"(
        IF DEBUG
        P1 STRUCT
            x1 BYTE 1
        P1 ENDS
        ENDIF
        i1 P1
        DB 9
        DEBUG EQU 1
    )");
    CHECK_TEST(instance.success && instance.bytes == std::vector<uint8_t>{0x01, 0x09}, "conditional structure instance resolves when condition becomes true");
    CHECK_TEST(has_order_symbol(instance, "i1", 0, true), "conditional instance label address");
    CHECK_TEST(has_order_symbol(instance, "i1.x1", 0, true), "conditional instance field label");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF DEBUG
        P1 STRUCT
            x1 BYTE 1
        P1 ENDS
        ENDIF
        i1 P1
        DB 9
        DEBUG EQU 0
    )", "Unknown structure type: P1");

    auto nested = compile_order_program(R"(
        IF DEBUG
        P1 STRUCT
            x1 BYTE 1
        P1 ENDS
        ENDIF
        P2 STRUCT
            p1 P1
        P2 ENDS
        i2 P2
        DEBUG EQU 1
    )");
    CHECK_TEST(nested.success && nested.bytes == std::vector<uint8_t>{0x01}, "conditional nested field resolves when condition becomes true");
    CHECK_TEST(has_order_symbol(nested, "P2.p1", 0, false), "conditional nested field offset");
    CHECK_TEST(has_order_symbol(nested, "i2.p1.x1", 0, true), "conditional nested instance field label");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF DEBUG
        P1 STRUCT
            x1 BYTE 1
        P1 ENDS
        ENDIF
        P2 STRUCT
            p1 P1
        P2 ENDS
        i2 P2
        DEBUG EQU 0
    )", "Unknown structure type: P1");

    auto duplicate = compile_order_program(R"(
        IF DEBUG
        P1 STRUCT
            x BYTE 1
        P1 ENDS
        ENDIF
        P1 STRUCT
            y BYTE 2
        P1 ENDS
        DEBUG EQU 0
    )");
    CHECK_TEST(duplicate.success && duplicate.bytes.empty(), "conditional duplicate structure stays inactive");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF DEBUG
        P1 STRUCT
            x BYTE 1
        P1 ENDS
        ENDIF
        P1 STRUCT
            y BYTE 2
        P1 ENDS
        DEBUG EQU 1
    )", "Duplicate structure definition: P1");

    auto used_before = compile_order_program(R"(
        IF DEBUG
        P2 STRUCT
            p1 P1
        P2 ENDS
        ENDIF
        P1 STRUCT
            x BYTE 1
        P1 ENDS
        DEBUG EQU 0
    )");
    CHECK_TEST(used_before.success && used_before.bytes.empty(), "conditional used-before field stays inactive");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF DEBUG
        P2 STRUCT
            p1 P1
        P2 ENDS
        ENDIF
        P1 STRUCT
            x BYTE 1
        P1 ENDS
        DEBUG EQU 1
    )", "Structure type 'P1' used before its definition.");
}

TEST_CASE(StructureInstanceDetectionMatchesOldSyntax) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("start: XROR A", "Unknown mnemonic: XROR");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("L1: FOO 5", "Unknown mnemonic: FOO");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("L1 FOO", "Unknown mnemonic: FOO");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\n NOP\nENDM\nL1: M", "Unknown mnemonic: M");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\n NOP\nENDM\nL1 M", "Unknown mnemonic: M");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("inst Missing", "Unknown mnemonic: MISSING");
}

TEST_CASE(StructureDefinitionErrors) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n a St\nSt ENDS", "Structure 'St' cannot contain itself.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n a Pt\nSt ENDS\nPt STRUCT\n x BYTE\nPt ENDS", "Structure type 'Pt' used before its definition.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("inst Pt\nPt STRUCT\n x BYTE\nPt ENDS", "Structure type 'Pt' used before its definition.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\n x WORD\nSt ENDS", "Duplicate structure field: St.x");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\nSt STRUCT\n y BYTE\nSt ENDS", "Duplicate structure definition: St");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n a Missing\nSt ENDS", "Unknown structure type: Missing");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("inst Missing", "Unknown mnemonic: MISSING");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("Other ENDS", "ENDS without STRUCT.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nOther ENDS", "ENDS name 'Other' does not match current structure 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE", "Unterminated STRUCT block (missing ENDS).");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n NOP\nSt ENDS", "Only field declarations are allowed inside STRUCT 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n LD A, 5\nSt ENDS", "Only field declarations are allowed inside STRUCT 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n LD BYTE 1\nSt ENDS", "Only field declarations are allowed inside STRUCT 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n 1bad BYTE\nSt ENDS", "Only field declarations are allowed inside STRUCT 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\n NOP\nENDM\nSt STRUCT\n M arg\nSt ENDS", "Only field declarations are allowed inside STRUCT 'St'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 0\nHidden STRUCT\n x BYTE 1\nHidden ENDS\nENDIF\ninst Hidden", "Unknown structure type: Hidden");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\n.local St", "Structure instance cannot use a local label: '.local'.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\ninst St 5", "Structure instance values are not supported: 5");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\nSt", "Duplicate symbol definition: St");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\nplayers St[3]", "Unknown mnemonic: ST[3]");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE\nSt ENDS\nU UNION\n x BYTE\nU ENDS", "Unknown mnemonic: UNION");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\nSt STRUCT\n x BYTE\nSt ENDS\nENDM\nM", "Structure definitions are not supported inside a macro.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("REPT 1\nSt STRUCT\n x BYTE\nSt ENDS\nENDR", "Structure definitions are not supported inside a loop.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("Outer PROC\nLOCAL Inner\nInner STRUCT\n x BYTE\nInner ENDS\nENDP", "Structures in PROC with local names are not supported.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("Outer PROC\nLOCAL x\nSt STRUCT\n a BYTE\nSt ENDS\nENDP", "Structures in PROC with local names are not supported.");
}

TEST_CASE(StructureKeywordCompatibilityLabels) {
    ASSERT_CODE(R"(
        ORG 0x10
        STRUCT:
            NOP
        ENDS:
            NOP
            LD A, STRUCT
            LD B, ENDS
            LD HL, ENDS
            JP STRUCT
    )", {0x00, 0x00, 0x3E, 0x10, 0x06, 0x11, 0x21, 0x11, 0x00, 0xC3, 0x10, 0x00});
    ASSERT_CODE(R"(
        ORG 0x30
        STRUCT
            NOP
        ENDS
            NOP
            LD A, STRUCT
            LD B, ENDS
    )", {0x00, 0x00, 0x3E, 0x30, 0x06, 0x31});
}
