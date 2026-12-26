// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

TEST_CASE(ConditionalCompilation) {
    // Simple IF (true)
    ASSERT_CODE(R"(
        IF 1
            LD A, 1
        ENDIF
    )", {0x3E, 0x01});

    // Simple IF (false)
    ASSERT_CODE(R"(
        IF 0
            LD A, 1
        ENDIF
    )", {});

    // IF with expression
    ASSERT_CODE(R"(
        VALUE EQU 10
        IF VALUE > 5
            LD A, 1
        ENDIF
    )", {0x3E, 0x01});

    // IF with ELSE (IF part taken)
    ASSERT_CODE(R"(
        IF 1
            LD A, 1
        ELSE
            LD A, 2
        ENDIF
    )", {0x3E, 0x01});

    // IF with ELSE (ELSE part taken)
    ASSERT_CODE(R"(
        IF 0
            LD A, 1
        ELSE
            LD A, 2
        ENDIF
    )", {0x3E, 0x02});

    // IFDEF (defined)
    ASSERT_CODE(R"(
        MY_SYMBOL EQU 1
        IFDEF MY_SYMBOL
            LD A, 1
        ENDIF
    )", {0x3E, 0x01});

    // IFDEF (not defined)
    ASSERT_CODE(R"(
        IFDEF MY_UNDEFINED_SYMBOL
            LD A, 1
        ENDIF
    )", {});

    // IFNDEF (not defined)
    ASSERT_CODE(R"(
        IFNDEF MY_UNDEFINED_SYMBOL
            LD A, 1
        ENDIF
    )", {0x3E, 0x01});

    // IFNDEF (defined)
    ASSERT_CODE(R"(
        MY_SYMBOL EQU 1
        IFNDEF MY_SYMBOL
            LD A, 1
        ENDIF
    )", {});

    // Nested IF (all true)
    ASSERT_CODE(R"(
        IF 1
            LD A, 1
            IF 1
                LD B, 2
            ENDIF
            LD C, 3
        ENDIF
    )", {0x3E, 0x01, 0x06, 0x02, 0x0E, 0x03});

    // Nested IF (inner false)
    ASSERT_CODE(R"(
        IF 1
            LD A, 1
            IF 0
                LD B, 2
            ENDIF
            LD C, 3
        ENDIF
    )", {0x3E, 0x01, 0x0E, 0x03});

    // Nested IF (outer false)
    ASSERT_CODE(R"(
        IF 0
            LD A, 1
            IF 1
                LD B, 2
            ENDIF
            LD C, 3
        ENDIF
    )", {});

    // Complex nesting with ELSE
    ASSERT_CODE(R"(
        VERSION EQU 2
        IF VERSION == 1
            LD A, 1
        ELSE
            IF VERSION == 2
                LD A, 2
            ELSE
                LD A, 3
            ENDIF
        ENDIF
    )", {0x3E, 0x02});

    // Error cases
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 1\nLD A, 1", "Unterminated conditional compilation block (missing ENDIF)."); // Missing ENDIF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ENDIF", "ENDIF without IF"); // ENDIF without IF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ELSE", "ELSE without IF"); // ELSE without IF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF 1
        ELSE
        ELSE
        ENDIF
    )", "Multiple ELSE directives for the same IF"); // Double ELSE
}

TEST_CASE(MismatchedControlDirectives) {
    // REPT inside IF, but ENDIF is inside REPT
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        IF 1
            REPT 2
                NOP
            ENDIF
        ENDR
    )", "Mismatched ENDIF.");

    // IF inside REPT, but ENDR is inside IF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        REPT 2
            IF 1
                NOP
            ENDR
        ENDIF
    )", "Mismatched ENDR.");

    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 1\nENDR", "Mismatched ENDR."); // ENDR without REPT
}

TEST_CASE(ReptAndConditionalCompilation) {
    // 1. REPT inside an active IF block
    ASSERT_CODE(R"(
        IF 1
            REPT 2
                NOP
            ENDR
        ENDIF
    )", {0x00, 0x00});

    // 2. REPT inside an inactive IF block (is_skipping should be true)
    ASSERT_CODE(R"(
        IF 0
            REPT 2
                NOP ; This should be skipped
            ENDR
        ENDIF
        LD A, 1
    )", {0x3E, 0x01});

    // 3. REPT inside an active ELSE block
    ASSERT_CODE(R"(
        IF 0
            LD A, 1
        ELSE
            REPT 3
                INC A
            ENDR
        ENDIF
    )", {0x3C, 0x3C, 0x3C});

    // 4. IF inside a REPT block
    ASSERT_CODE(R"(
        REPT 2
            IF 1
                NOP
            ENDIF
            IF 0
                HALT
            ELSE
                INC A
            ENDIF
        ENDR
    )", {0x00, 0x3C, 0x00, 0x3C});
}

