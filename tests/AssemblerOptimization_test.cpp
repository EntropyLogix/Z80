// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

TEST_CASE(OptimizationFlags) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    
    // Default: Disabled (LD A, 0 -> 3E 00) - Optimizations require directive activation
    ASSERT_CODE_WITH_OPTS("LD A, 0", {0x3E, 0x00}, config);

    // Enabled via directive
    ASSERT_CODE_WITH_OPTS("LD A, 0", {0x3E, 0x00}, config);
    
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_XOR\nLD A, 0", {0xAF}, config);
    
    // Disabled via directive
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_XOR\nOPTIMIZE -OPS_XOR\nLD A, 0", {0x3E, 0x00}, config);

    // Disabled globally
    config.compilation.enable_optimization = false;
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_XOR\nLD A, 0", {0x3E, 0x00}, config);
}

TEST_CASE(JpToJrOptimization) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    
    std::string prefix = "OPTIMIZE +BRANCH_SHORT\n";

    // JP nn -> JR e (Forward, within range)
    ASSERT_CODE_WITH_OPTS(prefix + "JP target\nNOP\ntarget: NOP", {0x18, 0x01, 0x00, 0x00}, config);
    
    // JP nn -> JR e (Backward, within range)
    ASSERT_CODE_WITH_OPTS(prefix + "target: NOP\nJP target", {0x00, 0x18, 0xFD}, config);
    
    // JP cc, nn -> JR cc, e
    ASSERT_CODE_WITH_OPTS(prefix + "JP Z, target\nNOP\ntarget: NOP", {0x28, 0x01, 0x00, 0x00}, config);
    
    // JP cc, nn -> JP cc, nn (Condition not supported by JR, e.g. PO)
    ASSERT_CODE_WITH_OPTS(prefix + "JP PO, target\nNOP\ntarget: NOP", {0xE2, 0x04, 0x00, 0x00, 0x00}, config);
    
    // Out of range (Forward) -> Remains JP
    std::string code_far = prefix + "JP target\nDS 130\ntarget: NOP";
    std::vector<uint8_t> expected_far = {0xC3, 0x85, 0x00}; // JP 0x0085 (3 + 130 = 133 = 0x85)
    expected_far.insert(expected_far.end(), 130, 0);
    expected_far.push_back(0x00);
    ASSERT_CODE_WITH_OPTS(code_far, expected_far, config);
}

TEST_CASE(PeepholeOptimizations) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    
    // XOR A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_XOR\nLD A, 0", {0xAF}, config);
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_XOR\nLD A, 1", {0x3E, 0x01}, config); // Not 0
    
    // INC/DEC
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nADD A, 1", {0x3C}, config); // INC A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nSUB 1", {0x3D}, config);    // DEC A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nADD A, 2", {0xC6, 0x02}, config); // Not 1
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nADD A, 255", {0x3D}, config); // DEC A (A + 255 == A - 1)
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nADD A, -1", {0x3D}, config);  // DEC A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nSUB 255", {0x3C}, config);    // INC A (A - 255 == A + 1)
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_INC\nSUB -1", {0x3C}, config);     // INC A
    
    // OR A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_OR\nCP 0", {0xB7}, config); // OR A
    ASSERT_CODE_WITH_OPTS("OPTIMIZE +OPS_OR\nCP 1", {0xFE, 0x01}, config); // Not 0
}

TEST_CASE(RedundantLoadsOptimization) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +DCE\n";
    
    // LD A, A -> Removed (0 bytes)
    ASSERT_CODE_WITH_OPTS(prefix + "LD A, A", {}, config);
    
    // LD B, B -> Removed
    ASSERT_CODE_WITH_OPTS(prefix + "LD B, B", {}, config);
    
    // LD A, B -> Kept
    ASSERT_CODE_WITH_OPTS(prefix + "LD A, B", {0x78}, config);
}

