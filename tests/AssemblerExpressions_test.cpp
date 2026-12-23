// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

void ASSERT_RAND_IN_RANGE(const std::string& asm_code, int min_val, int max_val) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", asm_code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    bool success = assembler.compile("main.asm", 0x0000);
    if (!success) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Compilation failed for '" << asm_code << "'\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    if (blocks.empty() || blocks[0].size == 0) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: No code generated for '" << asm_code << "'\n";
        tests_failed++;
        return;
    }

    uint8_t generated_value = bus.peek(blocks[0].start_address);
    if (generated_value >= min_val && generated_value <= max_val) {
        tests_passed++;
    } else {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: RAND value out of range for '" << asm_code << "'\n";
        std::cerr << "  Expected range: [" << min_val << ", " << max_val << "], Got: " << (int)generated_value << "\n";
        tests_failed++;
    }
}

void reset_rand_seed() {
    // This is a bit of a hack. Since the random generator is static inside a lambda,
    // we can't easily reset it. To get a fresh sequence for tests, we compile
    // a dummy expression that re-initializes the static generator.
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "DB RAND(0,0)");
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    assembler.compile("main.asm");
}

TEST_CASE(AdvancedConstantsAndExpressions) {
    // 1. SET based on an EQU constant
    ASSERT_CODE(R"(
        BASE_VAL EQU 100
        OFFSET_VAL SET BASE_VAL + 5
        LD A, OFFSET_VAL
    )", {0x3E, 105});

    // 2. EQU based on a SET constant (EQU should be fixed to the value of SET at that point)
    ASSERT_CODE(R"(
        VAR_SET SET 50
        CONST_EQU EQU VAR_SET * 2
        VAR_SET SET 60 ; This redefinition should not affect CONST_EQU
        LD A, CONST_EQU
        LD B, VAR_SET
    )", {0x3E, 100, 0x06, 60});
}

TEST_CASE(ExpressionEvaluation) {
    std::string code = R"(
        VAL1 EQU 10
        VAL2 EQU 2
        LD A, VAL1 * VAL2 + 5 ; 25
        LD B, (VAL1 + VAL2) / 3 ; 4
        LD C, VAL1 & 0x0C ; 8
    )";
    std::vector<uint8_t> expected = {
        0x3E, 25, // LD A, 25
        0x06, 4,  // LD B, 4
        0x0E, 8   // LD C, 8
    };
    ASSERT_CODE(code, expected);
}

TEST_CASE(AlternativeNumberPrefixes) {
    // Test $ for Hexadecimal (e.g. $FF)
    ASSERT_CODE("LD A, $10", {0x3E, 0x10});
    ASSERT_CODE("LD BC, $ABCD", {0x01, 0xCD, 0xAB});
    ASSERT_CODE("DB $01, $02", {0x01, 0x02});

    // Test % for Binary (e.g. %10101010)
    ASSERT_CODE("LD A, %10101010", {0x3E, 0xAA});
    ASSERT_CODE("LD B, %1100", {0x06, 0x0C});
    ASSERT_CODE("DB %11110000", {0xF0});

    // Test mixed usage in expressions
    ASSERT_CODE("LD A, $0F + %00010000", {0x3E, 0x1F});
    ASSERT_CODE("LD A, $A", {0x3E, 0x0A});
    ASSERT_CODE("LD A, %1", {0x3E, 0x01});

    // Verify $ as current address still works (regression test)
    ASSERT_CODE("NOP\nDB $", {0x00, 0x01});

    // Verify % as modulo operator still works (regression test)
    // Note: % followed by space or non-binary digit is treated as operator
    ASSERT_CODE("LD A, 10 % 3", {0x3E, 0x01});

    ASSERT_CODE("LD A, 10h", {0x3E, 0x10});
    ASSERT_CODE("LD A, 10H", {0x3E, 0x10});
    ASSERT_CODE("LD A, 1010b", {0x3E, 0x0A});
    ASSERT_CODE("LD A, 1010B", {0x3E, 0x0A});


    Z80::Assembler<Z80::StandardBus>::Config config;
    
    config.numbers.allow_hex_prefix_0x = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 0x10", config, "Invalid expression or unknown operand: '0x10'");
    
    config.numbers.allow_hex_prefix_dollar = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, $10", config, "Invalid expression or unknown operand: '$10'");
    
    config.numbers.allow_hex_suffix_h = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 10h", config, "Invalid expression or unknown operand: '10h'");
    
    config.numbers.allow_bin_prefix_percent = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, %10", config, "Invalid expression syntax for binary operator.");
    
    config.numbers.allow_bin_suffix_b = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 10b", config, "Invalid expression or unknown operand: '10b'");
}