TEST_CASE(ReptEndrDirective) {
    // 1. Simple REPT
    ASSERT_CODE(R"(
        REPT 3
            NOP
        ENDR
    )", {0x00, 0x00, 0x00});

    // 2. REPT with an expression
    ASSERT_CODE(R"(
        COUNT EQU 4
        REPT COUNT
            INC A
        ENDR
    )", {0x3C, 0x3C, 0x3C, 0x3C});

    // 3. REPT with zero count
    ASSERT_CODE(R"(
        REPT 0
            HALT
        ENDR
        NOP
    )", {0x00});

    // 4. Nested REPT
    ASSERT_CODE(R"(
        REPT 2
            DB 0xFF
            REPT 3
                DB 0xAA
            ENDR
            DB 0xFF
        ENDR
    )", {0xFF, 0xAA, 0xAA, 0xAA, 0xFF, 0xFF, 0xAA, 0xAA, 0xAA, 0xFF});

    // 5. REPT with a forward reference
    ASSERT_CODE(R"(
        REPT FORWARD_COUNT
            NOP
        ENDR
        FORWARD_COUNT EQU 2
    )", {0x00, 0x00});

    // 6. REPT disabled by options
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.directives.allow_repeat = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("REPT 2\nNOP\nENDR", config, "Invalid instruction or operands for mnemonic: REPT");

    // 7. Unterminated REPT
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("REPT 2\nNOP", "Unterminated REPT block (missing ENDR).");

    // 8. REPT with complex expression and forward reference
    ASSERT_CODE(R"(
        REPT COUNT_B - 1
            DB 0x11
        ENDR
        COUNT_A EQU 2
        COUNT_B EQU COUNT_A + 2
    )", {0x11, 0x11, 0x11});

    // 9. REPT with a block of multiple instructions
    ASSERT_CODE(R"(
        REPT 2
            LD A, 10
            ADD A, 5
            PUSH AF
        ENDR
    )", {
        0x3E, 10,   // LD A, 10
        0xC6, 5,    // ADD A, 5
        0xF5,       // PUSH AF
        0x3E, 10,   // LD A, 10
        0xC6, 5,    // ADD A, 5
        0xF5        // PUSH AF
    });
}

TEST_CASE(ConditionalCompilation_ForwardReference) {
    // Forward reference in IF (true)
    ASSERT_CODE(R"(
        IF FORWARD_VAL == 1
            LD A, 1
        ENDIF
        FORWARD_VAL EQU 1
    )", {0x3E, 0x01});

    // Forward reference in IF (false)
    ASSERT_CODE(R"(
        IF FORWARD_VAL == 1
            LD A, 1
        ENDIF
        FORWARD_VAL EQU 0
    )", {});

    // Forward reference in IF with ELSE
    ASSERT_CODE(R"(
        IF FORWARD_VAL > 10
            LD A, 1
        ELSE
            LD A, 2
        ENDIF
        FORWARD_VAL EQU 5
    )", {0x3E, 0x02});
}

TEST_CASE(MacroEndmNameValidation) {
    // 1. Simple matching names
    ASSERT_CODE(R"(
        MyMacro MACRO
            NOP
        MyMacro ENDM
        MyMacro
    )", {0x00});

    // 2. Mismatched names (Error)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        MyMacro MACRO
            NOP
        OtherName ENDM
    )", "ENDM name 'OtherName' does not match current macro 'MyMacro'.");
}

namespace {
std::string first_error_line(Z80::Assembler<Z80::StandardBus>& assembler, MockFileProvider& files, const std::string& code) {
    files.add_source("main.asm", code);
    files.add_source("open_macro.asm", "X MACRO\n NOP\n");
    files.add_source("open_comment.asm", "NOP /* open\n");
    try {
        assembler.compile("main.asm", 0x8000);
    } catch (const std::runtime_error& e) {
        const std::string message = e.what();
        return message.substr(0, message.find('\n'));
    } catch (const std::exception& e) {
        return std::string("not a runtime_error: ") + e.what();
    }
    return "no error";
}

void ASSERT_UNTERMINATED_BLOCK_ERROR(const std::string& code, const std::string& expected) {
    const std::vector<std::string> earlier_programs = {
        "",
        "L1: NOP\nM MACRO\n    REPT 2\n    DB 1\n    ENDR\n    ENDM\n    M\n",
        "L1: NOP\nM MACRO\n    REPT 2\n    DB 1/0\n    ENDR\n    ENDM\n    M\n",
    };
    for (const auto& earlier : earlier_programs) {
        Z80::StandardBus bus;
        MockFileProvider files;
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &files);
        if (!earlier.empty())
            first_error_line(assembler, files, earlier);
        const std::string error = first_error_line(assembler, files, code);
        CHECK_TEST(error == expected, "Unterminated block:\n" + code + "\n---\nafter:\n" + earlier + "\n---\nexpected: " + expected + "\ngot: " + error);
    }
}
}