TEST_CASE(OptDirectiveScopes) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    
    std::string code = R"(
        LD A, 0         ; 3E 00
        OPTIMIZE PUSH
        OPTIMIZE +OPS_XOR
        LD A, 0         ; AF
        OPTIMIZE PUSH
        OPTIMIZE +BRANCH_SHORT
        JP target       ; 18 00
    target:
        OPTIMIZE POP
        LD A, 0         ; AF (XOR_A still on)
        JP target       ; C3 05 00 (JR off)
        OPTIMIZE POP
        LD A, 0         ; 3E 00 (Back to default)
    )";
    
    std::vector<uint8_t> expected = {
        0x3E, 0x00, 0xAF, 0x18, 0x00, 0xAF, 0xC3, 0x05, 0x00, 0x3E, 0x00
    };
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(JumpChainOptimization) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD\n";

    // Basic chain: JP A -> JP B -> Target
    // Should optimize JP A to JP Target
    std::string code_basic = prefix + R"(
        JP LabelA       ; Should become JP Target
    LabelA:
        JP LabelB
    LabelB:
        JP Target
    Target:
        NOP
    )";
    // JP Target (0x0009) -> C3 09 00
    // LabelA (0x0003): JP LabelB (0x0006) -> C3 06 00
    // LabelB (0x0006): JP Target (0x0009) -> C3 09 00
    // Target (0x0009): NOP -> 00
    std::vector<uint8_t> expected_basic = {
        0xC3, 0x09, 0x00, 
        0xC3, 0x09, 0x00, 
        0xC3, 0x09, 0x00, 
        0x00
    };
    ASSERT_CODE_WITH_OPTS(code_basic, expected_basic, config);

    // Loop detection: JP A -> JP B -> JP A
    // Should not hang, should just point to next in chain or stop
    std::string code_loop = prefix + R"(
    LabelA:
        JP LabelB
    LabelB:
        JP LabelA
    )";
    // Should compile successfully
    ASSERT_CODE_WITH_OPTS(code_loop, {0xC3, 0x00, 0x00, 0xC3, 0x03, 0x00}, config);

    // Interaction with JR
    // JR A -> JP B -> Target
    // Should optimize JR A to JR Target (if in range)
    std::string code_jr = prefix + "OPTIMIZE +BRANCH_SHORT\n" + R"(
        JR LabelA       ; Should become JR Target (0x05) -> 0x05 - 2 = 0x03
    LabelA:
        JP Target
    Target:
        NOP
    )";
    // JR Target (0x05) -> 18 03
    // LabelA (0x02): JP Target (0x05) -> C3 05 00
    // Target (0x05): NOP -> 00
    std::vector<uint8_t> expected_jr = {
        0x18, 0x02, // JR LabelA (0x02) -> Optimized to Target (0x04). 0x04 - (0+2) = 2
        0x18, 0x00, // JP Target (0x05) -> JR Target (0x04). 0x04 - (0x02+2) = 0x00
        0x00
    };
    ASSERT_CODE_WITH_OPTS(code_jr, expected_jr, config);
}