TEST_CASE(ComprehensiveExpressionEvaluation) {
    // Test basic arithmetic operators
    ASSERT_CODE("VAL EQU 10 - 5\nLD A, VAL", {0x3E, 5});
    ASSERT_CODE("VAL EQU 10 * 2\nLD A, VAL", {0x3E, 20});
    ASSERT_CODE("VAL EQU 20 / 4\nLD A, VAL", {0x3E, 5});
    ASSERT_CODE("VAL EQU 21 % 5\nLD A, VAL", {0x3E, 1});

    // Test bitwise operators
    ASSERT_CODE("VAL EQU 0b1100 | 0b0101\nLD A, VAL", {0x3E, 0b1101}); // 13
    ASSERT_CODE("VAL EQU 0b1100 & 0b0101\nLD A, VAL", {0x3E, 0b0100}); // 4
    ASSERT_CODE("VAL EQU 0b1100 ^ 0b0101\nLD A, VAL", {0x3E, 0b1001}); // 9
    ASSERT_CODE("VAL EQU 5 << 2\nLD A, VAL", {0x3E, 20});
    ASSERT_CODE("VAL EQU 20 >> 1\nLD A, VAL", {0x3E, 10});

    // Test operator precedence
    ASSERT_CODE("VAL EQU 2 + 3 * 4\nLD A, VAL", {0x3E, 14}); // 2 + 12
    ASSERT_CODE("VAL EQU 10 | 1 & 12\nLD A, VAL", {0x3E, 10}); // 10 | (1 & 12) = 10 | 0 = 10

    // Test parentheses
    ASSERT_CODE("VAL EQU (2 + 3) * 4\nLD A, VAL", {0x3E, 20});
    ASSERT_CODE("VAL EQU (10 | 1) & 12\nLD A, VAL", {0x3E, 8}); // 11 & 12 = 8

    // Test complex expression
    ASSERT_CODE(R"(
        VAL1 EQU 10
        VAL2 EQU 2
        VAL3 EQU (VAL1 + 5) * VAL2 / (10 - 5) ; (15 * 2) / 5 = 30 / 5 = 6
        LD A, VAL3
    )", {0x3E, 6});

    // Test HIGH() and LOW() functions
    ASSERT_CODE("ADDR EQU 0x1234\nLD A, HIGH(ADDR)", {0x3E, 0x12});
    ASSERT_CODE("ADDR EQU 0x1234\nLD A, LOW(ADDR)", {0x3E, 0x34});
    ASSERT_CODE("LD A, HIGH(0xABCD)", {0x3E, 0xAB});
    ASSERT_CODE("LD A, LOW(0xABCD)", {0x3E, 0xCD});
    ASSERT_CODE("ADDR EQU 0x1234\nLD A, HIGH(ADDR+1)", {0x3E, 0x12});
    ASSERT_CODE("ADDR EQU 0x1234\nLD A, LOW(ADDR+1)", {0x3E, 0x35});

    // Test negative numbers (as 0 - n)
    ASSERT_CODE("LD A, 0-5", {0x3E, (uint8_t)-5}); // 0xFB

    // Test a very complex expression
    ASSERT_CODE(R"(
        V1 EQU 5
        V2 EQU 10
        V3 EQU 0x40
        ; Expression: (((5 << 2) + (10 * 3)) & 0x7F) | (0x40 - (20 / 2))
        ;             ((( 20 )   + (  30  )) & 0x7F) | (0x40 - (  10  ))
        ;             ((      50          ) & 0x7F) | (     0x36      )
        ;             (      0x32          & 0x7F) | (     0x36      ) -> 0x32 | 0x36 = 0x36
        COMPLEX_VAL EQU (((V1 << 2) + (V2 * 3)) & 0x7F) | (V3 - (20 / 2))
        LD A, COMPLEX_VAL
    )", {0x3E, 0x36});

    // Test unary plus
    ASSERT_CODE("VAL EQU +5\nLD A, VAL", {0x3E, 5});
    ASSERT_CODE("VAL EQU 10 * +2\nLD A, VAL", {0x3E, 20});
    ASSERT_CODE("VAL EQU +(2+3)\nLD A, VAL", {0x3E, 5});
    ASSERT_CODE("VAL EQU -+5\nLD A, VAL", {0x3E, (uint8_t)-5});

    // Test bitwise NOT
    ASSERT_CODE("VAL EQU ~0\nLD A, VAL", {0x3E, (uint8_t)-1});
    ASSERT_CODE("VAL EQU ~0b01010101\nLD A, VAL", {0x3E, 0b10101010});
    ASSERT_CODE("VAL EQU 5 + ~2\nLD A, VAL", {0x3E, (uint8_t)(5 + ~2)});

    // Test comparison and logical operators
    ASSERT_CODE("VAL EQU 10 > 5\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU 5 < 10\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU 10 >= 10\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU 5 <= 5\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU 10 == 10\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU 10 != 5\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU (1 && 1)\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU (1 || 0)\nLD A, VAL", {0x3E, 1});
    ASSERT_CODE("VAL EQU (5 > 2) && (10 < 20)\nLD A, VAL", {0x3E, 1});

    // DEFINED operator
    ASSERT_CODE("DEF_SYM EQU 1\nDB DEFINED \"DEF_SYM\", DEFINED \"UNDEF_SYM\"", {1, 0});
    
    // ISNUMBER
    ASSERT_CODE("DB ISNUMBER(123), ISNUMBER(\"123\"), ISNUMBER(\"abc\")", {1, 1, 0});
    
    // VAL error handling
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"abc\")", "VAL argument is not a valid number: \"abc\"");
    
    // ASC
    ASSERT_CODE("DB ASC(\"A\"), ASC(\"Hello\")", {65, 72});
    
    // CHARS
    ASSERT_CODE("DD CHARS(\"AB\")", {0x41, 0x42, 0x00, 0x00}); // Little endian 0x41, 0x42 -> 0x4241
    
    // INT
    ASSERT_CODE("DB INT(3.14), INT(-3.9)", {3, (uint8_t)-3});
    
    // STRLEN
    ASSERT_CODE("DB STRLEN(\"Hello\")", {5});
    
    // STRIN
    ASSERT_CODE("DB STRIN(\"Hello\", \"el\"), STRIN(\"Hello\", \"z\")", {2, 0});
    
    // REPLACE
    // "Hello" -> replace "l" with "L" -> "HeLLo"
    ASSERT_CODE("DM REPLACE(\"Hello\", \"l\", \"L\")", {'H', 'e', 'L', 'L', 'o'});
    
    // LCASE / UCASE
    ASSERT_CODE("DM LCASE(\"AbC\")", {'a', 'b', 'c'});
    ASSERT_CODE("DM UCASE(\"AbC\")", {'A', 'B', 'C'});
    
    // MEM
    // We need to pre-populate memory for this test.
    Z80::StandardBus bus;
    bus.poke(0x100, 0x55);
    MockFileProvider file_provider;
    TestAssembler assembler(&bus, &file_provider);
    ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB MEM(0x100)", {0x55});
    
    // FILESIZE
    // MockFileProvider implements file_size.
    file_provider.add_source("data.bin", "123");
    ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB FILESIZE(\"data.bin\")", {3});
    
    // Math functions
    ASSERT_CODE("DB ROUND(ASINH(0))", {0});
    ASSERT_CODE("DB ROUND(ACOSH(1))", {0});
    ASSERT_CODE("DB ROUND(ATANH(0))", {0});
    ASSERT_CODE("DB ROUND(HYPOT(3, 4))", {5});
    ASSERT_CODE("DB ROUND(FMOD(5.5, 2.0) * 10)", {15}); // 1.5 * 10 = 15
    
    // Ternary operator
    ASSERT_CODE("DB 1 ? 10 : 20", {10});
    ASSERT_CODE("DB 0 ? 10 : 20", {20});
}