TEST_CASE(UnterminatedBlockReportsRuntimeErrorWithLine) {
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n NOP", "main.asm:2: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("NOP\nM MACRO\n NOP\n", "main.asm:3: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO ; open\n NOP ; body", "main.asm:2: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n REPT 2\n", "main.asm:2: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("IF 1\nM MACRO\n NOP", "main.asm:3: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("IF 0\nM MACRO\n NOP\n", "main.asm:3: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("REPT 2\nM MACRO\n NOP", "main.asm:3: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n NOP\nENDM\nN MACRO\n M", "main.asm:5: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n NOP\nENDM\n M\nM MACRO\n", "main.asm:5: error: Unterminated macro definition at end of file.");
    ASSERT_UNTERMINATED_BLOCK_ERROR("INCLUDE \"open_macro.asm\"\nNOP", "open_macro.asm:2: error: Unterminated macro definition at end of file.");

    ASSERT_UNTERMINATED_BLOCK_ERROR("REPT 2\nNOP", "main.asm:2: error: Unterminated REPT block (missing ENDR).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("REPT 0\nNOP", "main.asm:2: error: Unterminated REPT block (missing ENDR).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("REPT 2\nEXITR\nNOP", "main.asm:3: error: Unterminated REPT block (missing ENDR).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("WHILE 1\nNOP", "main.asm:2: error: Unterminated WHILE block (missing ENDW).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("WHILE 0\nNOP", "main.asm:2: error: Unterminated WHILE block (missing ENDW).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("WHILE 1\nEXITW\nNOP", "main.asm:3: error: Unterminated WHILE block (missing ENDW).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("IF 1\nNOP", "main.asm:2: error: Unterminated conditional compilation block (missing ENDIF).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("IF 0\nNOP", "main.asm:2: error: Unterminated conditional compilation block (missing ENDIF).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n IF 1\n ENDM\n M", "main.asm:4: error: Unterminated conditional compilation block (missing ENDIF).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n REPT 2\n ENDM\n M", "main.asm:4: error: Unterminated REPT block (missing ENDR).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("M MACRO\n WHILE 0\n ENDM\n M", "main.asm:4: error: Unterminated WHILE block (missing ENDW).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("P PROC\nNOP", "main.asm:2: error: Unterminated PROC block (missing ENDP).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("S STRUCT\n x BYTE", "main.asm:2: error: Unterminated STRUCT block (missing ENDS).");
    ASSERT_UNTERMINATED_BLOCK_ERROR("NOP /* open", "main.asm:1: error: Unterminated block comment");
    ASSERT_UNTERMINATED_BLOCK_ERROR("INCLUDE \"open_comment.asm\"\nNOP", "open_comment.asm:1: error: Unterminated block comment");
}

TEST_CASE(MacroEndmWithExtraParams) {
    // ENDM with extra parameters should be recognized as the end of the macro
    // but report an error due to invalid syntax.
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        MyMacro MACRO
            NOP
        ENDM extra ; This should trigger an error
        MyMacro
    )", "Unexpected text following ENDM directive.");
}

TEST_CASE(SimpleMacroNoParams) {
    ASSERT_CODE(R"(
        CLEAR_A MACRO
            XOR A
        ENDM

        CLEAR_A
    )", {0xAF}); // XOR A
}

TEST_CASE(MacroWithOneNamedParam) {
    ASSERT_CODE(R"(
        LOAD_A MACRO val
            LD A, {val}
        ENDM

        LOAD_A 42
    )", {0x3E, 42}); // LD A, 42
}

TEST_CASE(MacroMissingPositionalParameterExpandsEmpty) {
    ASSERT_CODE(R"(
        LOAD_REGS MACRO a, b, c
            LD A, \1
            DB "x\2"
            DB 7\3
        ENDM
        LOAD_REGS 5
    )", {0x3E, 0x05, 'x', 0x07});
}

TEST_CASE(MacroWithMixedParamTypes) {
    ASSERT_CODE(R"(
        COMPLEX_LD MACRO dest, src
            LD {dest}, {src}
        ENDM

        COMPLEX_LD B, A
        COMPLEX_LD C, 123
        COMPLEX_LD A, (label)
    label:
        NOP
    )", {
        0x47,             // LD B, A
        0x0E, 123,        // LD C, 123
        0x3A, 0x06, 0x00, // LD A, (label) where label address is 0x0006
        0x00              // NOP at 0x0006
    });
}

TEST_CASE(MacroWithReptDirective) {
    ASSERT_CODE(R"(
        FILL_NOPS MACRO count
            REPT {count}
                NOP
            ENDR
        ENDM

        FILL_NOPS 4
    )", {0x00, 0x00, 0x00, 0x00}); // 4 x NOP
}

TEST_CASE(NestedMacros) {
    ASSERT_CODE(R"(
        INNER MACRO val
            ADD A, {val}
        ENDM

        OUTER MACRO
            LD A, 10
            INNER 5
        ENDM

        OUTER
    )", {
        0x3E, 10,   // LD A, 10
        0xC6, 5     // ADD A, 5
    });
}

TEST_CASE(MacroWithLocalLabels) {
    ASSERT_CODE(R"(
        DELAY MACRO
            LOCAL loop
            LD B, 255
        loop:
            DJNZ loop
        ENDM

        DELAY
        DELAY
    )", {
        0x06, 255,  // LD B, 255
        0x10, 0xFE, // DJNZ to the first unique label 'loop'
        0x06, 255,  // LD B, 255 (from second call)
        0x10, 0xFE  // DJNZ to the second unique label 'loop'
    });
}

TEST_CASE(MacroWithLocalLabelAndSpecialChars) {
    // This test ensures that a local label 'loop' is correctly replaced,
    // but a different label like 'loop@' or 'loop_' is NOT incorrectly replaced.
    ASSERT_CODE(R"(
        DELAY MACRO
            LOCAL loop, loop@
            LD B, 255
        loop:
            DJNZ loop
        loop@:
            NOP
        ENDM
        DELAY
        DELAY
    )", {0x06, 255, 0x10, 0xFE, 0x00, 0x06, 255, 0x10, 0xFE, 0x00});
}