TEST_CASE(JumpChainWithJr) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD +BRANCH_SHORT\n";

    // JP Start -> JP Target.
    // Start: JP Target -> JR Target.
    // If JR doesn't register target, JP Start might revert to JP Start (or JR Start) in later passes.
    std::string code = prefix + R"(
        JP Start
    Start:
        JP Target
        NOP
    Target:
        NOP
    )";
    
    std::vector<uint8_t> expected = {
        0x18, 0x03, // JR Target (0x0005). Offset = 0x05 - 0x02 = 3
        0x18, 0x01, // JR Target (0x0005). Offset = 0x05 - 0x04 = 1
        0x00,       // NOP
        0x00        // NOP
    };
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(JumpChainTrampoline) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD\n";

    // Scenario: JR jumps to a Trampoline, which JPs to a FarTarget.
    // FarTarget is out of JR range.
    // Optimization should NOT replace Trampoline with FarTarget for the JR instruction.
    
    std::string code = prefix + R"(
        JR Trampoline       ; Should keep jumping to Trampoline (offset 0)
    Trampoline:
        JP FarTarget
        DS 200              ; Make FarTarget far away
    FarTarget:
        NOP
    )";

    std::vector<uint8_t> expected = {
        0x18, 0x00,         // JR Trampoline (offset 0)
        0xC3, 0xCD, 0x00    // JP FarTarget (0x00CD = 2 + 3 + 200)
    };
    // Fill DS with zeros
    expected.insert(expected.end(), 200, 0);
    expected.push_back(0x00); // NOP at FarTarget

    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(JumpChainLoopWithJr) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD +BRANCH_SHORT\n";

    // Loop: LabelA -> LabelB -> LabelA
    // Both are JR instructions.
    // Optimization should resolve LabelA -> LabelA (self loop) and LabelB -> LabelB (self loop).
    std::string code = prefix + R"(
    LabelA:
        JR LabelB
    LabelB:
        JR LabelA
    )";
    
    // LabelA at 0x0000. LabelB at 0x0002.
    // Optimized:
    // LabelA: JR LabelA (offset -2 -> FE)
    // LabelB: JR LabelB (offset -2 -> FE)
    std::vector<uint8_t> expected = {
        0x18, 0xFE, // JR LabelA
        0x18, 0xFE  // JR LabelB
    };
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(JumpChainDjnz) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD\n";

    // DJNZ -> JP -> Target
    std::string code = prefix + R"(
        LD B, 10
    Loop:
        DJNZ Trampoline
        RET
    Trampoline:
        JP Target
    Target:
        XOR A
    )";
    
    std::vector<uint8_t> expected = {
        0x06, 0x0A,       // LD B, 10
        0x10, 0x04,       // DJNZ Target (0x0008). Offset = 08 - (02+2) = 4.
        0xC9,             // RET
        0xC3, 0x08, 0x00, // JP Target
        0xAF              // XOR A
    };
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(JumpChainThroughConditional) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +JUMP_THREAD +BRANCH_SHORT\n";

    // JP Start -> JR Z, Target
    // Should NOT optimize JP Start to JP Target (bypassing Z check)
    std::string code = prefix + R"(
        JP Start
    Start:
        JR Z, Target
    Target:
        NOP
    )";
    
    std::vector<uint8_t> expected = {
        0x18, 0x00, // JP Start -> JR Start (offset 0). Correctly jumps to Start.
        0x28, 0x00, // JR Z, Target (offset 0)
        0x00        // NOP
    };
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(OptimizationKeywords) {
    Z80::Assembler<Z80::StandardBus>::Config config;

    // OFF: Disables everything
    std::string code_off = R"(
        OPTIMIZE SIZE
        OPTIMIZE NONE
        LD A, 0         ; Not optimized (3E 00)
        JP target       ; Not optimized (C3...)
    target:
        NOP
    )";
    ASSERT_CODE_WITH_OPTS(code_off, {0x3E, 0x00, 0xC3, 0x05, 0x00, 0x00}, config);
    
    // OPS: Enables only opss (XOR A, INC/DEC, OR A)
    std::string code_peep = R"(
        OPTIMIZE NONE
        OPTIMIZE OPS
        LD A, 0         ; Optimized (AF)
        ADD A, 1        ; Optimized (3C)
        JP target       ; Not optimized (C3...)
    target:
        NOP
    )";
    ASSERT_CODE_WITH_OPTS(code_peep, {0xAF, 0x3C, 0xC3, 0x05, 0x00, 0x00}, config);
}