TEST_CASE(LogicalNOTOperator) {
    ASSERT_CODE("LD A, !1", {0x3E, 0});
    ASSERT_CODE("LD A, !0", {0x3E, 1});
    ASSERT_CODE("LD A, !5", {0x3E, 0});
    ASSERT_CODE("LD A, !-1", {0x3E, 0});
    ASSERT_CODE("LD A, !!1", {0x3E, 1});
    ASSERT_CODE("LD A, !!0", {0x3E, 0});
    ASSERT_CODE("LD A, !(1==1)", {0x3E, 0});
    ASSERT_CODE("LD A, !(1==0)", {0x3E, 1});
    ASSERT_CODE("VAL_A EQU 10\nLD A, !VAL_A", {0x3E, 0});
    ASSERT_CODE("VAL_B EQU 0\nLD A, !VAL_B", {0x3E, 1});
}

TEST_CASE(ExpressionOperators) {
    // Tests for word and symbolic operators

    // Arithmetic operators
    ASSERT_CODE("LD A, 10 + 3", {0x3E, 13});
    ASSERT_CODE("LD A, 10 - 3", {0x3E, 7});
    ASSERT_CODE("LD A, 10 * 3", {0x3E, 30});
    ASSERT_CODE("LD A, 10 / 3", {0x3E, 3});
    ASSERT_CODE("LD A, 10 % 3", {0x3E, 1});
    ASSERT_CODE("LD A, 10 MOD 3", {0x3E, 1});

    // Bitwise operators
    ASSERT_CODE("LD A, 0b1010 | 0b0110", {0x3E, 0b1110});
    ASSERT_CODE("LD A, 0b1010 OR 0b0110", {0x3E, 0b1110});

    ASSERT_CODE("LD A, 0b1010 & 0b0110", {0x3E, 0b0010});
    ASSERT_CODE("LD A, 0b1010 AND 0b0110", {0x3E, 0b0010});

    ASSERT_CODE("LD A, 0b1010 ^ 0b0110", {0x3E, 0b1100});
    ASSERT_CODE("LD A, 0b1010 XOR 0b0110", {0x3E, 0b1100});

    ASSERT_CODE("LD A, 5 << 2", {0x3E, 20});
    ASSERT_CODE("LD A, 5 SHL 2", {0x3E, 20});

    ASSERT_CODE("LD A, 16 >> 2", {0x3E, 4});
    ASSERT_CODE("LD A, 16 SHR 2", {0x3E, 4});

    // Comparison operators
    ASSERT_CODE("LD A, 10 > 5", {0x3E, 1});
    ASSERT_CODE("LD A, 10 GT 5", {0x3E, 1});
    ASSERT_CODE("LD A, 5 > 10", {0x3E, 0});
    ASSERT_CODE("LD A, 5 GT 10", {0x3E, 0});

    ASSERT_CODE("LD A, 5 < 10", {0x3E, 1});
    ASSERT_CODE("LD A, 5 LT 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 < 5", {0x3E, 0});
    ASSERT_CODE("LD A, 10 LT 5", {0x3E, 0});

    ASSERT_CODE("LD A, 10 >= 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 GE 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 >= 5", {0x3E, 1});
    ASSERT_CODE("LD A, 10 GE 5", {0x3E, 1});
    ASSERT_CODE("LD A, 5 >= 10", {0x3E, 0});
    ASSERT_CODE("LD A, 5 GE 10", {0x3E, 0});

    ASSERT_CODE("LD A, 5 <= 5", {0x3E, 1});
    ASSERT_CODE("LD A, 5 LE 5", {0x3E, 1});
    ASSERT_CODE("LD A, 5 <= 10", {0x3E, 1});
    ASSERT_CODE("LD A, 5 LE 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 <= 5", {0x3E, 0});
    ASSERT_CODE("LD A, 10 LE 5", {0x3E, 0});

    ASSERT_CODE("LD A, 10 == 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 EQ 10", {0x3E, 1});
    ASSERT_CODE("LD A, 10 == 5", {0x3E, 0});
    ASSERT_CODE("LD A, 10 EQ 5", {0x3E, 0});

    ASSERT_CODE("LD A, 10 != 5", {0x3E, 1});
    ASSERT_CODE("LD A, 10 NE 5", {0x3E, 1});
    ASSERT_CODE("LD A, 10 != 10", {0x3E, 0});
    ASSERT_CODE("LD A, 10 NE 10", {0x3E, 0});

    // Logical operators
    ASSERT_CODE("LD A, 1 && 1", {0x3E, 1});
    ASSERT_CODE("LD A, 1 && 0", {0x3E, 0});
    ASSERT_CODE("LD A, 0 && 0", {0x3E, 0});

    ASSERT_CODE("LD A, 1 || 0", {0x3E, 1});
    ASSERT_CODE("LD A, 0 || 1", {0x3E, 1});
    ASSERT_CODE("LD A, 0 || 0", {0x3E, 0});

    // Unary operators
    ASSERT_CODE("LD A, -5", {0x3E, (uint8_t)-5});
    ASSERT_CODE("LD A, ~0b01010101", {0x3E, 0b10101010});
    ASSERT_CODE("LD A, NOT 0b01010101", {0x3E, 0b10101010});
    ASSERT_CODE("LD A, !1", {0x3E, 0});
    ASSERT_CODE("LD A, !0", {0x3E, 1});

    // Check operator precedence
    ASSERT_CODE("LD A, 2 + 3 * 4", {0x3E, 14});
    ASSERT_CODE("LD A, 2 + 3 GT 4", {0x3E, 1}); // (2+3) > 4
    ASSERT_CODE("LD A, 10 AND 12 + 1", {0x3E, 8}); // 10 & (12+1) -> 10 & 13 = 8

    // Check functions
    ASSERT_CODE("LD A, HIGH(0x1234)", {0x3E, 0x12});
    ASSERT_CODE("LD A, LOW(0x1234)", {0x3E, 0x34});

    // Invalid expressions
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 / 0", "Division by zero.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 MOD 0", "Division by zero.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 % 0", "Division by zero.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, (10 + 2", "Mismatched parentheses or braces in expression."); // Missing closing parenthesis
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 + * 2", "Invalid expression syntax for binary operator."); // Invalid syntax

    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB {", "Invalid expression syntax.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB }", "Mismatched braces {} in expression.");
}

TEST_CASE(MathFunctionsInExpressions) {
    // Trigonometric function tests (results are cast to int32_t)
    ASSERT_CODE("LD A, SIN(0)", {0x3E, 0});
    ASSERT_CODE("LD A, COS(0)", {0x3E, 1});
    ASSERT_CODE("LD A, TAN(0)", {0x3E, 0});
    ASSERT_CODE("LD A, ROUND(SIN(MATH_PI / 2))", {0x3E, 1}); // sin(pi/2)
    ASSERT_CODE("LD A, ROUND(COS(MATH_PI))", {0x3E, (uint8_t)-1}); // cos(pi)
    ASSERT_CODE("LD A, ASIN(1)", {0x3E, 1}); // asin(1) ~= 1.57, cast to 1
    ASSERT_CODE("LD A, ACOS(1)", {0x3E, 0});
    ASSERT_CODE("LD A, ATAN(1)", {0x3E, 0}); // atan(1) ~= 0.785, cast to 0
    ASSERT_CODE("LD A, ATAN2(1, 0)", {0x3E, 1}); // atan2(1,0) ~= 1.57, cast to 1

    // Power and logarithmic function tests
    ASSERT_CODE("LD A, ABS(-123.0)", {0x3E, 123});
    ASSERT_CODE("LD A, POW(2, 7)", {0x3E, 128});
    ASSERT_CODE("LD A, SQRT(64)", {0x3E, 8});
    ASSERT_CODE("LD A, LOG(1)", {0x3E, 0}); // natural log
    ASSERT_CODE("LD A, LOG10(1000)", {0x3E, 3});
    ASSERT_CODE("LD A, LOG2(256)", {0x3E, 8});
    ASSERT_CODE("LD A, EXP(0)", {0x3E, 1});

    // Rounding function tests
    ASSERT_CODE("LD A, FLOOR(9.9)", {0x3E, 9});
    ASSERT_CODE("LD A, CEIL(9.1)", {0x3E, 10});
    ASSERT_CODE("LD A, ROUND(9.5)", {0x3E, 10});
    ASSERT_CODE("LD A, ROUND(9.4)", {0x3E, 9});

    // Test random function - check if the value is within the expected range.
    ASSERT_RAND_IN_RANGE("DB RAND(1, 10)", 1, 10);
    ASSERT_RAND_IN_RANGE("DB RAND(50, 100)", 50, 100);

    // Complex expression with functions
    ASSERT_CODE("LD A, SQRT(POW(3,2) + POW(4,2))", {0x3E, 5}); // SQRT(9+16) = SQRT(25) = 5

    // Test built-in constants
    ASSERT_CODE("LD A, TRUE", {0x3E, 1});
    ASSERT_CODE("LD A, FALSE", {0x3E, 0});
    ASSERT_CODE("LD A, MATH_PI", {0x3E, 3}); // PI (3.14...) is truncated to 3
    ASSERT_CODE("LD A, MATH_E", {0x3E, 2});  // E (2.71...) is truncated to 2
    ASSERT_CODE("LD A, ROUND(LOG(MATH_E))", {0x3E, 1});
    ASSERT_CODE("LD A, 5 * TRUE", {0x3E, 5});
}

TEST_CASE(SgnFunctionInExpressions) {
    ASSERT_CODE("LD A, SGN(123)", {0x3E, 1});
    ASSERT_CODE("LD A, SGN(-45)", {0x3E, (uint8_t)-1});
    ASSERT_CODE("LD A, SGN(0)", {0x3E, 0});
    ASSERT_CODE("LD A, SGN(123.45)", {0x3E, 1});
    ASSERT_CODE("LD A, SGN(-0.5)", {0x3E, (uint8_t)-1});
    ASSERT_CODE("LD A, SGN(0.0)", {0x3E, 0});
}

TEST_CASE(MathFunctionsExtended) {
    // Hyperbolic functions
    ASSERT_CODE("LD A, ROUND(SINH(0))", {0x3E, 0});
    ASSERT_CODE("LD A, ROUND(COSH(0))", {0x3E, 1});
    ASSERT_CODE("LD A, ROUND(TANH(1))", {0x3E, 1}); // tanh(1) ~= 0.76

    // Truncation
    ASSERT_CODE("LD A, TRUNC(3.9)", {0x3E, 3});
    ASSERT_CODE("LD A, TRUNC(-3.9)", {0x3E, (uint8_t)-3});

    // Random functions - check syntax and range
    ASSERT_RAND_IN_RANGE("DB RND() * 100", 0, 99); // RND() is [0.0, 1.0)
    ASSERT_RAND_IN_RANGE("DB RRND(10, 20)", 10, 20);
    // Also test RAND here to ensure its syntax is checked
    ASSERT_RAND_IN_RANGE("DB RAND(1, 100)", 1, 100);
}

TEST_CASE(FloatingPointAndVariadicExpressions) {
    // Test floating point numbers in expressions
    ASSERT_CODE("LD A, 3.14 * 2", {0x3E, 6}); // 6.28 is truncated to 6
    ASSERT_CODE("LD A, 10.5 - 2.5", {0x3E, 8});
    ASSERT_CODE("LD A, 7.5 + 2", {0x3E, 9});
    ASSERT_CODE("LD A, 10.0 / 4.0", {0x3E, 2}); // 2.5 is truncated to 2
    ASSERT_CODE("DB 1.5 * 4", {6});

    // Test MIN() function with variadic arguments
    ASSERT_CODE("LD A, MIN(10, 20)", {0x3E, 10});
    ASSERT_CODE("LD A, MIN(30, 15, 25)", {0x3E, 15});
    ASSERT_CODE("LD A, MIN(5, 2, 8, 3, 9)", {0x3E, 2});

    // Test MAX() function with variadic arguments
    ASSERT_CODE("LD A, MAX(10, 20)", {0x3E, 20});
    ASSERT_CODE("LD A, MAX(30, 15, 25)", {0x3E, 30});
    ASSERT_CODE("LD A, MAX(5, 2, 8, 3, 9)", {0x3E, 9});

    // Test MIN/MAX with floating point and mixed arguments
    ASSERT_CODE("LD A, MIN(3.14, 8.5, 2.9)", {0x3E, 2}); // 2.9 is truncated to 2
    ASSERT_CODE("LD A, MAX(3.14, 8.5, 2.9)", {0x3E, 8}); // 8.5 is truncated to 8
    ASSERT_CODE("LD A, MIN(10, 3.5, 12)", {0x3E, 3});
    ASSERT_CODE("LD A, MAX(10, 3.5, 12)", {0x3E, 12});

    // Test MIN/MAX with expressions as arguments
    ASSERT_CODE("LD A, MIN(2*5, 3+3, 20/2)", {0x3E, 6}); // MIN(10, 6, 10)
    ASSERT_CODE("LD A, MAX(2*5, 3+3, 20/2)", {0x3E, 10}); // MAX(10, 6, 10)

    // Test MIN/MAX with functions as arguments
    ASSERT_CODE("LD A, MIN(HIGH(0x1234), LOW(0x5678), 50)", {0x3E, 18}); // MIN(18, 120, 50)
    ASSERT_CODE("LD A, MAX(HIGH(0x1234), LOW(0x5678), 50)", {0x3E, 120}); // MAX(18, 120, 50)

    // Test MIN/MAX with the problematic expression from the bug report
    ASSERT_CODE("LD A, MIN(HIGH(0x1234), LOW(0x1234), 3.14*8)", {0x3E, 18}); // MIN(18, 52, 25)

    // Test error cases for MIN/MAX
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, MIN()", "Function MIN expects at least 2 arguments, but got 0"); // No arguments
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, MIN(10)", "Function MIN expects at least 2 arguments, but got 1"); // One argument
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, MAX()", "Function MAX expects at least 2 arguments, but got 0"); // No arguments
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, MAX(10)", "Function MAX expects at least 2 arguments, but got 1"); // One argument
}

TEST_CASE(SignedNumbersFix) {
    // Test INT32_MIN (-2147483648) which caused issues with simple negation
    // 0x80000000 -> Little Endian: 00 00 00 80
    ASSERT_CODE("DEFD -2147483648", {0x00, 0x00, 0x00, 0x80});
    
    // Test normal negative number (-10 -> 0xFFFFFFF6)
    ASSERT_CODE("DEFD -10", {0xF6, 0xFF, 0xFF, 0xFF});
    
    // Test boundary of positive signed 32-bit (0x7FFFFFFF)
    ASSERT_CODE("DEFD 2147483647", {0xFF, 0xFF, 0xFF, 0x7F});
    
    // Test unsigned 32-bit that looks like negative signed (0xFFFFFFFF -> -1)
    ASSERT_CODE("DEFD 0xFFFFFFFF", {0xFF, 0xFF, 0xFF, 0xFF});
}

TEST_CASE(MemoryAccessOperator) {
    // Test 1: Basic read from a numeric address
    ASSERT_BLOCKS(R"(
        ORG 0x100
        DB 0xDE, 0xAD, 0xBE, 0xEF

        ORG 0x200
        LD A, {0x101} ; Read 0xAD
        LD B, {0x103} ; Read 0xEF
    )", {
        {0x100, {0xDE, 0xAD, 0xBE, 0xEF}},
        {0x200, {0x3E, 0xAD, 0x06, 0xEF}}
    });

    // Test 2: Read using a label
    ASSERT_CODE(R"(
        MyData:
            DB 10, 20, 30, 40
        LD A, {MyData + 2} ; Read 30
    )", {
        10, 20, 30, 40,
        0x3E, 30
    });

    // Test 3: Read a byte, resolving label with forward reference, but data is set later
    ASSERT_CODE(R"(
        LD A, {ForwardData}
        NOP
    ForwardData:
        DB 0x99
    )", {
        0x3E, 0x00, // LD A, 0x00
        0x00,       // NOP
        0x99        // DB 0x99
    });
}