TEST_CASE(MacroWithLocalLabelAndExtendedChars) {
    // Test ensuring that local labels are not replaced when they are substrings of labels with special chars like ? or @
    ASSERT_CODE(R"(
        TEST_MACRO MACRO
            LOCAL lbl
            lbl: NOP
            JP lbl?  ; Should NOT replace 'lbl' here
            JP lbl@  ; Should NOT replace 'lbl' here
        ENDM
        
        lbl?: NOP
        lbl@: NOP
        
        TEST_MACRO
    )", {
        0x00,             // lbl?: NOP
        0x00,             // lbl@: NOP
        0x00,             // Macro expansion: lbl: NOP
        0xC3, 0x00, 0x00, // JP lbl? (0x0000)
        0xC3, 0x01, 0x00  // JP lbl@ (0x0001)
    });
}

TEST_CASE(MacroWithMoreThanNineParams) {
    ASSERT_CODE(R"(
        BIG_MACRO MACRO
            DB \1, \2, \3, \4, \5, \6, \7, \8, \9, \10
        ENDM

        BIG_MACRO 1, 2, 3, 4, 5, 6, 7, 8, 9, 10
    )", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
}

TEST_CASE(MacroWithTenParamsAndMissingOnes) {
    ASSERT_CODE(R"(
        BIG_MACRO MACRO
            DB \1, \10, \2
        ENDM

        BIG_MACRO 100, 200, 300, 400, 500, 600, 700, 800, 900, 255
    )", {100, 255, 200});
}

TEST_CASE(MacroWithMoreThanTenParamsFailsGracefully) {
    // This test now verifies that parameters beyond 9 are handled correctly.
    ASSERT_CODE(R"(
        MYMACRO MACRO
            DB \11
        ENDM
        MYMACRO 1,2,3,4,5,6,7,8,9,10,55
    )", {55});
}

TEST_CASE(MacroWithMoreThanNineParamsAndMissing) {
    // This test verifies that if a parameter like \10 is used but not provided,
    // it is correctly replaced with an empty string.
    ASSERT_CODE(R"(
        BIG_MACRO MACRO
            DB \1, \2\10
        ENDM

        BIG_MACRO 1, 2
    )", {1, 2}); // Expects DB 1, 2 (since \10 is replaced by nothing)
}

TEST_CASE(MacroWithBracedParams) {
    // Test 1: Basic braced parameter to solve ambiguity
    ASSERT_CODE(R"(
        ADD_SUFFIX MACRO value
            DB \{1}0
        ENDM

        ADD_SUFFIX 5
    )", {0x32}); // DB 5, '0'

    // Test 2: Multi-digit braced parameter
    ASSERT_CODE(R"(
        TENTH_PARAM MACRO
            DB \{10}
        ENDM

        TENTH_PARAM 1,2,3,4,5,6,7,8,9,99
    )", {99});

    // Test 3: Mix of braced and non-braced parameters
    ASSERT_CODE(R"(
        MIXED_MACRO MACRO
            DB \1, \{2}, \3
        ENDM

        MIXED_MACRO 10, 20, 30
    )", {10, 20, 30});

    // Test 4: Braced parameter next to another number, which would be ambiguous otherwise
    ASSERT_CODE(R"(
        AMBIGUOUS MACRO
            DW \{1}1
        ENDM

        AMBIGUOUS 0x12
    )", {0x21, 0x01});

    // Test 5: Unmatched opening brace should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        BAD_MACRO MACRO
            DB {
        ENDM
        BAD_MACRO 1
    )", "Invalid expression syntax");

    // Test 6: Braced parameter with no number inside (should not be substituted)
    ASSERT_CODE(R"(
        EMPTY_BRACE MACRO
            DB "\{}"
        ENDM
        EMPTY_BRACE
    )", {0x5C, 0x7B, 0x7D}); // DB "\{}"
}

TEST_CASE(MacroSpecialParamZero) {
    // Test \0 to get argument count
    ASSERT_CODE(R"(
        ARG_COUNT MACRO
            DB \0
        ENDM
        ARG_COUNT 1, "hello", (1+2)
    )", {3}); // 3 arguments provided
}

TEST_CASE(MacroShift) {
    ASSERT_CODE(R"(
        ORG 0x8000
        TEST_SHIFT MACRO v1, v2, v3
            ; 1. START: Write \1 and \2 (State: 1, 2)
            DEFB \1
            DEFB \2
            ; --- Execute SHIFT ---
            SHIFT
            ; 2. AFTER 1st SHIFT: Write new \1 (should be 2)
            DEFB \1
            ; --- Execute SHIFT ---
            SHIFT
            ; 3. AFTER 2nd SHIFT: Write new \1 (should be 3)
            DEFB \1
        ENDM
        TEST_SHIFT 1, 2, 3
    )", {1, 2, 2, 3});
}

TEST_CASE(MacroVariadicReptShift) {
    ASSERT_CODE(R"(
        ; Definition of a macro that writes all provided bytes
        WRITE_BYTES MACRO
            ; \0 is the number of arguments. 
            ; If called with 3 arguments, the loop runs 3 times.
            REPT \0
                DB \1   ; Write CURRENT first argument
                SHIFT   ; Shift queue: \2 becomes \1, \3 becomes \2 etc.
            ENDR
        ENDM

        ; Call with 4 different values
        WRITE_BYTES 0x10, 0x20, 0x30, 0x40
    )", {0x10, 0x20, 0x30, 0x40});
}

TEST_CASE(MacroIfNotBlank_OptionalParam) {
    ASSERT_CODE(R"(
        ; Macro: If \1 is provided, load it into A.
        ; If not, clear A (XOR A).
        LOAD_OPT MACRO val
            IFNB \1       ; Is \1 not empty?
                LD A, \1
            ELSE          ; Is empty
                XOR A
            ENDIF
        ENDM

        LOAD_OPT 0x55     ; Case 1: Argument provided
        LOAD_OPT          ; Case 2: No argument
    )", {
        0x3E, 0x55,       // LD A, 0x55
        0xAF              // XOR A
    });
}