TEST_CASE(BranchLongOptimization) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +BRANCH_LONG\n";

    auto make_expected = [](uint8_t opcode, int padding) {
        std::vector<uint8_t> v = {opcode, (uint8_t)((3 + padding) & 0xFF), (uint8_t)((3 + padding) >> 8)};
        v.insert(v.end(), padding, 0);
        v.push_back(0x00);
        return v;
    };

    // JR nn -> JP nn (Out of range)
    std::string code_uncond = prefix + "JR target\nDS 128\ntarget: NOP";
    ASSERT_CODE_WITH_OPTS(code_uncond, make_expected(0xC3, 128), config);

    // JR cc, nn -> JP cc, nn (Out of range)
    ASSERT_CODE_WITH_OPTS(prefix + "JR Z, target\nDS 128\ntarget: NOP", make_expected(0xCA, 128), config); // JP Z
    ASSERT_CODE_WITH_OPTS(prefix + "JR NZ, target\nDS 128\ntarget: NOP", make_expected(0xC2, 128), config); // JP NZ
    ASSERT_CODE_WITH_OPTS(prefix + "JR C, target\nDS 128\ntarget: NOP", make_expected(0xDA, 128), config); // JP C
    ASSERT_CODE_WITH_OPTS(prefix + "JR NC, target\nDS 128\ntarget: NOP", make_expected(0xD2, 128), config); // JP NC

    // JR cc, nn -> JR cc, e (In range) - Should remain JR
    std::string code_in_range = prefix + "JR Z, target\nNOP\ntarget: NOP";
    // JR Z (28), offset 1.
    ASSERT_CODE_WITH_OPTS(code_in_range, {0x28, 0x01, 0x00, 0x00}, config);
}

TEST_CASE(PeepholeLogicAndSla) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +OPS_LOGIC +OPS_SLA\n";

    // AND 0 -> XOR A
    ASSERT_CODE_WITH_OPTS(prefix + "AND 0", {0xAF}, config);
    
    // OR 0 -> OR A
    ASSERT_CODE_WITH_OPTS(prefix + "OR 0", {0xB7}, config);
    
    // XOR 0 -> OR A
    ASSERT_CODE_WITH_OPTS(prefix + "XOR 0", {0xB7}, config);
    
    // SLA A -> ADD A, A
    ASSERT_CODE_WITH_OPTS(prefix + "SLA A", {0x87}, config);
}

TEST_CASE(BranchLongWithJumpThread) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +BRANCH_LONG +JUMP_THREAD\n";

    // Scenario 1: JR -> JP (far) -> Target
    // JR should become JP to Target because Target is far.
    std::string code = prefix + R"(
        JR Start        ; Should become JP Target (far)
    Start:
        JP Target
        DS 200
    Target:
        NOP
    )";
    
    // 0x0000: JP Target (0x00CE) -> C3 CE 00
    // 0x0003: Start: JP Target (0x00CE) -> C3 CE 00
    // 0x0006: DS 200
    // 0x00CE: Target: NOP
    
    std::vector<uint8_t> expected;
    expected.push_back(0xC3); expected.push_back(0xCE); expected.push_back(0x00);
    expected.push_back(0xC3); expected.push_back(0xCE); expected.push_back(0x00);
    expected.insert(expected.end(), 200, 0);
    expected.push_back(0x00);

    ASSERT_CODE_WITH_OPTS(code, expected, config);

    // Scenario 2: JR cc -> JP (far) -> Target
    std::string code_cond = prefix + R"(
        JR Z, Start     ; Should become JP Z, Target
    Start:
        JP Target
        DS 200
    Target:
        NOP
    )";
    
    // 0x0000: JP Z, Target (0x00CE) -> CA CE 00
    // 0x0003: Start: JP Target (0x00CE) -> C3 CE 00
    // 0x0006: DS 200
    // 0x00CE: Target: NOP
    
    std::vector<uint8_t> expected_cond;
    expected_cond.push_back(0xCA); expected_cond.push_back(0xCE); expected_cond.push_back(0x00);
    expected_cond.push_back(0xC3); expected_cond.push_back(0xCE); expected_cond.push_back(0x00);
    expected_cond.insert(expected_cond.end(), 200, 0);
    expected_cond.push_back(0x00);
    
    ASSERT_CODE_WITH_OPTS(code_cond, expected_cond, config);
}