TEST_CASE(TernaryOperator) {
    // --- Numeric tests ---
    // Simple true condition
    ASSERT_CODE("DB 1 ? 10 : 20", {10});
    // Simple false condition
    ASSERT_CODE("DB 0 ? 10 : 20", {20});
    // Expression as condition (true)
    ASSERT_CODE("DB (5 > 2) ? 100 : 200", {100});
    // Expression as condition (false)
    ASSERT_CODE("DB (5 < 2) ? 100 : 200", {200});
    // Expressions in branches
    ASSERT_CODE("DB 1 ? 10+5 : 20-5", {15});
    ASSERT_CODE("DB 0 ? 10+5 : 20-5", {15});

    // --- String tests ---
    // Simple true condition
    ASSERT_CODE("DB 1 ? \"A\" : \"B\"", {'A'});
    // Simple false condition
    ASSERT_CODE("DB 0 ? \"A\" : \"B\"", {'B'});
    // Longer strings
    ASSERT_CODE("DB 1 ? \"OK\" : \"FAIL\"", {'O', 'K'});
    ASSERT_CODE("DB 0 ? \"FAIL\" : \"OK\"", {'O', 'K'});
    // Concatenation in branches
    ASSERT_CODE("DB 1 ? \"A\"+\"B\" : \"C\"", {'A', 'B'});
    ASSERT_CODE("DB 0 ? \"A\" : \"B\"+\"C\"", {'B', 'C'});

    // --- Forward reference tests ---
    // Condition dependent on forward reference
    ASSERT_CODE(R"(
        DB DO_TRUE ? 100 : 200
        DO_TRUE EQU 1
    )", {100});
    ASSERT_CODE(R"(
        DB DO_FALSE ? 100 : 200
        DO_FALSE EQU 0
    )", {200});
    // Branches dependent on forward reference
    ASSERT_CODE(R"(
        DB 1 ? VAL_A : VAL_B
        VAL_A EQU 55
        VAL_B EQU 99
    )", {55});
    ASSERT_CODE(R"(
        DB 0 ? VAL_A : VAL_B
        VAL_A EQU 55
        VAL_B EQU 99
    )", {99});

    // --- Nested tests ---
    // True -> True
    ASSERT_CODE("DB 1 ? (1 ? 10 : 20) : 30", {10});
    // True -> False
    ASSERT_CODE("DB 1 ? (0 ? 10 : 20) : 30", {20});
    // False -> True
    ASSERT_CODE("DB 0 ? 10 : (1 ? 20 : 30)", {20});
    // False -> False
    ASSERT_CODE("DB 0 ? 10 : (0 ? 20 : 30)", {30});

    // --- Complex expressions ---
    // Nested with forward reference
    ASSERT_CODE(R"(
        DB OUTER_COND ? (INNER_COND ? VAL_A : VAL_B) : VAL_C
        OUTER_COND EQU 1
        INNER_COND EQU 0
        VAL_A EQU 11
        VAL_B EQU 22
        VAL_C EQU 33
    )", {22});

    // Nested with strings
    ASSERT_CODE("DB 1 ? (0 ? \"A\" : \"B\") : \"C\"", {'B'});
    ASSERT_CODE("DB 0 ? \"A\" : (1 ? \"B\" : \"C\")", {'B'});

    // Check if labels with '?' are not parsed as ternary operator
    ASSERT_CODE(R"(
        label?: NOP
        JP label?
    )", {0x00, 0xC3, 0x00, 0x00});
}

