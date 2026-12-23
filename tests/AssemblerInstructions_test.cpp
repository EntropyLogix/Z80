// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

TEST_CASE(NoOperandInstructions) {
    ASSERT_CODE("NOP", {0x00});
    ASSERT_CODE("HALT", {0x76});
    ASSERT_CODE("DI", {0xF3});
    ASSERT_CODE("EI", {0xFB});
    ASSERT_CODE("EXX", {0xD9});
    ASSERT_CODE("RET", {0xC9});
    ASSERT_CODE("RETI", {0xED, 0x4D});
    ASSERT_CODE("RETN", {0xED, 0x45});
    ASSERT_CODE("RLCA", {0x07});
    ASSERT_CODE("RRCA", {0x0F});
    ASSERT_CODE("RLA", {0x17});
    ASSERT_CODE("RRA", {0x1F});
    ASSERT_CODE("RLD", {0xED, 0x6F});
    ASSERT_CODE("RRD", {0xED, 0x67});
    ASSERT_CODE("DAA", {0x27});
    ASSERT_CODE("CPL", {0x2F});
    ASSERT_CODE("SCF", {0x37});
    ASSERT_CODE("CCF", {0x3F});
    ASSERT_CODE("LDI", {0xED, 0xA0});
    ASSERT_CODE("CPI", {0xED, 0xA1});
    ASSERT_CODE("INI", {0xED, 0xA2});
    ASSERT_CODE("OUTI", {0xED, 0xA3});
    ASSERT_CODE("LDD", {0xED, 0xA8});
    ASSERT_CODE("CPD", {0xED, 0xA9});
    ASSERT_CODE("IND", {0xED, 0xAA});
    ASSERT_CODE("OUTD", {0xED, 0xAB});
    ASSERT_CODE("LDIR", {0xED, 0xB0});
    ASSERT_CODE("CPIR", {0xED, 0xB1});
    ASSERT_CODE("INIR", {0xED, 0xB2});
    ASSERT_CODE("OTIR", {0xED, 0xB3});
    ASSERT_CODE("LDDR", {0xED, 0xB8});
    ASSERT_CODE("CPDR", {0xED, 0xB9});
    ASSERT_CODE("INDR", {0xED, 0xBA});
    ASSERT_CODE("OTDR", {0xED, 0xBB});
    ASSERT_CODE("NEG", {0xED, 0x44});
}