TEST_CASE(MacroIfIdentical_Optimization) {
    ASSERT_CODE(R"(
        ; Macro: If value is exactly "0", use XOR.
        ; Otherwise use LD.
        SMART_LD MACRO val
            ; We use <> brackets to safely compare strings
            IFIDN <\1>, <0>
                XOR A
            ELSE
                LD A, \1
            ENDIF
        ENDM

        SMART_LD 0        ; Should be optimized
        SMART_LD 1        ; Should be standard
        SMART_LD 00       ; "00" is not the same as "0" textually!
    )", {
        0xAF,             // XOR A
        0x3E, 0x01,       // LD A, 1
        0x3E, 0x00        // LD A, 0 (bo "00" != "0")
    });
}

TEST_CASE(MacroIfIdentical_RegisterSelect) {
    ASSERT_CODE(R"(
        ; Macro generates PUSH for a specific register
        MY_PUSH MACRO reg
            IFIDN <\1>, <HL>
                PUSH HL
            ELSE
                IFIDN <\1>, <BC>
                    PUSH BC
                ELSE
                    NOP ; Unknown or lowercase
                ENDIF
            ENDIF
        ENDM

        MY_PUSH HL        ; Matches
        MY_PUSH BC        ; Matches
        MY_PUSH hl        ; Does not match (lowercase)
        MY_PUSH AF        ; Does not match
    )", {
        0xE5,             // PUSH HL
        0xC5,             // PUSH BC
        0x00,             // NOP (bo "hl" != "HL")
        0x00              // NOP
    });
}

TEST_CASE(MacroIfIdentical_Empty) {
    ASSERT_CODE(R"(
        CHECK_EMPTY MACRO val
            IFIDN <\1>, <>  ; Is \1 empty?
                DB 0xFF
            ELSE
                DB 0x00
            ENDIF
        ENDM

        CHECK_EMPTY       ; Empty
        CHECK_EMPTY 5     ; Not empty
    )", {
        0xFF,
        0x00
    });
}

TEST_CASE(ReptDirectiveWithIterationCounter) {
    // Test 1: Simple iteration counter
    ASSERT_CODE(R"(
        REPT 3
            DB \@
        ENDR
    )", {1, 2, 3});

    // Test 2: Iteration counter in an expression
    ASSERT_CODE(R"(
        REPT 4
            DB \@ * 2
        ENDR
    )", {2, 4, 6, 8});

    // Test 3: Iteration counter with other instructions
    ASSERT_CODE(R"(
        REPT 2
            LD A, \@
            PUSH AF
        ENDR
    )", {
        0x3E, 1, // LD A, 1
        0xF5,    // PUSH AF
        0x3E, 2, // LD A, 2
        0xF5     // PUSH AF
    });

    // Test 4: Nested REPT with iteration counters.
    // The inner loop's counter should be independent and reset for each outer loop iteration.
    ASSERT_CODE(R"(
        REPT 2 ; Outer loop: \@ will be 1, then 2
            DB \@ * 10 ; 10, 20
            REPT 3 ; Inner loop: \@ will be 1, 2, 3
                DB \@
            ENDR
        ENDR
    )", {
        10, 1, 2, 3, // Outer loop 1
        20, 1, 2, 3  // Outer loop 2
    });
}

TEST_CASE(ReptDirectiveComplexReplacement) {
    // Test replacement in expressions (parentheses) and strings
    ASSERT_CODE(R"(
        REPT 2
            DB (\@ + 1)
            DB "Iter: \@"
        ENDR
    )", {2, 'I', 't', 'e', 'r', ':', ' ', '1', 3, 'I', 't', 'e', 'r', ':', ' ', '2'});
}

TEST_CASE(WhileAndReptDirectives) {
    // Test 1: REPT inside a WHILE loop
    // The WHILE loop should execute 3 times, and in each iteration,
    // the REPT loop should generate a decreasing number of bytes.
    ASSERT_CODE(R"(
        COUNTER SET 3
        WHILE COUNTER > 0
            REPT COUNTER
                DB \@  ; The REPT iteration counter (1, 2, ...)
            ENDR
            DB 0xFF ; Separator
            COUNTER SET COUNTER - 1
        ENDW
    )", {0x01, 0x02, 0x03, 0xFF, 0x01, 0x02, 0xFF, 0x01, 0xFF});

    // Test 2: WHILE inside a REPT loop
    // The REPT loop executes 3 times. In each iteration, the WHILE loop
    // generates bytes from the current REPT iteration number down to 1.
    ASSERT_CODE(R"(
        REPT 3
            COUNTER SET \@ ; Set counter to REPT iteration (1, 2, 3)
            WHILE COUNTER > 0
                DB COUNTER
                COUNTER SET COUNTER - 1
            ENDW
            DB 0xFF ; Separator
        ENDR
    )", {0x01, 0xFF, 0x02, 0x01, 0xFF, 0x03, 0x02, 0x01, 0xFF});
}