TEST_CASE(CustomOperators) {
    // Test 1: Add a binary power operator '**'
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        TestAssembler::OperatorInfo power_op_info = {
            95,  // Precedence (higher than *, /)
            false, // is_unary
            true, // right_assoc for power operator
            [](TestAssembler::Context& ctx, const std::vector<TestAssembler::Value>& args) {
                return TestAssembler::Value{TestAssembler::Value::Type::IMMEDIATE, pow(args[0].n_val.asDouble(), args[1].n_val.asDouble())};
            }
        };
        assembler.public_add_custom_operator("**", power_op_info);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB 2 ** 0", {1});
        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB 2 ** 7", {128});
    }

    // Test 2: Add a unary 'SQR' operator
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        assembler.public_add_custom_operator("SQR", {100, true, false, [](TestAssembler::Context&, const std::vector<TestAssembler::Value>& args) {
            return TestAssembler::Value{TestAssembler::Value::Type::IMMEDIATE, args[0].n_val * args[0].n_val};
        }});
        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB SQR 9", {81});
    }
}

TEST_CASE(CustomFunctionsAndConstants) {
    // Test 1: Add a custom constant
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        assembler.public_add_custom_constant("MY_CONST", 123.0);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB MY_CONST", {123});
    }

    // Test 2: Add a custom function 'DOUBLE'
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        TestAssembler::FunctionInfo double_func_info = {
            1, // Number of arguments
            [](TestAssembler::Context&, const std::vector<TestAssembler::Value>& args) {
                return TestAssembler::Value{TestAssembler::Value::Type::IMMEDIATE, args[0].n_val * 2};
            }
        };
        assembler.public_add_custom_function("DOUBLE", double_func_info);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB DOUBLE(21)", {42});
    }

    // Test 3: Attempt to override a built-in constant (should fail)
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);
        bool threw = false;
        std::string message;
        try {
            assembler.public_add_custom_constant("TRUE", 99);
        } catch (const std::runtime_error& e) {
            threw = true;
            message = e.what();
        }
        CHECK_TEST(threw && message.find("Cannot override built-in constant: TRUE") != std::string::npos, "Custom constant cannot override built-in");
    }

    // Test 4: Add a custom function with no arguments
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        TestAssembler::FunctionInfo get_seven_func = {
            0, // No arguments
            [](TestAssembler::Context&, const std::vector<TestAssembler::Value>& args) {
                return TestAssembler::Value{TestAssembler::Value::Type::IMMEDIATE, 7.0};
            }
        };
        assembler.public_add_custom_function("GET_SEVEN", get_seven_func);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB GET_SEVEN()", {7});
    }

    // Test 5: Add a variadic custom function 'SUM'
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        TestAssembler::FunctionInfo sum_func = {
            -1, // Variadic, at least 1 argument
            [](TestAssembler::Context&, const std::vector<TestAssembler::Value>& args) {
                double sum = 0;
                for(const auto& arg : args) {
                    sum += arg.n_val.asDouble();
                }
                return TestAssembler::Value{TestAssembler::Value::Type::IMMEDIATE, sum};
            }
        };
        assembler.public_add_custom_function("SUM", sum_func);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB SUM(1, 2, 3, 4)", {10});
        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "DB SUM(10)", {10});
    }

    // Test 6: Attempt to override a built-in function (should fail)
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);
        TestAssembler::FunctionInfo dummy_func = {0, nullptr};
        bool threw = false;
        std::string message;
        try {
            assembler.public_add_custom_function("SIN", dummy_func);
        } catch (const std::runtime_error& e) {
            threw = true;
            message = e.what();
        }
        CHECK_TEST(threw && message.find("Cannot override built-in function: SIN") != std::string::npos, "Custom function cannot override built-in");
    }
}