TEST_CASE(OneOperandInstructions) {
    // PUSH/POP
    ASSERT_CODE("PUSH BC", {0xC5});
    ASSERT_CODE("PUSH DE", {0xD5});
    ASSERT_CODE("PUSH HL", {0xE5});
    ASSERT_CODE("PUSH AF", {0xF5});
    ASSERT_CODE("PUSH IX", {0xDD, 0xE5});
    ASSERT_CODE("PUSH IY", {0xFD, 0xE5});
    ASSERT_CODE("POP BC", {0xC1});
    ASSERT_CODE("POP DE", {0xD1});
    ASSERT_CODE("POP HL", {0xE1});
    ASSERT_CODE("POP AF", {0xF1});
    ASSERT_CODE("POP IX", {0xDD, 0xE1});
    ASSERT_CODE("POP IY", {0xFD, 0xE1});

    // INC/DEC 16-bit
    ASSERT_CODE("INC BC", {0x03});
    ASSERT_CODE("INC DE", {0x13});
    ASSERT_CODE("INC HL", {0x23});
    ASSERT_CODE("INC SP", {0x33});
    ASSERT_CODE("INC IX", {0xDD, 0x23});
    ASSERT_CODE("INC IY", {0xFD, 0x23});
    ASSERT_CODE("DEC BC", {0x0B});
    ASSERT_CODE("DEC DE", {0x1B});
    ASSERT_CODE("DEC HL", {0x2B});
    ASSERT_CODE("DEC SP", {0x3B});
    ASSERT_CODE("DEC IX", {0xDD, 0x2B});
    ASSERT_CODE("DEC IY", {0xFD, 0x2B});

    // INC/DEC 8-bit
    const char* registers[] = {"B", "C", "D", "E", "H", "L", "(HL)", "A"};
    for (int i = 0; i < 8; ++i) {
        ASSERT_CODE("INC " + std::string(registers[i]), { (uint8_t)(0x04 | (i << 3)) });
        ASSERT_CODE("DEC " + std::string(registers[i]), { (uint8_t)(0x05 | (i << 3)) });
    }
    ASSERT_CODE("INC (HL)", {0x34});
    ASSERT_CODE("DEC (HL)", {0x35});

    // Jumps
    ASSERT_CODE("JP (HL)", {0xE9});
    ASSERT_CODE("JP (IX)", {0xDD, 0xE9});
    ASSERT_CODE("JP (IY)", {0xFD, 0xE9});
    ASSERT_CODE("JR 0x0005", {0x18, 0x03}); // 5 - (0+2) = 3
    ASSERT_CODE("JR 0x0000", {0x18, 0xFE}); // 0 - (0+2) = -2

    // Calls
    // RST
    ASSERT_CODE("RST 0x00", {0xC7});
    ASSERT_CODE("RST 0x08", {0xCF});
    ASSERT_CODE("RST 0x10", {0xD7});
    ASSERT_CODE("RST 0x18", {0xDF});
    ASSERT_CODE("RST 0x20", {0xE7});
    ASSERT_CODE("RST 0x28", {0xEF});
    ASSERT_CODE("RST 0x30", {0xF7});
    ASSERT_CODE("RST 0x38", {0xFF});

    // Arithmetic/Logic with register
    ASSERT_CODE("ADD A, B", {0x80});
    ASSERT_CODE("ADD A, C", {0x81});
    ASSERT_CODE("ADD A, D", {0x82});
    ASSERT_CODE("ADD A, E", {0x83});
    ASSERT_CODE("ADD A, H", {0x84});
    ASSERT_CODE("ADD A, L", {0x85});
    ASSERT_CODE("ADD A, (HL)", {0x86});
    ASSERT_CODE("ADD A, A", {0x87});    
    ASSERT_CODE("ADD B", {0x80}); // Implicit A
    ASSERT_CODE("SUB A, B", {0x90});
    ASSERT_CODE("SUB C", {0x91});
    ASSERT_CODE("SUB D", {0x92});
    ASSERT_CODE("SUB E", {0x93});
    ASSERT_CODE("SUB H", {0x94});
    ASSERT_CODE("SUB L", {0x95});
    ASSERT_CODE("SUB (HL)", {0x96});    
    ASSERT_CODE("SUB A, A", {0x97});
    ASSERT_CODE("ADC A, B", {0x88});
    ASSERT_CODE("ADC B", {0x88});
    ASSERT_CODE("ADC C", {0x89});
    ASSERT_CODE("ADC D", {0x8A});
    ASSERT_CODE("ADC E", {0x8B});
    ASSERT_CODE("ADC H", {0x8C});
    ASSERT_CODE("ADC L", {0x8D});
    ASSERT_CODE("ADC (HL)", {0x8E});    
    ASSERT_CODE("ADC A, A", {0x8F});
    ASSERT_CODE("SBC A, B", {0x98});
    ASSERT_CODE("SBC B", {0x98});
    ASSERT_CODE("SBC (HL)", {0x9E});    
    ASSERT_CODE("SBC A, A", {0x9F});
    ASSERT_CODE("AND A, B", {0xA0});
    ASSERT_CODE("AND C", {0xA1});
    ASSERT_CODE("AND (HL)", {0xA6});    
    ASSERT_CODE("AND A", {0xA7});
    ASSERT_CODE("OR D", {0xB2});
    ASSERT_CODE("OR (HL)", {0xB6});    
    ASSERT_CODE("OR A", {0xB7});
    ASSERT_CODE("XOR E", {0xAB});
    ASSERT_CODE("XOR (HL)", {0xAE});    
    ASSERT_CODE("XOR A", {0xAF});
    ASSERT_CODE("CP H", {0xBC});
    ASSERT_CODE("CP (HL)", {0xBE});
    ASSERT_CODE("CP A", {0xBF});

    // Arithmetic/Logic with IX/IY parts
    ASSERT_CODE("ADD A, IXH", {0xDD, 0x84});
    ASSERT_CODE("ADD A, IXL", {0xDD, 0x85});
    ASSERT_CODE("ADD A, IYH", {0xFD, 0x84});
    ASSERT_CODE("ADD A, IYL", {0xFD, 0x85});
    ASSERT_CODE("ADC A, IXH", {0xDD, 0x8C});
    ASSERT_CODE("SUB IXL", {0xDD, 0x95});
    ASSERT_CODE("SBC A, IYH", {0xFD, 0x9C});
    ASSERT_CODE("AND IXH", {0xDD, 0xA4});
    ASSERT_CODE("XOR IXL", {0xDD, 0xAD});
    ASSERT_CODE("OR IYH", {0xFD, 0xB4});
    ASSERT_CODE("CP IYL", {0xFD, 0xBD});
    // Test mixed explicit/implicit 'A'
    ASSERT_CODE("SUB A, IXH", {0xDD, 0x94});
    ASSERT_CODE("AND A, IYL", {0xFD, 0xA5});
    ASSERT_CODE("OR A, IXH", {0xDD, 0xB4});
    ASSERT_CODE("CP A, IXL", {0xDD, 0xBD});

    // Conditional RET
    ASSERT_CODE("RET NZ", {0xC0});
    ASSERT_CODE("RET Z", {0xC8});
    ASSERT_CODE("RET NC", {0xD0});
    ASSERT_CODE("RET C", {0xD8});
    ASSERT_CODE("RET PO", {0xE0});
    ASSERT_CODE("RET PE", {0xE8});
    ASSERT_CODE("RET P", {0xF0});
    ASSERT_CODE("RET M", {0xF8});

    // IM
    ASSERT_CODE("IM 0", {0xED, 0x46});
    ASSERT_CODE("IM 1", {0xED, 0x56});
    ASSERT_CODE("IM 2", {0xED, 0x5E});
}

TEST_CASE(OneOperandInstructions_Immediate) {
    // Arithmetic/Logic with immediate
    TEST_IMMEDIATE_8BIT("ADD A, {}", {0xC6});
    TEST_IMMEDIATE_8BIT("ADD {}", {0xC6}); // Implicit A
    TEST_IMMEDIATE_8BIT("ADC A, {}", {0xCE});
    TEST_IMMEDIATE_8BIT("ADC {}", {0xCE}); // Implicit A
    TEST_IMMEDIATE_8BIT("SUB A, {}", {0xD6});
    TEST_IMMEDIATE_8BIT("SUB {}", {0xD6});
    TEST_IMMEDIATE_8BIT("SBC A, {}", {0xDE});
    TEST_IMMEDIATE_8BIT("SBC {}", {0xDE}); // Implicit A
    TEST_IMMEDIATE_8BIT("AND {}", {0xE6});
    TEST_IMMEDIATE_8BIT("AND A, {}", {0xE6}); // Explicit A
    TEST_IMMEDIATE_8BIT("XOR {}", {0xEE});
    TEST_IMMEDIATE_8BIT("XOR A, {}", {0xEE}); // Explicit A
    TEST_IMMEDIATE_8BIT("OR {}", {0xF6});
    TEST_IMMEDIATE_8BIT("OR A, {}", {0xF6}); // Explicit A
    TEST_IMMEDIATE_8BIT("CP {}", {0xFE});
    TEST_IMMEDIATE_8BIT("CP A, {}", {0xFE}); // Explicit A
}

TEST_CASE(OneOperandInstructions_Indexed) {
    // INC (IX+d)
    ASSERT_CODE("INC (IX+5)", {0xDD, 0x34, 0x05});
    ASSERT_CODE("INC (IX-10)", {0xDD, 0x34, 0xF6});
    // DEC (IX+d)
    ASSERT_CODE("DEC (IX+127)", {0xDD, 0x35, 0x7F});
    ASSERT_CODE("DEC (IX-128)", {0xDD, 0x35, 0x80});
    // INC (IY+d)
    ASSERT_CODE("INC (IY+0)", {0xFD, 0x34, 0x00});
    ASSERT_CODE("DEC (IY-30)", {0xFD, 0x35, 0xE2});
}