TEST_CASE(MacroMissingNamedParameterExpandsEmpty) {
    ASSERT_CODE(R"(
        b EQU 7
        M MACRO a, b
            IFNB {b}
                DB 0xEE
            ELSE
                DB 0x11
            ENDIF
            DB "x{b}"
        ENDM
        M 5
    )", {0x11, 'x'});

    Z80::StandardBus bus;
    bus.poke(0x1234, 0xAB);
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", R"(
        addr EQU 0x1234
        M MACRO a
            DB {addr}
        ENDM
        M 5
    )");
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    bool success = true;
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::runtime_error&) {
        success = false;
    }
    CHECK_TEST(success, "brace expression naming a non-parameter compiles");
    auto blocks = assembler.get_blocks();
    CHECK_TEST(!blocks.empty() && blocks[0].size == 1 && bus.peek(blocks[0].start_address) == 0xAB, "brace expression naming a non-parameter reads memory");
}

TEST_CASE(MacroParameterWithoutBracesRejectedEvenWithSymbol) {
    std::string code = R"(
        val EQU 99
        M MACRO val
            DB val
        ENDM
        M 5
    )";
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    try {
        assembler.compile("main.asm");
        std::cerr << "Failing code:\n---\n" << code << "\n---\n";
        std::cerr << "Assertion failed: Compilation succeeded but should fail on bare macro parameter.\n";
        tests_failed++;
    } catch (const std::runtime_error& e) {
        std::string msg = e.what();
        if (msg.find("Undefined symbol 'val'") != std::string::npos &&
            msg.find("matches a macro parameter name") != std::string::npos &&
            msg.find("Did you forget braces?") != std::string::npos &&
            msg.find("Use '{val}'") != std::string::npos)
            tests_passed++;
        else {
            std::cerr << "Failing code:\n---\n" << code << "\n---\n";
            std::cerr << "Assertion failed: Wrong error message. Got: " << msg << "\n";
            tests_failed++;
        }
    }
}

TEST_CASE(MacroParameterWithoutBracesAllowedCases) {
    ASSERT_CODE(R"(
        x EQU 5
        M MACRO x
            DB {x}
        ENDM
        M x
    )", {0x05});

    ASSERT_CODE(R"(
        M MACRO a, val
            LD A, {a}
            DB "val"
            DB 'a'
            ; val and a in a comment
        ENDM
        M 7, 9
    )", {0x3E, 0x07, 'v', 'a', 'l', 'a'});

    ASSERT_CODE(R"(
        valid EQU 1
        M MACRO val
            DB valid
        ENDM
        M 5
    )", {0x01});
}

TEST_CASE(MacroLocalLabelPreservesTexts) {
    ASSERT_CODE(R"(
        DELAY MACRO
            LOCAL loop
            DB "loop", 'loop'
        loop:
            DJNZ loop
        ENDM
        DELAY
    )", {'l', 'o', 'o', 'p', 'l', 'o', 'o', 'p', 0x10, 0xFE});
}

TEST_CASE(MacroNestingDepthLimit) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.max_macro_depth = 4;
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "M MACRO\nM\nENDM\nM\n");
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
    try {
        assembler.compile("main.asm");
        std::cerr << "Assertion failed: Recursive macro compilation succeeded.\n";
        tests_failed++;
    } catch (const std::runtime_error& e) {
        std::string msg = e.what();
        if (msg.find("depth") != std::string::npos && msg.find("'M'") != std::string::npos)
            tests_passed++;
        else {
            std::cerr << "Assertion failed: Wrong recursion error message. Got: " << msg << "\n";
            tests_failed++;
        }
    }

    config.compilation.max_macro_depth = 2;
    Z80::StandardBus bus_in_limit;
    file_provider.add_source("main.asm", "INNER MACRO\nDB 1\nENDM\nOUTER MACRO\nINNER\nENDM\nOUTER\n");
    Z80::Assembler<Z80::StandardBus> assembler_in_limit(&bus_in_limit, &file_provider, config);
    bool success = true;
    try {
        assembler_in_limit.compile("main.asm");
    } catch (const std::runtime_error&) {
        success = false;
    }
    CHECK_TEST(success, "macro nesting within the configured limit compiles");
}

TEST_CASE(MacroParameterReservedWordCaseInsensitive) {
    ASSERT_CODE(R"(
        M MACRO a
            ld a,{a}
        ENDM
        M 5
    )", {0x3E, 0x05});
}

TEST_CASE(MacroNestingDepthBoundary) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.max_macro_depth = 2;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "INNER MACRO\nDB 1\nENDM\nOUTER MACRO\nINNER\nENDM\nOUTER\n");
    Z80::StandardBus bus_in_limit;
    Z80::Assembler<Z80::StandardBus> assembler_in_limit(&bus_in_limit, &file_provider, config);
    bool success = true;
    try {
        assembler_in_limit.compile("main.asm");
    } catch (const std::runtime_error&) {
        success = false;
    }
    CHECK_TEST(success, "macro nesting at the configured limit compiles");

    file_provider.add_source("main.asm", "INNER MACRO\nDB 1\nENDM\nMIDDLE MACRO\nINNER\nENDM\nOUTER MACRO\nMIDDLE\nENDM\nOUTER\n");
    Z80::StandardBus bus_above_limit;
    Z80::Assembler<Z80::StandardBus> assembler_above_limit(&bus_above_limit, &file_provider, config);
    bool failed = false;
    std::string message;
    try {
        assembler_above_limit.compile("main.asm");
    } catch (const std::runtime_error& e) {
        failed = true;
        message = e.what();
    }
    CHECK_TEST(failed && message.find("depth") != std::string::npos && message.find("'INNER'") != std::string::npos,
               "macro nesting one level above the configured limit fails with the macro name");
}