TEST_CASE(NewOperators) {
    // Operator + (Math / Sum)
    // Number + Number
    ASSERT_CODE("DB 65 + 1", {66});
    // String (Len=1) + Number
    ASSERT_CODE("DB \"A\" + 1", {66});
    // Number + String (Len=1)
    ASSERT_CODE("DB 1 + \"A\"", {66});
    // String (Len>1) + Number -> ERROR
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB \"AB\" + 1", "Type Mismatch in +: Expected number or single-character string.");

    // Operator + (Concatenation for strings)
    ASSERT_CODE("DB \"A\" + \"B\"", {'A', 'B'});
    ASSERT_CODE("DB \"AB\" + \"CD\"", {'A', 'B', 'C', 'D'});
    ASSERT_CODE("DB \"A\" + \"B\" + \"C\"", {'A', 'B', 'C'});
}

TEST_CASE(SingleCharStringMath) {
    // Arithmetic operators
    ASSERT_CODE("DB \"A\" + 1", {66});
    ASSERT_CODE("DB 'A' + 1", {66});
    ASSERT_CODE("DB 1 + \"A\"", {66});
    ASSERT_CODE("DB \"B\" - \"A\"", {1});
    ASSERT_CODE("DB \"A\" * 2", {130});
    ASSERT_CODE("DB \"d\" / 2", {50}); // 'd' is 100
    ASSERT_CODE("DB \"e\" % 10", {1}); // 'e' is 101

    // Bitwise operators
    ASSERT_CODE("DB \"A\" & 0x0F", {1}); // 65 & 15 = 1
    ASSERT_CODE("DB \"A\" | 0x80", {0xC1}); // 65 | 128 = 193
    ASSERT_CODE("DB \"A\" ^ \"B\"", {3}); // 65 ^ 66 = 3
    ASSERT_CODE("DB ~\"A\"", {0xBE}); // ~65 = -66 = 0xBE

    // Comparison operators
    ASSERT_CODE("DB \"A\" < \"B\"", {1});
    ASSERT_CODE("DB \"B\" > \"A\"", {1});
    ASSERT_CODE("DB \"A\" == 65", {1});
    ASSERT_CODE("DB \"A\" != \"B\"", {1});

    // Functions
    ASSERT_CODE("DB MIN(\"A\", \"B\")", {65});
    ASSERT_CODE("DB MAX(\"A\", \"B\")", {66});
    ASSERT_CODE("DB ABS(\"A\")", {65});
    ASSERT_CODE("DB SGN(\"A\")", {1});
    
    // SQRT(64) = 8. '@' is 64.
    ASSERT_CODE("DB SQRT(\"@\")", {8}); 
    
    // Logical operators
    ASSERT_CODE("DB \"A\" && 1", {1});
    ASSERT_CODE("DB \"A\" || 0", {1});
    ASSERT_CODE("DB !\"A\"", {0}); // !65 is 0
}