TEST_CASE(TwoOperandInstructions_LD) {
    // LD r, r'
    ASSERT_CODE("LD A, B", {0x78});
    ASSERT_CODE("LD H, L", {0x65});
    ASSERT_CODE("LD B, B", {0x40});

    // LD r, n
    TEST_IMMEDIATE_8BIT("LD A, {}", {0x3E});
    TEST_IMMEDIATE_8BIT("LD B, {}", {0x06});
    TEST_IMMEDIATE_8BIT("LD C, {}", {0x0E});
    TEST_IMMEDIATE_8BIT("LD D, {}", {0x16});
    TEST_IMMEDIATE_8BIT("LD E, {}", {0x1E});
    TEST_IMMEDIATE_8BIT("LD H, {}", {0x26});
    TEST_IMMEDIATE_8BIT("LD L, {}", {0x2E});

    // LD r, (HL)
    ASSERT_CODE("LD A, (HL)", {0x7E});
    ASSERT_CODE("LD B, (HL)", {0x46});
    ASSERT_CODE("LD C, (HL)", {0x4E});
    ASSERT_CODE("LD D, (HL)", {0x56});
    ASSERT_CODE("LD E, (HL)", {0x5E});
    ASSERT_CODE("LD H, (HL)", {0x66});
    ASSERT_CODE("LD L, (HL)", {0x6E});

    // LD (HL), r
    ASSERT_CODE("LD (HL), A", {0x77});
    ASSERT_CODE("LD (HL), B", {0x70});
    ASSERT_CODE("LD (HL), C", {0x71});
    ASSERT_CODE("LD (HL), D", {0x72});
    ASSERT_CODE("LD (HL), E", {0x73});
    ASSERT_CODE("LD (HL), H", {0x74});
    ASSERT_CODE("LD (HL), L", {0x75});

    // LD (HL), n
    TEST_IMMEDIATE_8BIT("LD (HL), {}", {0x36});

    // LD A, (rr)
    ASSERT_CODE("LD A, (BC)", {0x0A});
    ASSERT_CODE("LD A, (DE)", {0x1A});

    // LD (rr), A
    ASSERT_CODE("LD (BC), A", {0x02});
    ASSERT_CODE("LD (DE), A", {0x12});

    // LD A, (nn)
    // LD (nn), A

    // LD rr, nn

    // LD rr, (nn)

    // LD (nn), rr

    // LD SP, HL/IX/IY
    ASSERT_CODE("LD SP, HL", {0xF9});
    ASSERT_CODE("LD SP, IX", {0xDD, 0xF9});
    ASSERT_CODE("LD SP, IY", {0xFD, 0xF9});

    // LD I, A and LD R, A
    ASSERT_CODE("LD I, A", {0xED, 0x47});
    ASSERT_CODE("LD R, A", {0xED, 0x4F});

    // LD A, I and LD A, R
    ASSERT_CODE("LD A, I", {0xED, 0x57});
    ASSERT_CODE("LD A, R", {0xED, 0x5F});
}

TEST_CASE(TwoOperandInstructions_LD_Immediate16) {
    // LD rr, nn
    TEST_IMMEDIATE_16BIT("LD BC, {}", {0x01});
    TEST_IMMEDIATE_16BIT("LD DE, {}", {0x11});
    TEST_IMMEDIATE_16BIT("LD HL, {}", {0x21});
    TEST_IMMEDIATE_16BIT("LD SP, {}", {0x31});

    // LD A, (nn) and LD (nn), A
    TEST_IMMEDIATE_16BIT("LD A, ({})", {0x3A});
    TEST_IMMEDIATE_16BIT("LD ({}), A", {0x32});

    // LD rr, (nn)
    TEST_IMMEDIATE_16BIT("LD HL, ({})", {0x2A});
    TEST_IMMEDIATE_16BIT("LD BC, ({})", {0xED, 0x4B});
    TEST_IMMEDIATE_16BIT("LD DE, ({})", {0xED, 0x5B});
    TEST_IMMEDIATE_16BIT("LD SP, ({})", {0xED, 0x7B});

    // LD (nn), rr
    TEST_IMMEDIATE_16BIT("LD ({}), HL", {0x22});
    TEST_IMMEDIATE_16BIT("LD ({}), BC", {0xED, 0x43});
    TEST_IMMEDIATE_16BIT("LD ({}), DE", {0xED, 0x53});
    TEST_IMMEDIATE_16BIT("LD ({}), SP", {0xED, 0x73});
}