TEST_CASE(BranchLongAndShortInteraction) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    std::string prefix = "OPTIMIZE +BRANCH_LONG +BRANCH_SHORT\n";

    // 1. JP NearTarget -> Should become JR (2 bytes) because of BRANCH_SHORT
    // 2. JR FarTarget  -> Should become JP (3 bytes) because of BRANCH_LONG (out of range)
    
    std::string code = prefix + R"(
        JP NearTarget   ; Optimized to JR (2 bytes)
        JR FarTarget    ; Expanded to JP (3 bytes)
    NearTarget:
        NOP
        DS 200
    FarTarget:
        NOP
    )";
    
    // 0x0000: JR NearTarget (0x0005). Offset = 0x0005 - 0x0002 = 3. (18 03)
    // 0x0002: JP FarTarget (0x00CE). (C3 CE 00)
    // 0x0005: NOP (00)
    // 0x0006: DS 200
    // 0x00CE: NOP (00)
    
    std::vector<uint8_t> expected = {0x18, 0x03, 0xC3, 0xCE, 0x00, 0x00};
    expected.insert(expected.end(), 200, 0);
    expected.push_back(0x00);
    
    ASSERT_CODE_WITH_OPTS(code, expected, config);
}

TEST_CASE(OptimizationStats) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_optimization = true;

    auto check_stats = [&](const std::string& code, int expected_bytes, int expected_cycles) {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", code);
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
        if (!assembler.compile("main.asm")) {
            std::cerr << "FAIL: Compilation failed for stats test code:\n" << code << "\n";
            tests_failed++;
            return;
        }
        auto stats = assembler.get_optimization_stats();
        if (stats.bytes_saved != expected_bytes || stats.cycles_saved != expected_cycles) {
            std::cerr << "FAIL: Stats mismatch for code:\n" << code << "\n";
            std::cerr << "      Expected bytes saved: " << expected_bytes << ", Got: " << stats.bytes_saved << "\n";
            std::cerr << "      Expected cycles saved: " << expected_cycles << ", Got: " << stats.cycles_saved << "\n";
            tests_failed++;
        } else {
            tests_passed++;
        }
    };

    // 1. LD A, 0 -> XOR A
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_XOR\nLD A, 0", 1, 3);

    // 2. ADD A, 1 -> INC A
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_INC\nADD A, 1", 1, 3);

    // 3. JP to JR (Short branch)
    // Saved: 1 byte, -2 cycles
    check_stats("OPTIMIZE +BRANCH_SHORT\nJP target\ntarget: NOP", 1, -2);

    // 4. CALL to RST (e.g. CALL 0)
    // CALL nn (3 bytes, 17 cycles) -> RST 0 (1 byte, 11 cycles)
    // Saved: 2 bytes, 6 cycles
    check_stats("OPTIMIZE +OPS_RST\nCALL 0", 2, 6);

    // 5. SLA A -> ADD A, A
    // SLA A (2 bytes, 8 cycles) -> ADD A, A (1 byte, 4 cycles)
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +OPS_SLA\nSLA A", 1, 4);

    // 6. Combined
    // LD A, 0 (XOR A) -> 1b, 3c
    // ADD A, 1 (INC A) -> 1b, 3c
    // Total: 2b, 6c
    check_stats("OPTIMIZE +OPS_XOR +OPS_INC\nLD A, 0\nADD A, 1", 2, 6);
    
    // 7. No optimization
    check_stats("OPTIMIZE NONE\nLD A, 0", 0, 0);
}