TEST_CASE(ComplexNestedStructures_Block1) {
    std::string code = R"(
        ORG 0x0000
        
        REPT 3
            j SET 0
            WHILE 1
                j SET j + 1
                DB j
                IF j == 2
                    EXITW
                ENDIF
                DB 0xEE
            ENDW
            
            IF \@ == 2
                BREAK
            ENDIF
            DB 0xFF ; Marker for end of REPT body
        ENDR
        
        DB 0xAA ; Separator
    )";

    std::vector<uint8_t> expected = {
        1, 0xEE, 2, 0xFF, // Iter 1
        1, 0xEE, 2,       // Iter 2 (BREAK before 0xFF)
        0xAA
    };

    ASSERT_CODE(code, expected);
}

TEST_CASE(ComplexNestedStructures_Block2) {
    std::string code = R"(
        ORG 0x0000
        
        k SET 0
        WHILE 1
            k SET k + 1
            DB k
            
            REPT 4
                DB 0x55
                IF \@ == 2
                    EXITR
                ENDIF
                DB 0x66
            ENDR
            
            IF k == 2
                BREAK
            ENDIF
        ENDW
        
        DB 0xBB ; Separator
    )";

    std::vector<uint8_t> expected = {
        1, 0x55, 0x66, 0x55, // k=1
        2, 0x55, 0x66, 0x55, // k=2
        0xBB
    };

    ASSERT_CODE(code, expected);
}

TEST_CASE(ComplexNestedStructures_Block3) {
    std::string code = R"(
        ORG 0x0000

        COMPLEX_MACRO MACRO count
            LOCAL x
            x SET 0
            WHILE x < {count}
                x SET x + 1
                IF x == 2
                    ; Skip 2
                    x SET x + 1
                ENDIF
                DB x
            ENDW
        ENDM
        
        COMPLEX_MACRO 4
    )";

    std::vector<uint8_t> expected = {
        1, 3, 4
    };

    ASSERT_CODE(code, expected);
}

TEST_CASE(ExitR_Inside_While) {
    std::string code = R"(
        REPT 1
            WHILE 1
                EXITR ; Should exit REPT, popping WHILE context
            ENDW
        ENDR
        DB 0xAA
    )";
    ASSERT_CODE(code, {0xAA});
}

TEST_CASE(ExitW_Inside_Rept) {
    std::string code = R"(
        count SET 0
        WHILE 1
            REPT 1
                EXITW ; Should exit WHILE, popping REPT context
            ENDR
            count SET count + 1
            IF count > 1
                BREAK
            ENDIF
        ENDW
        DB 0xBB
    )";
    ASSERT_CODE(code, {0xBB});
}

TEST_CASE(ExitW_Outside_While) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("EXITW", "EXITW directive used outside of a WHILE block.");
}

TEST_CASE(ExitM_Directive) {
    std::string code = R"(
TEST_MACRO MACRO val
            IF {val} == 0
                EXITM
            ENDIF
            DB 0xFF
        ENDM
        TEST_MACRO 0
        TEST_MACRO 1
    )";
    ASSERT_CODE(code, {0xFF});
}

TEST_CASE(ExitM_Outside_Macro) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("EXITM", "EXITM directive used outside of a macro.");
}

TEST_CASE(MacroParamHint) {
    std::string code = R"(
        CHECK_VAL MACRO val
            IF val == 0
                NOP
            ENDIF
        ENDM
        CHECK_VAL 0
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);

    try {
        assembler.compile("main.asm");
        std::cerr << "Failing code:\n---\n" << code << "\n---\n";
        std::cerr << "Assertion failed: Compilation succeeded but should have failed with hint.\n";
        tests_failed++;
    } catch (const std::runtime_error& e) {
        std::string msg = e.what();
        if (msg.find("Undefined symbol") != std::string::npos &&
            msg.find("matches a macro parameter name") != std::string::npos &&
            msg.find("Did you forget braces?") != std::string::npos) {
            tests_passed++;
        } else {
            std::cerr << "Failing code:\n---\n" << code << "\n---\n";
            std::cerr << "Assertion failed: Wrong error message. Got: " << msg << "\n";
            tests_failed++;
        }
    }
}

TEST_CASE(ReptInvalidExpr) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("REPT 1+", "Invalid expression syntax for binary operator.");
}

TEST_CASE(WhileInvalidExpr) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("WHILE 1+", "Invalid expression syntax for binary operator.");
}
TEST_CASE(MacroEndmAliasMend) {
    ASSERT_CODE("M MACRO\nNOP\nMEND\nM", {0x00});
}

TEST_CASE(IfidnOptionalAngleBrackets) {
    ASSERT_CODE("IFIDN <A>, A\nDB 1\nELSE\nDB 2\nENDIF", {0x01});
    ASSERT_CODE("IFIDN A, <A>\nDB 1\nELSE\nDB 2\nENDIF", {0x01});
}

TEST_CASE(WhileIterationLimitBoundary) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.max_while_iterations = 5;
    ASSERT_CODE_WITH_OPTS("CNT SET 0\nWHILE CNT < 4\nCNT SET CNT + 1\nDB CNT\nENDW", {0x01, 0x02, 0x03, 0x04}, config);
}

TEST_CASE(MacroErrorIncludesContext) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\nDB invalid\nENDM\nM", "(in macro 'M')");
}