TEST_CASE(TwoOperandInstructions_LD_Indexed) {
    // LD IX/IY, nn
    TEST_IMMEDIATE_16BIT("LD IX, {}", {0xDD, 0x21});
    TEST_IMMEDIATE_16BIT("LD IY, {}", {0xFD, 0x21});

    // LD IX/IY, (nn)
    TEST_IMMEDIATE_16BIT("LD IX, ({})", {0xDD, 0x2A});
    TEST_IMMEDIATE_16BIT("LD IY, ({})", {0xFD, 0x2A});

    // LD (nn), IX/IY
    TEST_IMMEDIATE_16BIT("LD ({}), IX", {0xDD, 0x22});
    TEST_IMMEDIATE_16BIT("LD ({}), IY", {0xFD, 0x22});

    // LD r, (IX/IY+d)
    ASSERT_CODE("LD A, (IX+10)", {0xDD, 0x7E, 0x0A});
    ASSERT_CODE("LD B, (IX-20)", {0xDD, 0x46, 0xEC}); // -20 = 0xEC
    ASSERT_CODE("LD C, (IY+0)", {0xFD, 0x4E, 0x00});
    ASSERT_CODE("LD D, (IY+127)", {0xFD, 0x56, 0x7F});    
    ASSERT_CODE("LD E, (IX+1)", {0xDD, 0x5E, 0x01});
    ASSERT_CODE("LD H, (IY+2)", {0xFD, 0x66, 0x02});
    ASSERT_CODE("LD L, (IX+3)", {0xDD, 0x6E, 0x03});

    // LD (IX/IY+d), r
    ASSERT_CODE("LD (IX+5), A", {0xDD, 0x77, 0x05});
    ASSERT_CODE("LD (IX-8), B", {0xDD, 0x70, 0xF8});
    ASSERT_CODE("LD (IY+0), C", {0xFD, 0x71, 0x00});
    ASSERT_CODE("LD (IY+127), D", {0xFD, 0x72, 0x7F});    
    ASSERT_CODE("LD (IX+1), E", {0xDD, 0x73, 0x01});
    ASSERT_CODE("LD (IY+2), H", {0xFD, 0x74, 0x02});
    ASSERT_CODE("LD (IX+3), L", {0xDD, 0x75, 0x03});    
    TEST_INDEXED_IMMEDIATE_8BIT("LD (IX{d}), {n}", 0xDD, 0x36);
    TEST_INDEXED_IMMEDIATE_8BIT("LD (IY{d}), {n}", 0xFD, 0x36);

    // LD r, IXH/IXL/IYH/IYL
    ASSERT_CODE("LD A, IXH", {0xDD, 0x7C});
    ASSERT_CODE("LD B, IXL", {0xDD, 0x45});
    ASSERT_CODE("LD C, IYH", {0xFD, 0x4C});
    ASSERT_CODE("LD D, IYL", {0xFD, 0x55});

    // LD IXH/IXL/IYH/IYL, r
    ASSERT_CODE("LD IXH, A", {0xDD, 0x67});
    ASSERT_CODE("LD IXL, B", {0xDD, 0x68});
    ASSERT_CODE("LD IYH, C", {0xFD, 0x61});
    ASSERT_CODE("LD IYL, D", {0xFD, 0x6A});

    // LD IXH, IXL etc.
    ASSERT_CODE("LD IXH, IXL", {0xDD, 0x65});
    ASSERT_CODE("LD IYH, IYL", {0xFD, 0x65});
}

TEST_CASE(TwoOperandInstructions_Arithmetic) {
    // ADD HL, rr
    ASSERT_CODE("ADD HL, BC", {0x09});
    ASSERT_CODE("ADD HL, DE", {0x19});
    ASSERT_CODE("ADD HL, HL", {0x29});
    ASSERT_CODE("ADD HL, SP", {0x39});

    // ADC HL, rr
    ASSERT_CODE("ADC HL, BC", {0xED, 0x4A});
    ASSERT_CODE("ADC HL, DE", {0xED, 0x5A});
    ASSERT_CODE("ADC HL, HL", {0xED, 0x6A});
    ASSERT_CODE("ADC HL, SP", {0xED, 0x7A});

    // SBC HL, rr
    ASSERT_CODE("SBC HL, BC", {0xED, 0x42});
    ASSERT_CODE("SBC HL, DE", {0xED, 0x52});
    ASSERT_CODE("SBC HL, HL", {0xED, 0x62});
    ASSERT_CODE("SBC HL, SP", {0xED, 0x72});

    // ADD IX/IY, rr
    ASSERT_CODE("ADD IX, BC", {0xDD, 0x09});
    ASSERT_CODE("ADD IX, DE", {0xDD, 0x19});
    ASSERT_CODE("ADD IX, IX", {0xDD, 0x29});
    ASSERT_CODE("ADD IX, SP", {0xDD, 0x39});
    ASSERT_CODE("ADD IY, BC", {0xFD, 0x09});
    ASSERT_CODE("ADD IY, DE", {0xFD, 0x19});
    ASSERT_CODE("ADD IY, IY", {0xFD, 0x29});
    ASSERT_CODE("ADD IY, SP", {0xFD, 0x39});

    // EX DE, HL
    ASSERT_CODE("EX DE, HL", {0xEB});

    // EX AF, AF'
    ASSERT_CODE("EX AF, AF'", {0x08});

    // EX (SP), HL/IX/IY
    ASSERT_CODE("EX (SP), HL", {0xE3});
    ASSERT_CODE("EX (SP), IX", {0xDD, 0xE3});
    ASSERT_CODE("EX (SP), IY", {0xFD, 0xE3});
}

TEST_CASE(TwoOperandInstructions_Arithmetic_Indexed) {
    // ADD A, (IX/IY+d)
    ASSERT_CODE("ADD A, (IX+10)", {0xDD, 0x86, 0x0A});
    ASSERT_CODE("ADD A, (IY-5)", {0xFD, 0x86, 0xFB});
    // ADC A, (IX/IY+d)
    ASSERT_CODE("ADC A, (IX+1)", {0xDD, 0x8E, 0x01});
    ASSERT_CODE("ADC A, (IY-2)", {0xFD, 0x8E, 0xFE});
    // SUB (IX/IY+d)
    ASSERT_CODE("SUB (IX+15)", {0xDD, 0x96, 0x0F});
    ASSERT_CODE("SUB (IY-128)", {0xFD, 0x96, 0x80});
    // SBC A, (IX/IY+d)
    ASSERT_CODE("SBC A, (IX+0)", {0xDD, 0x9E, 0x00});
    ASSERT_CODE("SBC A, (IY+127)", {0xFD, 0x9E, 0x7F});
    // AND/XOR/OR/CP (IX/IY+d)
    ASSERT_CODE("AND (IX+20)", {0xDD, 0xA6, 0x14});
    ASSERT_CODE("XOR (IY-30)", {0xFD, 0xAE, 0xE2});
    ASSERT_CODE("OR (IX+7)", {0xDD, 0xB6, 0x07});
    ASSERT_CODE("CP (IY-1)", {0xFD, 0xBE, 0xFF});
}