TEST_CASE(MoreOptimizationStats) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_optimization = true;

    auto check_stats = [&](const std::string& code, int expected_bytes, int expected_cycles) {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", code);
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
        if (!assembler.compile("main.asm")) {
            std::cerr << "FAIL: Compilation failed for stats test code:\n" << code << "\n";
            tests_failed++;
            return;
        }
        auto stats = assembler.get_optimization_stats();
        if (stats.bytes_saved != expected_bytes || stats.cycles_saved != expected_cycles) {
            std::cerr << "FAIL: Stats mismatch for code:\n" << code << "\n";
            std::cerr << "      Expected bytes saved: " << expected_bytes << ", Got: " << stats.bytes_saved << "\n";
            std::cerr << "      Expected cycles saved: " << expected_cycles << ", Got: " << stats.cycles_saved << "\n";
            tests_failed++;
        } else {
            tests_passed++;
        }
    };

    // 1. BRANCH_LONG: JR -> JP
    // JR (2 bytes, 12 cycles) -> JP (3 bytes, 10 cycles)
    // Saved: -1 byte, +2 cycles
    check_stats("OPTIMIZE +BRANCH_LONG\nJR Target\nDS 130\nTarget: NOP", -1, 2);

    // 2. DCE: JR $+2
    // JR $+2 (2 bytes, 12 cycles) -> Removed
    // Saved: 2 bytes, 12 cycles
    check_stats("OPTIMIZE +DCE\nJR $+2", 2, 12);

    // 3. DCE: LD B, B
    // LD B, B (1 byte, 4 cycles) -> Removed
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +DCE\nLD B, B", 1, 4);

    // 4. OPS_ROT: RLC A -> RLCA
    // RLC A (2 bytes, 8 cycles) -> RLCA (1 byte, 4 cycles)
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +OPS_ROT\nRLC A", 1, 4);

    // 5. OPS_OR: CP 0 -> OR A
    // CP 0 (2 bytes, 7 cycles) -> OR A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_OR\nCP 0", 1, 3);

    // 6. OPS_ADD0: ADD A, 0 -> OR A
    // ADD A, 0 (2 bytes, 7 cycles) -> OR A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_ADD0\nADD A, 0", 1, 3);

    // 7. OPS_INC: SUB 255 -> INC A
    // SUB 255 (2 bytes, 7 cycles) -> INC A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_INC\nSUB 255", 1, 3);
}

TEST_CASE(ExtendedOptimizationStats) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_optimization = true;

    auto check_stats = [&](const std::string& code, int expected_bytes, int expected_cycles) {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", code);
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
        if (!assembler.compile("main.asm")) {
            std::cerr << "FAIL: Compilation failed for stats test code:\n" << code << "\n";
            tests_failed++;
            return;
        }
        auto stats = assembler.get_optimization_stats();
        if (stats.bytes_saved != expected_bytes || stats.cycles_saved != expected_cycles) {
            std::cerr << "FAIL: Stats mismatch for code:\n" << code << "\n";
            std::cerr << "      Expected bytes saved: " << expected_bytes << ", Got: " << stats.bytes_saved << "\n";
            std::cerr << "      Expected cycles saved: " << expected_cycles << ", Got: " << stats.cycles_saved << "\n";
            tests_failed++;
        } else {
            tests_passed++;
        }
    };

    // 1. OPS_LOGIC: AND 0 -> XOR A
    // AND 0 (2 bytes, 7 cycles) -> XOR A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_LOGIC\nAND 0", 1, 3);

    // 2. OPS_LOGIC: OR 0 -> OR A
    // OR 0 (2 bytes, 7 cycles) -> OR A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_LOGIC\nOR 0", 1, 3);

    // 3. OPS_LOGIC: XOR 0 -> OR A
    // XOR 0 (2 bytes, 7 cycles) -> OR A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_LOGIC\nXOR 0", 1, 3);

    // 4. OPS_ROT: RRC A -> RRCA
    // RRC A (2 bytes, 8 cycles) -> RRCA (1 byte, 4 cycles)
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +OPS_ROT\nRRC A", 1, 4);

    // 5. OPS_ROT: RL A -> RLA
    // RL A (2 bytes, 8 cycles) -> RLA (1 byte, 4 cycles)
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +OPS_ROT\nRL A", 1, 4);

    // 6. OPS_ROT: RR A -> RRA
    // RR A (2 bytes, 8 cycles) -> RRA (1 byte, 4 cycles)
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +OPS_ROT\nRR A", 1, 4);

    // 7. OPS_RST: CALL 0x0008 -> RST 08H
    // CALL (3 bytes, 17 cycles) -> RST (1 byte, 11 cycles)
    // Saved: 2 bytes, 6 cycles
    check_stats("OPTIMIZE +OPS_RST\nCALL 0x0008", 2, 6);

    // 8. OPS_INC: ADD A, 255 -> DEC A
    // ADD A, 255 (2 bytes, 7 cycles) -> DEC A (1 byte, 4 cycles)
    // Saved: 1 byte, 3 cycles
    check_stats("OPTIMIZE +OPS_INC\nADD A, 255", 1, 3);

    // 9. DCE: LD C, C
    // LD C, C (1 byte, 4 cycles) -> Removed
    // Saved: 1 byte, 4 cycles
    check_stats("OPTIMIZE +DCE\nLD C, C", 1, 4);
}