TEST_CASE(ReptErrorIncludesContext) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("REPT 2\nDB invalid\nENDR", "(in REPT block, iteration 1)");
}


TEST_CASE(MacroIncludeDirectiveError) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("M MACRO\nNOP\nINCLUDE \"part.asm\"\nENDM\nM", "INCLUDE directive is not allowed inside a macro body.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DEFINE INCX INCLUDE\nM MACRO\nINCX \"part.asm\"\nENDM\nM", "INCLUDE directive is not allowed inside a macro body.");
}

TEST_CASE(MacroDefinitionRespectsConditionalBranch) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 0\nM MACRO\nDB 0x11\nENDM\nENDIF\nM\nDB 0x22", "Macro 'M' has no active definition.");
    ASSERT_CODE("IF 1\nM MACRO\nDB 0x11\nENDM\nENDIF\nM\nDB 0x22", {0x11, 0x22});
    ASSERT_CODE("IF 0\nDB 0x11\nELSE\nM MACRO\nDB 0x22\nENDM\nENDIF\nM", {0x22});
    ASSERT_CODE("IF 0\nM MACRO\nDB 0x11\nENDM\nENDIF\nDB 0x22", {0x22});
    ASSERT_CODE("IF 0\nM MACRO\nINCLUDE \"part.asm\"\nENDM\nENDIF\nDB 0x22", {0x22});
}

TEST_CASE(MacroDefinitionsInConditionalBranches) {
    auto early_debug = [](int value) {
        return "DEBUG EQU " + std::to_string(value) + R"(
    ORG 0x8000
    IF DEBUG
LOG MACRO
    DB 0xAA
    ENDM
    ELSE
LOG MACRO
    DB 0xBB
    ENDM
    ENDIF
    LOG)";
    };
    ASSERT_CODE(early_debug(1), {0xAA});
    ASSERT_CODE(early_debug(0), {0xBB});

    auto late_debug = [](int value) {
        return std::string(R"(ORG 0x8000
    IF DEBUG
LOG MACRO
    DB 0xAA
    ENDM
    ELSE
LOG MACRO
    DB 0xBB
    ENDM
    ENDIF
    LOG
DEBUG EQU )") + std::to_string(value);
    };
    ASSERT_CODE(late_debug(1), {0xAA});
    ASSERT_CODE(late_debug(0), {0xBB});
}

TEST_CASE(MacroDefinitionsFollowSourceOrder) {
    ASSERT_CODE(R"(M MACRO
    DB 0x01
    ENDM
    M
    M MACRO
    DB 0x02
    ENDM
    M)", {0x01, 0x02});
}

TEST_CASE(MacroCallBeforeSingleDefinition) {
    ASSERT_CODE(R"(M
    M MACRO
    DB 0x05
    ENDM)", {0x05});
    ASSERT_CODE(R"(M
    IF 0
    DB 0x11
    ELSE
    M MACRO
    DB 0x07
    ENDM
    ENDIF)", {0x07});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(M
    IF 0
    M MACRO
    DB 0x11
    ENDM
    ENDIF)", "Macro 'M' is defined only in an inactive conditional branch.");
}

TEST_CASE(MacroCallErrorsForInactiveAndMultipleDefinitions) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(M
    IF 1
    M MACRO
    DB 0x01
    ENDM
    ELSE
    M MACRO
    DB 0x02
    ENDM
    ENDIF)", "Macro 'M' called before its first active definition.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(IF 0
    M MACRO
    DB 0x01
    ENDM
    ENDIF
    M
    M MACRO
    DB 0x02
    ENDM)", "Macro 'M' called before its first active definition.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(IF 0
    M MACRO
    DB 0x01
    ENDM
    ENDIF
    IF 0
    M MACRO
    DB 0x02
    ENDM
    ENDIF
    M)", "Macro 'M' has no active definition.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(    IF 0
M MACRO
    DB 0x11
ENDM
    ENDIF
    M
    DB 0x22)", "Macro 'M' has no active definition.");
}

TEST_CASE(MacroDefinitionsResolvedAcrossPhases) {
    ASSERT_CODE(R"(    ORG 0x8000
    M
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
DEBUG EQU 1)", {0x07});
    ASSERT_CODE(R"(    ORG 0x8000
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
    M
DEBUG EQU 1)", {0x07});
    ASSERT_CODE(R"(    ORG 0x8000
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
    IF DEBUG == 2
M MACRO
    DB 9
    ENDM
    ENDIF
    M
DEBUG EQU 1)", {0x07});
    ASSERT_CODE(R"(    ORG 0x8000
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
    M
    IF DEBUG == 2
M MACRO
    DB 9
    ENDM
    ENDIF
DEBUG EQU 1)", {0x07});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(    ORG 0x8000
    M
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
DEBUG EQU 0)", "Macro 'M' is defined only in an inactive conditional branch.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(    ORG 0x8000
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
    M
DEBUG EQU 0)", "Macro 'M' has no active definition.");
    ASSERT_CODE(R"(    ORG 0x8000
    M
    IF DEBUG
M MACRO
    DB 7
    ENDM
    ENDIF
AFTER:
    DW AFTER
DEBUG EQU 1)", {0x07, 0x01, 0x80});
}

TEST_CASE(MacroWithoutActiveDefinitionSkipsBodyInSymbolsPhase) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(IF 0
M MACRO
    ERROR "body must not run"
ENDM
ENDIF
M)", "Macro 'M' has no active definition.");
}