TEST_CASE(TwoOperandInstructions_JumpsAndCalls) {
    // JP cc, nn
    TEST_IMMEDIATE_16BIT("JP {}", {0xC3});
    TEST_IMMEDIATE_16BIT("JP NZ, {}", {0xC2});
    TEST_IMMEDIATE_16BIT("JP Z, {}", {0xCA});
    TEST_IMMEDIATE_16BIT("JP NC, {}", {0xD2});
    TEST_IMMEDIATE_16BIT("JP C, {}", {0xDA});
    TEST_IMMEDIATE_16BIT("JP PO, {}", {0xE2});
    TEST_IMMEDIATE_16BIT("JP PE, {}", {0xEA});
    TEST_IMMEDIATE_16BIT("JP P, {}", {0xF2});
    TEST_IMMEDIATE_16BIT("JP M, {}", {0xFA});

    // JR cc, d
    ASSERT_CODE("JR NZ, 0x0010", {0x20, 0x0E}); // 16 - (0+2) = 14
    ASSERT_CODE("JR Z, 0x0010", {0x28, 0x0E});
    ASSERT_CODE("JR NC, 0x0010", {0x30, 0x0E});
    ASSERT_CODE("JR C, 0x0010", {0x38, 0x0E});
}

TEST_CASE(TwoOperandInstructions_IO) {
    // IN A, (n)
    ASSERT_CODE("IN A, (0x12)", {0xDB, 0x12});

    // OUT (n), A
    ASSERT_CODE("OUT (0x34), A", {0xD3, 0x34});

    // IN r, (C)
    ASSERT_CODE("IN A, (C)", {0xED, 0x78});
    ASSERT_CODE("IN B, (C)", {0xED, 0x40});
    ASSERT_CODE("IN C, (C)", {0xED, 0x48});
    ASSERT_CODE("IN D, (C)", {0xED, 0x50});
    ASSERT_CODE("IN E, (C)", {0xED, 0x58});
    ASSERT_CODE("IN H, (C)", {0xED, 0x60});
    ASSERT_CODE("IN L, (C)", {0xED, 0x68});
    ASSERT_CODE("IN (C)", {0xED, 0x70});

    // OUT (C), r
    ASSERT_CODE("OUT (C), A", {0xED, 0x79});
    ASSERT_CODE("OUT (C), B", {0xED, 0x41});
    ASSERT_CODE("OUT (C), C", {0xED, 0x49});
    ASSERT_CODE("OUT (C), D", {0xED, 0x51});
    ASSERT_CODE("OUT (C), E", {0xED, 0x59});
    ASSERT_CODE("OUT (C), H", {0xED, 0x61});
    ASSERT_CODE("OUT (C), L", {0xED, 0x69});
}

TEST_CASE(TwoOperandInstructions_Calls) {
    // CALL nn
    TEST_IMMEDIATE_16BIT("CALL {}", {0xCD});

    // CALL cc, nn
    TEST_IMMEDIATE_16BIT("CALL NZ, {}", {0xC4});
    TEST_IMMEDIATE_16BIT("CALL Z, {}", {0xCC});
    TEST_IMMEDIATE_16BIT("CALL NC, {}", {0xD4});
    TEST_IMMEDIATE_16BIT("CALL C, {}", {0xDC});
    TEST_IMMEDIATE_16BIT("CALL PO, {}", {0xE4});
    TEST_IMMEDIATE_16BIT("CALL PE, {}", {0xEC});
    TEST_IMMEDIATE_16BIT("CALL P, {}", {0xF4});
    TEST_IMMEDIATE_16BIT("CALL M, {}", {0xFC});
}

TEST_CASE(BitInstructions) {
    // BIT b, r
    ASSERT_CODE("BIT 0, A", {0xCB, 0x47});
    ASSERT_CODE("BIT 7, A", {0xCB, 0x7F});
    ASSERT_CODE("BIT 7, B", {0xCB, 0x78});
    ASSERT_CODE("BIT 3, (HL)", {0xCB, 0x5E});
    ASSERT_CODE("BIT 0, (HL)", {0xCB, 0x46});

    // SET b, r
    ASSERT_CODE("SET 1, C", {0xCB, 0xC9});
    ASSERT_CODE("SET 0, A", {0xCB, 0xC7});
    ASSERT_CODE("SET 6, D", {0xCB, 0xF2});
    ASSERT_CODE("SET 2, (HL)", {0xCB, 0xD6});
    ASSERT_CODE("SET 7, (HL)", {0xCB, 0xFE});

    // RES b, r
    ASSERT_CODE("RES 2, E", {0xCB, 0x93});
    ASSERT_CODE("RES 7, A", {0xCB, 0xBF});
    ASSERT_CODE("RES 5, H", {0xCB, 0xAC});
    ASSERT_CODE("RES 0, (HL)", {0xCB, 0x86});

    // BIT b, (IX/IY+d)
    ASSERT_CODE("BIT 0, (IX+3)", {0xDD, 0xCB, 0x03, 0x46});
    ASSERT_CODE("BIT 7, (IY-1)", {0xFD, 0xCB, 0xFF, 0x7E});

    // SET b, (IX/IY+d)
    ASSERT_CODE("SET 1, (IX+4)", {0xDD, 0xCB, 0x04, 0xCE});
    ASSERT_CODE("SET 6, (IY-5)", {0xFD, 0xCB, 0xFB, 0xF6});

    // RES b, (IX/IY+d)
    ASSERT_CODE("RES 2, (IX+6)", {0xDD, 0xCB, 0x06, 0x96});
    ASSERT_CODE("RES 5, (IY-7)", {0xFD, 0xCB, 0xF9, 0xAE});
}