TEST_CASE(SingleCharStringParsing) {
    // "A" treated as CHAR_LITERAL (65) in instruction operand
    ASSERT_CODE("LD A, \"A\"", {0x3E, 65});
    
    // "A" treated as number in arithmetic
    ASSERT_CODE("DB \"A\" + 1", {66});
    
    // "A" treated as string for concatenation
    ASSERT_CODE("DM \"A\" + \"B\"", {'A', 'B'});
    
    // 'A' + 'B' -> "AB" (Concatenation of char literals which are now strings)
    ASSERT_CODE("DB 'A' + 'B'", {'A', 'B'});
    
    // Comparison
    ASSERT_CODE("DB \"A\" == 65", {1});
}

TEST_CASE(SingleCharStringOperand) {
    // CHR(65) returns "A" (STRING type). Operands::parse should convert it to CHAR_LITERAL.
    ASSERT_CODE("LD A, CHR(65)", {0x3E, 65}); // 'A'

    // STR(5) returns "5" (STRING type).
    ASSERT_CODE("LD A, STR(5)", {0x3E, 53}); // '5'

    // "A" + "" evaluates to "A" (STRING type).
    ASSERT_CODE("LD A, \"A\" + \"\"", {0x3E, 65});

    // SUBSTR("ABC", 1, 1) -> "B"
    ASSERT_CODE("LD A, SUBSTR(\"ABC\", 1, 1)", {0x3E, 66});

    // ISSTRING checks
    ASSERT_CODE("DB ISSTRING(\"A\")", {1}); // "A" is STRING now
    ASSERT_CODE("DB ISNUMBER(\"A\")", {1}); // "A" is also a NUMBER (char literal)
    ASSERT_CODE("DB ISSTRING(\"AB\")", {1}); // "AB" is STRING
}

TEST_CASE(StringMemoryAddressing) {
    // LD A, ("A") -> LD A, (65) -> 3A 41 00
    ASSERT_CODE("LD A, (\"A\")", {0x3A, 0x41, 0x00});
    
    // LD ("A"), A -> LD (65), A -> 32 41 00
    ASSERT_CODE("LD (\"A\"), A", {0x32, 0x41, 0x00});
    
    // OUT ("A"), A -> OUT (65), A -> D3 41
    ASSERT_CODE("OUT (\"A\"), A", {0xD3, 0x41});

    // LD BC, ("A") -> LD BC, (65) -> ED 4B 41 00
    ASSERT_CODE("LD BC, (\"A\")", {0xED, 0x4B, 0x41, 0x00});

    // LD HL, ("A") -> LD HL, (65) -> 2A 41 00
    ASSERT_CODE("LD HL, (\"A\")", {0x2A, 0x41, 0x00});

    // LD B, ("A") -> LD B, (65) -> Invalid instruction (LD r, (nn) does not exist for B)
    // Parentheses denote memory access, and Z80 only supports LD A, (nn) for 8-bit registers.
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD B, (\"A\")", "Invalid instruction or operands for mnemonic: LD");
}

TEST_CASE(IndexedAddressingWithExpressions) {
    // LD A, (IX + "A") -> LD A, (IX + 65) -> DD 7E 41
    ASSERT_CODE("LD A, (IX + \"A\")", {0xDD, 0x7E, 0x41});

    // LD A, (IX - "A") -> LD A, (IX - 65) -> DD 7E BF
    ASSERT_CODE("LD A, (IX - \"A\")", {0xDD, 0x7E, 0xBF});

    // LD B, (IY + 1 + 2) -> LD B, (IY + 3) -> FD 46 03
    ASSERT_CODE("LD B, (IY + 1 + 2)", {0xFD, 0x46, 0x03});

    // LD (IX + "0"), A -> LD (IX + 48), A -> DD 77 30
    ASSERT_CODE("LD (IX + \"0\"), A", {0xDD, 0x77, 0x30});
}

TEST_CASE(RelationalAndEqualityOperators) {
    // Equality (==, !=)
    ASSERT_CODE("DB 'A' == 65", {1});
    ASSERT_CODE("DB \"A\" == \"A\"", {1});
    ASSERT_CODE("DB \"A\" == 65", {1});
    ASSERT_CODE("DB \"1\" == 49", {1});
    ASSERT_CODE("DB \"1\" == 1", {0});
    ASSERT_CODE("DB \"123\" == 123", {0});
    ASSERT_CODE("DB \"ABC\" == \"ABC\"", {1});
    ASSERT_CODE("DB \"ABC\" == 65", {0});

    // Relational (<, >, <=, >=)
    // Number vs Number
    ASSERT_CODE("DB 10 > 2", {1});
    ASSERT_CODE("DB 2 < 10", {1});
    
    // String vs String (Lexicographical)
    ASSERT_CODE("DB \"AA\" < \"AB\"", {1});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB \"10\" < \"2\"", "Type Mismatch in <: Expected number or single-character string.");
    
    // Mixed (String len=1 vs Number)
    ASSERT_CODE("DB \"A\" > 64", {1});
    ASSERT_CODE("DB 64 < \"A\"", {1});
    

    ASSERT_CODE("DB 65 == \"AB\"", {0});
    ASSERT_CODE("DB 65 != \"AB\"", {1});
}

TEST_CASE(SingleCharStringInstructions) {
    ASSERT_CODE("LD A, \"A\"", {0x3E, 'A'});
    ASSERT_CODE("CP \"8\"", {0xFE, '8'});
    ASSERT_CODE("ADD A, \" \"", {0xC6, ' '});
    ASSERT_CODE("SUB \"a\"", {0xD6, 'a'});
    ASSERT_CODE("LD B, \"*\"", {0x06, '*'});
    ASSERT_CODE("AND \"Z\"", {0xE6, 'Z'});
    ASSERT_CODE("XOR \"1\"", {0xEE, '1'});
    ASSERT_CODE("OR \"@\"", {0xF6, '@'});
}