TEST_CASE(OptimizationOptionsSpeed) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    // OPTIMIZE SPEED disables branch_short (JP -> JR optimization)
    // Default behavior (SIZE/Balanced) enables branch_short.
    
    // With SIZE (enables branch_short): JP target -> JR target (2 bytes) + NOP (1 byte) = 3 bytes
    ASSERT_CODE_WITH_OPTS("OPTIMIZE SIZE\nJP target\ntarget: NOP", {0x18, 0x00, 0x00}, config);

    // With SPEED: JP target -> JP target (3 bytes) + NOP (1 byte) = 4 bytes
    ASSERT_CODE_WITH_OPTS("OPTIMIZE SPEED\nJP target\ntarget: NOP", {0xC3, 0x03, 0x00, 0x00}, config);
}

TEST_CASE(OptimizeInvalidParam) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("OPTIMIZE INVALID", "Invalid parameter: INVALID");
}
TEST_CASE(OptimizeJpToJrOffset127) {
    ASSERT_CODE("ORG 0x100\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET EQU 0x181", {0x18, 0x7F});
}

TEST_CASE(OptimizeJpToJrBoundaries) {
    ASSERT_CODE("ORG 0x100\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET EQU 0x182", {0xC3, 0x82, 0x01});
    ASSERT_CODE("ORG 0x100\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET EQU 0x82", {0x18, 0x80});
    ASSERT_CODE("ORG 0x100\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET EQU 0x81", {0xC3, 0x81, 0x00});
}

TEST_CASE(OptimizeCallToRstRequiresMultipleOfEight) {
    ASSERT_CODE("OPTIMIZE +OPS_RST\nCALL 0x0004", {0xCD, 0x04, 0x00});
}

TEST_CASE(OptimizeCallToRstUpperBoundary) {
    ASSERT_CODE("OPTIMIZE +OPS_RST\nCALL 0x38", {0xFF});
    ASSERT_CODE("OPTIMIZE +OPS_RST\nCALL 0x40", {0xCD, 0x40, 0x00});
}

TEST_CASE(OptimizeForwardConstantAndPhase) {
    ASSERT_CODE("OPTIMIZE SIZE\nJP TARGET\nTARGET EQU 0x0005", {0x18, 0x03});
    ASSERT_CODE("ORG 0x100\nPHASE 0x8000\nOPTIMIZE +BRANCH_SHORT\nJP TARGET\nTARGET EQU 0x8005", {0x18, 0x03});
}