TEST_CASE(RotateAndShiftInstructions) {
    // RLC r
    ASSERT_CODE("RLC A", {0xCB, 0x07});
    ASSERT_CODE("RLC B", {0xCB, 0x00});
    ASSERT_CODE("RLC (HL)", {0xCB, 0x06});

    // RRC r
    ASSERT_CODE("RRC C", {0xCB, 0x09});
    ASSERT_CODE("RRC (HL)", {0xCB, 0x0E});

    // RL r
    ASSERT_CODE("RL D", {0xCB, 0x12});
    ASSERT_CODE("RL (HL)", {0xCB, 0x16});

    // RR r
    ASSERT_CODE("RR E", {0xCB, 0x1B});
    ASSERT_CODE("RR (HL)", {0xCB, 0x1E});

    // SLA r
    ASSERT_CODE("SLA H", {0xCB, 0x24});
    ASSERT_CODE("SLA (HL)", {0xCB, 0x26});

    // SRA r
    ASSERT_CODE("SRA L", {0xCB, 0x2D});
    ASSERT_CODE("SRA (HL)", {0xCB, 0x2E});

    // SLL/SLI r
    ASSERT_CODE("SLL A", {0xCB, 0x37});
    ASSERT_CODE("SLI A", {0xCB, 0x37}); // SLI is an alias for SLL
    ASSERT_CODE("SLL (HL)", {0xCB, 0x36});

    // SRL r
    ASSERT_CODE("SRL B", {0xCB, 0x38});
    ASSERT_CODE("SRL (HL)", {0xCB, 0x3E});
}

TEST_CASE(UndocumentedInstructions) {
    // SLI is an alias for SLL
    ASSERT_CODE("SLI A", {0xCB, 0x37});
    ASSERT_CODE("SLI (HL)", {0xCB, 0x36});

    // IN F,(C) can be written as IN (C)
    ASSERT_CODE("IN (C)", {0xED, 0x70});
    ASSERT_CODE("OUT (C), 0", {0xED, 0x71});
}

TEST_CASE(UndocumentedInstructionsDisabled) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_undocumented = false;

    // SLL / SLI
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SLL A", config, "Unknown mnemonic: A");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SLI B", config, "Unknown mnemonic: B");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SLL (HL)", config, "Unknown mnemonic: (HL)");

    // IXH/IXL/IYH/IYL usage
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, IXH", config, "Invalid instruction or operands for mnemonic: LD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD IXL, 10", config, "Invalid instruction or operands for mnemonic: LD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("INC IYH", config, "Invalid instruction or operands for mnemonic: INC");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD A, IYL", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD IXH, IXL", config, "Invalid instruction or operands for mnemonic: LD");

    // Undocumented IO
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OUT (C), 0", config, "Invalid instruction or operands for mnemonic: OUT");

    // Undocumented Shift/Rotate/Bit with copy to register
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("RLC (IX+0), B", config, "Invalid instruction or operands for mnemonic: RLC");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SLA (IY+5), C", config, "Invalid instruction or operands for mnemonic: SLA");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SET 1, (IX+0), B", config, "Invalid instruction or operands for mnemonic: SET");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("RES 2, (IY+5), C", config, "Invalid instruction or operands for mnemonic: RES");
}

TEST_CASE(Z80NInstructions) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = true;

    // SWAPNIB
    ASSERT_CODE_WITH_OPTS("SWAPNIB", {0xED, 0x23}, config);
    // MIRROR
    ASSERT_CODE_WITH_OPTS("MIRROR", {0xED, 0x24}, config);
    // BSLA DE, B
    ASSERT_CODE_WITH_OPTS("BSLA DE, B", {0xED, 0x28}, config);
    // BSRA DE, B
    ASSERT_CODE_WITH_OPTS("BSRA DE, B", {0xED, 0x29}, config);
    // BSRL DE, B
    ASSERT_CODE_WITH_OPTS("BSRL DE, B", {0xED, 0x2A}, config);
    // BSRF DE, B
    ASSERT_CODE_WITH_OPTS("BSRF DE, B", {0xED, 0x2B}, config);
    // BRLC DE, B
    ASSERT_CODE_WITH_OPTS("BRLC DE, B", {0xED, 0x2C}, config);
    // MUL D, E
    ASSERT_CODE_WITH_OPTS("MUL D, E", {0xED, 0x30}, config);
    // ADD rr, A
    ASSERT_CODE_WITH_OPTS("ADD HL, A", {0xED, 0x31}, config);
    ASSERT_CODE_WITH_OPTS("ADD DE, A", {0xED, 0x32}, config);
    ASSERT_CODE_WITH_OPTS("ADD BC, A", {0xED, 0x33}, config);
    // ADD rr, nn
    ASSERT_CODE_WITH_OPTS("ADD HL, 0x1234", {0xED, 0x34, 0x34, 0x12}, config);
    ASSERT_CODE_WITH_OPTS("ADD DE, 0x1234", {0xED, 0x35, 0x34, 0x12}, config);
    ASSERT_CODE_WITH_OPTS("ADD BC, 0x1234", {0xED, 0x36, 0x34, 0x12}, config);
    // PUSH nn (Big Endian)
    ASSERT_CODE_WITH_OPTS("PUSH 0x1234", {0xED, 0x8A, 0x12, 0x34}, config);
    // OUTINB
    ASSERT_CODE_WITH_OPTS("OUTINB", {0xED, 0x90}, config);
    // NEXTREG n, n
    ASSERT_CODE_WITH_OPTS("NEXTREG 0x10, 0x20", {0xED, 0x91, 0x10, 0x20}, config);
    // NEXTREG n, A
    ASSERT_CODE_WITH_OPTS("NEXTREG 0x10, A", {0xED, 0x92, 0x10}, config);
    // PIXELAD
    ASSERT_CODE_WITH_OPTS("PIXELAD", {0xED, 0x94}, config);
    // PIXELDN
    ASSERT_CODE_WITH_OPTS("PIXELDN", {0xED, 0x93}, config);
    // SETAE
    ASSERT_CODE_WITH_OPTS("SETAE", {0xED, 0x95}, config);
    // JP (C)
    ASSERT_CODE_WITH_OPTS("JP (C)", {0xED, 0x98}, config);
    // LDIX
    ASSERT_CODE_WITH_OPTS("LDIX", {0xED, 0xA4}, config);
    // LDWS
    ASSERT_CODE_WITH_OPTS("LDWS", {0xED, 0xA5}, config);
    // LDDX
    ASSERT_CODE_WITH_OPTS("LDDX", {0xED, 0xAC}, config);
    // LDIRX
    ASSERT_CODE_WITH_OPTS("LDIRX", {0xED, 0xB4}, config);
    // LDIRSCALE
    ASSERT_CODE_WITH_OPTS("LDIRSCALE", {0xED, 0xB6}, config);
    // LDPIRX
    ASSERT_CODE_WITH_OPTS("LDPIRX", {0xED, 0xB7}, config);
    // LDDRX
    ASSERT_CODE_WITH_OPTS("LDDRX", {0xED, 0xBC}, config);
    // TEST n
    ASSERT_CODE_WITH_OPTS("TEST 0xAA", {0xED, 0x27, 0xAA}, config);
}