TEST_CASE(SingleCharStringAsNumberContexts) {
    // Ternary operator
    ASSERT_CODE("DB \"A\" ? 1 : 2", {1});
    ASSERT_CODE("DB CHR(0) ? 1 : 2", {2});

    // D24
    ASSERT_CODE("D24 \"A\"", {0x41, 0x00, 0x00});
    
    // DWORD
    ASSERT_CODE("DWORD \"A\"", {0x41, 0x00, 0x00, 0x00});
    
    // DQ
    ASSERT_CODE("DQ \"A\"", {0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
}

TEST_CASE(Constants64Bit) {
    // Test defining and using a 64-bit constant
    // 0x1122334455667788
    ASSERT_CODE(R"(
        BIG_VAL EQU 0x1122334455667788
        DQ BIG_VAL
    )", {0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11});

    // Test arithmetic with 64-bit constants
    ASSERT_CODE(R"(
        VAL1 EQU 0x100000000000000 ; 2^56 (1 followed by 14 zeros, 15 digits total)
        VAL2 EQU 0x0000000000000001
        RESULT EQU VAL1 + VAL2
        DQ RESULT
    )", {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01});
}

TEST_CASE(StringConversion64Bit) {
    // Test STR() with a large number
    // 1234567890123456789
    std::string code = R"(
        VAL EQU 1234567890123456789
        DB STR(VAL)
    )";
    // Expected bytes are the ASCII characters of the number
    std::string num_str = "1234567890123456789";
    std::vector<uint8_t> expected(num_str.begin(), num_str.end());
    ASSERT_CODE(code, expected);
}

TEST_CASE(Rand64Bit) {
    // Test RAND with a range exceeding 32 bits
    // We can't easily predict the value, but we can ensure it compiles and runs without crashing/truncating arguments
    ASSERT_RAND_IN_RANGE("DB RAND(0x100000000, 0x100000005) & 0xFF", 0, 5);
}

TEST_CASE(ValFunction64Bit) {
    ASSERT_CODE(R"(
        DEFINE VAL_STR "1234567890123456789"
        VAL_NUM EQU VAL(VAL_STR)
        DQ VAL_NUM
    )", {0x15, 0x81, 0xE9, 0x7D, 0xF4, 0x10, 0x22, 0x11}); // 0x112210F47DE98115
}

TEST_CASE(AbsFunction64Bit) {
    ASSERT_CODE(R"(
        VAL_NEG EQU -1234567890123456789
        VAL_POS EQU ABS(VAL_NEG)
        DQ VAL_POS
    )", {0x15, 0x81, 0xE9, 0x7D, 0xF4, 0x10, 0x22, 0x11});
}

TEST_CASE(MinMax64Bit) {
    ASSERT_CODE(R"(
        V1 EQU 0x100000000
        V2 EQU 0x200000000
        RES_MIN EQU MIN(V1, V2)
        RES_MAX EQU MAX(V1, V2)
        DQ RES_MIN
        DQ RES_MAX
    )", {
        0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, // 0x100000000
        0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00  // 0x200000000
    });
}

TEST_CASE(FloatModulo) {
    ASSERT_CODE("DB 6.0 % 4.0", {2});
}

TEST_CASE(FloatEquality) {
    ASSERT_CODE("DB 1.0 == 1.0", {1});
    ASSERT_CODE("DB 1.0 != 1.001", {1});
}

TEST_CASE(ExpressionsDisabled) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.expressions.enabled = false;
    ASSERT_CODE_WITH_OPTS("LD A, 10", {0x3E, 0x0A}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1+1", config, "Invalid expression or unknown operand: '1+1'");
}

TEST_CASE(StringAsNumberExpected) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, \"AB\"", "Invalid instruction or operands for mnemonic: LD");
}
TEST_CASE(DivisionByZeroErrorLocation) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 / 0", "main.asm:1: error: Division by zero.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 MOD 0", "main.asm:1: error: Division by zero.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 10 % 0", "main.asm:1: error: Division by zero.");
}

TEST_CASE(NumberPrefixWithExpressionsDisabled) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.expressions.enabled = false;
    ASSERT_CODE_WITH_OPTS("LD A, 0X10", {0x3E, 0x10}, config);
}

TEST_CASE(TextComparisonsAndConversions) {
    ASSERT_CODE("DB \"AB\" < \"AC\", \"AC\" > \"AB\", \"AB\" <= \"AB\", \"AC\" >= \"AB\"", {1, 1, 1, 1});
    ASSERT_CODE("DB \"AB\" > \"AC\", \"AC\" < \"AB\", \"AB\" >= \"AC\", \"AC\" <= \"AB\"", {0, 0, 0, 0});
    ASSERT_CODE("DB VAL(\"1.5\")*2", {3});
    ASSERT_CODE("DB VAL(\"-1.5\")*2", {0xFD});
    ASSERT_CODE("DB VAL(\"2.25\")*4", {9});
    ASSERT_CODE("F EQU VAL(\"1.5\")\nDB F*2", {3});
    ASSERT_CODE("DB VAL(STR(1.5))*2", {3});
    ASSERT_CODE("DB STR(1.5)", {'1', '.', '5'});
    ASSERT_CODE("DB STR(VAL(\"1.5\"))", {'1', '.', '5'});
    ASSERT_CODE("DB STR(0.0000001)", {'0', '.', '0', '0', '0', '0', '0', '0', '1'});
    ASSERT_CODE("DB STR(-0.0000001)", {'-', '0', '.', '0', '0', '0', '0', '0', '0', '1'});
    ASSERT_CODE("DB STR(10000000000.0 * 10000000000.0)", {'1', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0'});
}

TEST_CASE(ValAndIsNumberFractionSyntax) {
    ASSERT_CODE("DB VAL(\"42\")", {42});
    ASSERT_CODE("DB VAL(\"0x10\")", {16});
    ASSERT_CODE("DB ISNUMBER(\"42\"), ISNUMBER(\"1.5\"), ISNUMBER(\"-1.5\")", {1, 1, 1});
    ASSERT_CODE("DB ISNUMBER(\"1e2\"), ISNUMBER(\"0x1p3\"), ISNUMBER(\"inf\"), ISNUMBER(\"nan\"), ISNUMBER(\" 1.5\")", {0, 0, 0, 0, 0});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"0x1p3\")", "VAL argument is not a valid number: \"0x1p3\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"1e2\")", "VAL argument is not a valid number: \"1e2\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\" 1.5\")", "VAL argument is not a valid number: \" 1.5\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"inf\")", "VAL argument is not a valid number: \"inf\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"nan\")", "VAL argument is not a valid number: \"nan\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\".5\")", "VAL argument is not a valid number: \".5\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"1.\")", "VAL argument is not a valid number: \"1.\"");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB VAL(\"+1.5\")", "VAL argument is not a valid number: \"+1.5\"");
}