TEST_CASE(Z80NInstructionsDisabled) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = false;

    ASSERT_CODE_WITH_OPTS("SWAPNIB", {}, config);
    ASSERT_CODE_WITH_OPTS("MIRROR", {}, config);
    ASSERT_CODE_WITH_OPTS("OUTINB", {}, config);
    ASSERT_CODE_WITH_OPTS("PIXELAD", {}, config);
    ASSERT_CODE_WITH_OPTS("PIXELDN", {}, config);
    ASSERT_CODE_WITH_OPTS("SETAE", {}, config);
    ASSERT_CODE_WITH_OPTS("LDIX", {}, config);
    ASSERT_CODE_WITH_OPTS("LDWS", {}, config);
    ASSERT_CODE_WITH_OPTS("LDDX", {}, config);
    ASSERT_CODE_WITH_OPTS("LDIRX", {}, config);
    ASSERT_CODE_WITH_OPTS("LDIRSCALE", {}, config);
    ASSERT_CODE_WITH_OPTS("LDPIRX", {}, config);
    ASSERT_CODE_WITH_OPTS("LDDRX", {}, config);

    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("TEST 0xAA", config, "Unknown mnemonic: 0XAA");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("BSLA DE, B", config, "Unknown mnemonic: DE,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("BSRA DE, B", config, "Unknown mnemonic: DE,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("BSRL DE, B", config, "Unknown mnemonic: DE,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("BSRF DE, B", config, "Unknown mnemonic: DE,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("BRLC DE, B", config, "Unknown mnemonic: DE,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("MUL D, E", config, "Unknown mnemonic: D,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD HL, A", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD DE, A", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD BC, A", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD HL, 0x1234", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD DE, 0x1234", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ADD BC, 0x1234", config, "Invalid instruction or operands for mnemonic: ADD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("PUSH 0x1234", config, "Invalid instruction or operands for mnemonic: PUSH");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("NEXTREG 0x10, 0x20", config, "Unknown mnemonic: 0X10,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("NEXTREG 0x10, A", config, "Unknown mnemonic: 0X10,");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("JP (C)", config, "Invalid instruction or operands for mnemonic: JP");
}

TEST_CASE(IndexedRegisterParts) {
    const char* regs[] = {"B", "C", "D", "E", "A"}; // H and L are special

    // LD r, IXH/L and LD r, IYH/L
    for (int i = 0; i < 5; ++i) { // B, C, D, E, A
        uint8_t reg_code = (i < 4) ? i : 7; // B=0, C=1, D=2, E=3, A=7
        // LD r, IXH is like LD r, H
        ASSERT_CODE("LD " + std::string(regs[i]) + ", IXH", {0xDD, (uint8_t)(0x40 | (reg_code << 3) | 4)});
        // LD r, IXL is like LD r, L
        ASSERT_CODE("LD " + std::string(regs[i]) + ", IXL", {0xDD, (uint8_t)(0x40 | (reg_code << 3) | 5)});
        // LD r, IYH is like LD r, H
        ASSERT_CODE("LD " + std::string(regs[i]) + ", IYH", {0xFD, (uint8_t)(0x40 | (reg_code << 3) | 4)});
        // LD r, IYL is like LD r, L
        ASSERT_CODE("LD " + std::string(regs[i]) + ", IYL", {0xFD, (uint8_t)(0x40 | (reg_code << 3) | 5)});
    }

    // LD IXH/L, r and LD IYH/L, r
    for (int i = 0; i < 5; ++i) { // B, C, D, E, A
        uint8_t reg_code = (i < 4) ? i : 7; // B=0, C=1, D=2, E=3, A=7
        // LD IXH, r is like LD H, r
        ASSERT_CODE("LD IXH, " + std::string(regs[i]), {0xDD, (uint8_t)(0x60 | reg_code)});
        // LD IXL, r is like LD L, r
        ASSERT_CODE("LD IXL, " + std::string(regs[i]), {0xDD, (uint8_t)(0x68 | reg_code)});
        // LD IYH, r is like LD H, r
        ASSERT_CODE("LD IYH, " + std::string(regs[i]), {0xFD, (uint8_t)(0x60 | reg_code)});
        // LD IYL, r is like LD L, r
        ASSERT_CODE("LD IYL, " + std::string(regs[i]), {0xFD, (uint8_t)(0x68 | reg_code)});
    }

    // LD IXH/L, n and LD IYH/L, n
    TEST_IMMEDIATE_8BIT("LD IXH, {}", {0xDD, 0x26});
    TEST_IMMEDIATE_8BIT("LD IXL, {}", {0xDD, 0x2E});
    TEST_IMMEDIATE_8BIT("LD IYH, {}", {0xFD, 0x26});
    TEST_IMMEDIATE_8BIT("LD IYL, {}", {0xFD, 0x2E});

    // INC/DEC IXH/L/IYH/L
    ASSERT_CODE("INC IXH", {0xDD, 0x24});
    ASSERT_CODE("DEC IXH", {0xDD, 0x25});
    ASSERT_CODE("INC IXL", {0xDD, 0x2C});
    ASSERT_CODE("DEC IXL", {0xDD, 0x2D});
    ASSERT_CODE("INC IYH", {0xFD, 0x24});
    ASSERT_CODE("DEC IYH", {0xFD, 0x25});
    ASSERT_CODE("INC IYL", {0xFD, 0x2C});
    ASSERT_CODE("DEC IYL", {0xFD, 0x2D});

    // Arithmetic and Logic
    const char* alu_mnemonics[] = {"ADD", "ADC", "SUB", "SBC", "AND", "XOR", "OR", "CP"};
    for (int i = 0; i < 8; ++i) {
        uint8_t base_opcode = 0x80 + (i * 8);
        std::string mnemonic = alu_mnemonics[i];
        // vs IX parts
        ASSERT_CODE(mnemonic + " A, IXH", {0xDD, (uint8_t)(base_opcode + 4)});
        ASSERT_CODE(mnemonic + " A, IXL", {0xDD, (uint8_t)(base_opcode + 5)});
        // vs IY parts
        ASSERT_CODE(mnemonic + " A, IYH", {0xFD, (uint8_t)(base_opcode + 4)});
        ASSERT_CODE(mnemonic + " A, IYL", {0xFD, (uint8_t)(base_opcode + 5)});
    }
}

TEST_CASE(RelativeJumpBoundaries) {
    // JR tests
    // Helper to test code with ORG directive
    auto assert_org_code = [](const std::string& asm_code, uint16_t org_addr, const std::vector<uint8_t>& expected_bytes) {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", asm_code);
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
        assembler.compile("main.asm");
        bool mismatch = false;
        for (size_t i = 0; i < expected_bytes.size(); ++i) {
            if (bus.peek(org_addr + i) != expected_bytes[i]) {
                mismatch = true;
                break;
            }
        }
        assert(!mismatch && "Byte mismatch in assert_org_code");
    };
    assert_org_code("ORG 0x100\nJR 0x181", 0x100, {0x18, 0x7F}); // Max positive jump: 0x181 - (0x100 + 2) = 127
    assert_org_code("ORG 0x100\nJR 0x100", 0x100, {0x18, 0xFE}); // Jump to self: 0x100 - (0x100 + 2) = -2
    assert_org_code("ORG 0x180\nJR 0x102", 0x180, {0x18, 0x80}); // Max negative jump: 0x102 - (0x180 + 2) = -128

    // DJNZ tests
    assert_org_code("ORG 0x100\nDJNZ 0x181", 0x100, {0x10, 0x7F}); // Max positive jump
    assert_org_code("ORG 0x180\nDJNZ 0x102", 0x180, {0x10, 0x80}); // Max negative jump

    // Out of range tests
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x100\nJR 0x182", "JR jump target out of range. Offset: 128"); // offset = 128, out of range
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG 0x180\nJR 0x101", "JR jump target out of range. Offset: -129"); // offset = -129, out of range
}

TEST_CASE(RegisterCaseInsensitivity) {
    // 8-bit registers
    ASSERT_CODE("LD a, 10", {0x3E, 0x0A});
    ASSERT_CODE("ld b, 20", {0x06, 0x14});
    ASSERT_CODE("Ld c, 30", {0x0E, 0x1E});

    // 16-bit registers
    ASSERT_CODE("ld bc, 0x1234", {0x01, 0x34, 0x12});
    ASSERT_CODE("LD de, 0x5678", {0x11, 0x78, 0x56});
    ASSERT_CODE("ld HL, 0x9ABC", {0x21, 0xBC, 0x9A});

    // Special registers
    ASSERT_CODE("push af", {0xF5});
    ASSERT_CODE("pop af", {0xF1});
    ASSERT_CODE("ld sp, 0x0000", {0x31, 0x00, 0x00});
    ASSERT_CODE("ex af, af'", {0x08});

    // Index registers
    ASSERT_CODE("ld ix, 0x1111", {0xDD, 0x21, 0x11, 0x11});
    ASSERT_CODE("ld iy, 0x2222", {0xFD, 0x21, 0x22, 0x22});
    ASSERT_CODE("ld ixh, 0x33", {0xDD, 0x26, 0x33});
    ASSERT_CODE("ld iyl, 0x44", {0xFD, 0x2E, 0x44});

    // Mixed case
    ASSERT_CODE("Ld Bc, 0x1234", {0x01, 0x34, 0x12});
    ASSERT_CODE("lD iX, 0x1234", {0xDD, 0x21, 0x34, 0x12});
}

TEST_CASE(UndocumentedInFWithC) {
    ASSERT_CODE("IN F,(C)", {0xED, 0x70});
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_undocumented = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IN F,(C)", config, "Invalid instruction or operands for mnemonic: IN");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IN (C)", config, "Invalid instruction or operands for mnemonic: IN");
    ASSERT_CODE("OPTION -UNDOC\nOPTION +UNDOC\nIN F,(C)", {0xED, 0x70});
}

TEST_CASE(Undocumented_Bit_Ops_Three_Operands) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_undocumented = true;

    // SET 1, (IX+0), B -> DD CB 00 C8
    ASSERT_CODE_WITH_OPTS("SET 1, (IX+0), B", {0xDD, 0xCB, 0x00, 0xC8}, config);

    // RES 2, (IY+5), C -> FD CB 05 91
    ASSERT_CODE_WITH_OPTS("RES 2, (IY+5), C", {0xFD, 0xCB, 0x05, 0x91}, config);

    // Error case: Bit > 7
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SET 8, (IX+0), B", config, "SET index must be 0-7");
}

TEST_CASE(MixIxIy) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD IXH, IYH", "Cannot mix IX and IY register parts");
}

TEST_CASE(InOutPortCheck) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IN A, (0x100)", "Port for IN instruction must be 8-bit");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("OUT (0x100), A", "Invalid instruction or operands for mnemonic: OUT");
}

TEST_CASE(OutCHl) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("OUT (C), (HL)", "Invalid instruction or operands for mnemonic: OUT");
}

TEST_CASE(BitSetResIndexCheck) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("BIT 8, A", "BIT index must be 0-7");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("SET 8, A", "SET index must be 0-7");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("RES 8, A", "RES index must be 0-7");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("BIT 8, (IX+0)", "BIT bit index must be 0-7");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("SET 8, (IX+0)", "SET bit index must be 0-7");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("RES 8, (IX+0)", "RES bit index must be 0-7");
    
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_undocumented = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("SET 8, (IX+0), B", config, "SET index must be 0-7");
}
