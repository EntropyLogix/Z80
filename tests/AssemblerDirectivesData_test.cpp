// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

TEST_CASE(Directives) {
    // DB
    ASSERT_CODE("DB 0x12", {0x12});
    ASSERT_CODE("DB 0x12, 0x34, 0x56", {0x12, 0x34, 0x56});
    ASSERT_CODE("DB 'A'", {0x41});
    ASSERT_CODE("DB \"Hello\"", {0x48, 0x65, 0x6C, 0x6C, 0x6F});
    ASSERT_CODE("DB \"Hi\", 0, '!'", {0x48, 0x69, 0x00, 0x21});

    // DW
    ASSERT_CODE("DW 0x1234", {0x34, 0x12});
    ASSERT_CODE("DW 0x1234, 0x5678", {0x34, 0x12, 0x78, 0x56});
    ASSERT_CODE("DW 'a'", {0x61, 0x00});

    // DS
    ASSERT_CODE("DS 5", {0x00, 0x00, 0x00, 0x00, 0x00});
    ASSERT_CODE("DS 3, 0xFF", {0xFF, 0xFF, 0xFF});

    // Aliases
    ASSERT_CODE("DEFB 0x12, 0x34", {0x12, 0x34});
    ASSERT_CODE("DEFW 0xABCD", {0xCD, 0xAB});
    ASSERT_CODE("DEFS 4", {0x00, 0x00, 0x00, 0x00});
    ASSERT_CODE("DM \"Test\"", {'T', 'e', 's', 't'}); // DM as alias for DB/BYTE
    ASSERT_CODE("DEFM 1, 2, 3", {0x01, 0x02, 0x03}); // DEFM as alias for DB
    ASSERT_CODE("DEFM \"String\"", {'S', 't', 'r', 'i', 'n', 'g'});
    ASSERT_CODE("DEFM \"RN\",'D'+$80", {'R', 'N', 'D'+0x80});

    // More complex cases
    ASSERT_CODE("DB 1+2, 10-3", {0x03, 0x07});
    ASSERT_CODE("DB 'A'+1", {0x42});
    ASSERT_CODE(R"(
        VALUE EQU 0x1234
        DW VALUE, VALUE+1
    )", {0x34, 0x12, 0x35, 0x12});
    ASSERT_CODE(R"(
        ORG 0x100
        DW 0x1122, L1
    L1: DW 0x3344
    )", {0x22, 0x11, 0x04, 0x01, 0x44, 0x33});
    ASSERT_CODE("DS 2+2, 5*5", {0x19, 0x19, 0x19, 0x19});
    ASSERT_CODE(R"(
        COUNT EQU 3
        FILL EQU 0xEE
        DS COUNT, FILL
    )", {0xEE, 0xEE, 0xEE});

    // DZ / ASCIZ
    ASSERT_CODE("DZ \"Game Over\"", {'G', 'a', 'm', 'e', ' ', 'O', 'v', 'e', 'r', 0x00});
    ASSERT_CODE("ASCIZ \"Hello\"", {'H', 'e', 'l', 'l', 'o', 0x00});
    ASSERT_CODE("DZ \"Part1\", \", Part2\"", {'P', 'a', 'r', 't', '1', ',', ' ', 'P', 'a', 'r', 't', '2', 0x00});
    ASSERT_CODE("DZ \"Numbers: \", 1, 2, 3", {'N', 'u', 'm', 'b', 'e', 'r', 's', ':', ' ', 1, 2, 3, 0x00});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DZ", "DZ requires at least one argument.");
}

TEST_CASE(HexDirectives) {
    // DH - Define Hex (string literal)
    ASSERT_CODE("DH \"010203\"", {0x01, 0x02, 0x03});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH \"badc0de\"", "Hex string in DH must have an even number of characters: \"badc0de\"");
    ASSERT_CODE("DH \" 12 34 \"", {0x12, 0x34}); // Spaces should be ignored
    ASSERT_CODE("DH \"12\", \"34\"", {0x12, 0x34}); // Multiple arguments
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH \"1\"", "Hex string in DH must have an even number of characters: \"1\""); // Odd number of characters should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH \"123\"", "Hex string in DH must have an even number of characters: \"123\""); // Odd number of characters should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH \"12G3\"", "Invalid hex character in DH: \"g3\""); // Invalid hex character
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH", "DH requires at least one string argument."); // No arguments
    ASSERT_CODE("DEFH \"010203\"", {0x01, 0x02, 0x03}); // DEFH as alias for DH

    // HEX - Define Hex (unquoted)
    ASSERT_CODE("HEX \"010203\"", {0x01, 0x02, 0x03});
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("HEX \"badc0de\"", "Hex string in HEX must have an even number of characters: \"badc0de\"");
    ASSERT_CODE("HEX \"12\", \"34\"", {0x12, 0x34}); // Commas should be ignored
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("HEX \"1\"", "Hex string in HEX must have an even number of characters: \"1\""); // Odd number of characters
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("HEX \"123\"", "Hex string in HEX must have an even number of characters: \"123\""); // Odd number of characters
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("HEX \"12G3\"", "Invalid hex character in HEX"); // Invalid hex character
    ASSERT_CODE("HEX \"12\", \"34\"\n NOP", {0x12, 0x34, 0x00}); // Should not consume next line
}

TEST_CASE(Comments) {
    // Test single-line semicolon comments
    ASSERT_CODE("LD A, 5 ; This is a comment", {0x3E, 0x05});
    ASSERT_CODE("; ENTIRE LINE COMMENT\nLD B, 10", {0x06, 0x0A});

    // Test multi-line block comments
    ASSERT_CODE(R"(
        LD A, 1       /* Start comment
        LD B, 2       This is all commented out
        LD C, 3       */ LD D, 4
    )", {0x3E, 0x01, 0x16, 0x04});

    // Test unterminated block comment
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LD A, 1 /* This comment is not closed", "Unterminated block comment");

    // Test C++ style comments
    ASSERT_CODE("LD A, 5 // This is a C++ style comment", {0x3E, 0x05});
    ASSERT_CODE("// ENTIRE LINE COMMENT\nLD B, 10", {0x06, 0x0A});

    // Test empty comments
    ASSERT_CODE("LD A, 1 ;", {0x3E, 0x01});
    ASSERT_CODE("LD B, 2 //", {0x06, 0x02});
    ASSERT_CODE("LD C, 3 /**/", {0x0E, 0x03});

    // Test mixed comments
    ASSERT_CODE(R"(
        LD A, 1 ; Semicolon /* Block inside */ // C++ style inside
        LD B, 2 // C++ style ; Semicolon inside
    )", {0x3E, 0x01, 0x06, 0x02});

    // Test comment markers inside strings (should be ignored)
    ASSERT_CODE(R"(DB "This is not a ; comment")",
                {0x54, 0x68, 0x69, 0x73, 0x20, 0x69, 0x73, 0x20, 0x6E, 0x6F, 0x74, 0x20, 0x61, 0x20, 0x3B, 0x20, 0x63, 0x6F, 0x6D, 0x6D, 0x65, 0x6E, 0x74});
    // Single quotes can now be used for strings too.
    ASSERT_CODE("DB 'This is not a /* comment */'",
                {0x54, 0x68, 0x69, 0x73, 0x20, 0x69, 0x73, 0x20, 0x6E, 0x6F, 0x74, 0x20, 0x61, 0x20, 0x2F, 0x2A, 0x20, 0x63, 0x6F, 0x6D, 0x6D, 0x65, 0x6E, 0x74, 0x20, 0x2A, 0x2F});
    ASSERT_CODE(R"(DB "Nor is this a // comment")",
                {0x4E, 0x6F, 0x72, 0x20, 0x69, 0x73, 0x20, 0x74, 0x68, 0x69, 0x73, 0x20, 0x61, 0x20, 0x2F, 0x2F, 0x20, 0x63, 0x6F, 0x6D, 0x6D, 0x65, 0x6E, 0x74});
    ASSERT_CODE(R"(DB "A string with a /* block comment", 10, "and another one with a ; semicolon")",
                {0x41, 0x20, 0x73, 0x74, 0x72, 0x69, 0x6E, 0x67, 0x20, 0x77, 0x69, 0x74, 0x68, 0x20, 0x61, 0x20, 0x2F, 0x2A, 0x20, 0x62, 0x6C, 0x6F, 0x63, 0x6B, 0x20, 0x63, 0x6F, 0x6D, 0x6D, 0x65, 0x6E, 0x74,
                 0x0A,
                 0x61, 0x6E, 0x64, 0x20, 0x61, 0x6E, 0x6F, 0x74, 0x68, 0x65, 0x72, 0x20, 0x6F, 0x6E, 0x65, 0x20, 0x77, 0x69, 0x74, 0x68, 0x20, 0x61, 0x20, 0x3B, 0x20, 0x73, 0x65, 0x6D, 0x69, 0x63, 0x6F, 0x6C, 0x6F, 0x6E});
}

TEST_CASE(CommentOptions) {
    Z80::Assembler<Z80::StandardBus>::Config config;

    // 1. Test: Comments completely disabled
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.enabled = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 ; This is a comment", config, "Invalid character in expression: ;"); // Semicolon comment should be treated as code
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 /* This is a block comment */", config, "Invalid expression syntax for binary operator."); // Block comment should be treated as code
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 // This is a cpp comment", config, "Invalid expression syntax for binary operator."); // C++ style comment should be treated as code
    ASSERT_CODE_WITH_OPTS("LD A, 5", {0x3E, 0x05}, config); // Regular instruction without comments should pass

    // 2. Semicolon comments disabled, block comments disabled (even if comments.enabled is true)
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_semicolon = false;
    config.comments.allow_block = false;
    config.comments.allow_cpp_style = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 ; This is a comment", config, "Invalid character in expression: ;");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 // This is a cpp comment", config, "Invalid expression syntax for binary operator.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 /* This is a block comment */", config, "Invalid expression syntax for binary operator.");
    ASSERT_CODE_WITH_OPTS("LD A, 5", {0x3E, 0x05}, config);

    // 3. Test: Only semicolon comments allowed
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_semicolon = true;
    config.comments.allow_block = false;
    config.comments.allow_cpp_style = false;
    ASSERT_CODE_WITH_OPTS("LD A, 5 ; This is a comment", {0x3E, 0x05}, config); // Semicolon comment should pass
    ASSERT_CODE_WITH_OPTS("; ENTIRE LINE COMMENT\nLD B, 10", {0x06, 0x0A}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 /* This is a block comment */", config, "Invalid expression syntax for binary operator."); // Block comment should fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 // This is a cpp comment", config, "Invalid expression syntax for binary operator."); // C++ style comment should fail

    // 4. Test: Only block comments allowed
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_semicolon = false;
    config.comments.allow_cpp_style = false;
    config.comments.allow_block = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 ; This is a comment", config, "Invalid character in expression: ;"); // Semicolon should be invalid
    // Block comments should NOT allow multiple instructions on one line.
    // The parser should fail because it sees "LD A, 1 LD B, 2" after comment removal.
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1/* comment */LD B, 2", config, "Invalid instruction or operands for mnemonic: LD");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1/**/LD B, 2", config, "Invalid instruction or operands for mnemonic: LD");
    // However, a block comment that consumes the rest of the line is valid.
    ASSERT_CODE_WITH_OPTS("LD A, 1 /* comment */", {0x3E, 0x01}, config);
    // And multi-line block comments are also valid.
    ASSERT_CODE_WITH_OPTS("LD A, 1\n/* comment */\nLD B, 2", {0x3E, 0x01, 0x06, 0x02}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 // This is a cpp comment", config, "Invalid expression syntax for binary operator."); // C++ style should be invalid

    // 5. Test: Only C++ style comments allowed
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_semicolon = false;
    config.comments.allow_block = false;
    config.comments.allow_cpp_style = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 ; This is a comment", config, "Invalid character in expression: ;");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 5 /* This is a block comment */", config, "Invalid expression syntax for binary operator.");
    ASSERT_CODE_WITH_OPTS("LD A, 5 // This is a cpp comment", {0x3E, 0x05}, config);
    ASSERT_CODE_WITH_OPTS("// ENTIRE LINE COMMENT\nLD B, 10", {0x06, 0x0A}, config);

    // 6. Test: Default behavior (all comment types allowed)
    config = Z80::Assembler<Z80::StandardBus>::get_default_config(); // Default has all enabled
    ASSERT_CODE_WITH_OPTS("LD A, 5 ; This is a comment", {0x3E, 0x05}, config);
    ASSERT_CODE_WITH_OPTS("LD A, 6 // This is a cpp comment", {0x3E, 0x06}, config);
    // This should fail as it's two instructions on one line after comment removal.
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1/* Start comment */LD B, 2", config, "Invalid instruction or operands for mnemonic: LD");
    ASSERT_CODE_WITH_OPTS(R"(
        LD A, 1       /* Start comment
        LD B, 2       This is all commented out
        LD C, 3       */ LD D, 4 ; Another comment // And another one
    )", {0x3E, 0x01, 0x16, 0x04}, config); // Only LD A, 1 and LD D, 4 should be assembled

    // 7. Test: Unterminated block comment (should always fail if allow_block is true)
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_block = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1 /* This comment is not closed", config, "Unterminated block comment");

    // 8. Test: Block comment with no content
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_block = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("LD A, 1/**/LD B, 2", config, "Invalid instruction or operands for mnemonic: LD");

    // 9. Test: Block comment spanning multiple lines
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.comments.allow_block = true;
    ASSERT_CODE_WITH_OPTS(R"(
        LD A, 1
        /*
        This is a multi-line comment.
        */
        LD B, 2
    )", {0x3E, 0x01, 0x06, 0x02}, config);
}

TEST_CASE(SemicolonInString) {
    // Test semicolon inside a string literal
    // CP ";"          ; }
    // Should be parsed as CP 0x3B (ASCII for ';')
    // The second semicolon starts a comment.
    ASSERT_CODE("CP \";\"          ; }", {0xFE, 0x3B});
}

TEST_CASE(IncludeDirective_Basic) {
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "LD A, 5\nINCLUDE \"included.asm\"\nADD A, B");
    file_provider.add_source("included.asm", "LD B, 10\n");

    Z80::StandardBus bus;
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    assembler.compile("main.asm");

    std::vector<uint8_t> expected = {0x3E, 0x05, 0x06, 0x0A, 0x80};
    auto blocks = assembler.get_blocks();
    size_t total_size = 0;
    for(const auto& b : blocks) total_size += b.size;
    
    assert(total_size == expected.size());
    bool mismatch = false;
    for(size_t i = 0; i < expected.size(); ++i) {
        if (bus.peek(i) != expected[i]) mismatch = true;
    }
    assert(!mismatch && "Basic include failed");
    tests_passed++;
}

TEST_CASE(IncludeDirective_Nested) {
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "INCLUDE \"level1.asm\"");
    file_provider.add_source("level1.asm", "LD A, 1\nINCLUDE \"level2.asm\"");
    file_provider.add_source("level2.asm", "LD B, 2\n");

    Z80::StandardBus bus;
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    assembler.compile("main.asm");

    std::vector<uint8_t> expected = {0x3E, 0x01, 0x06, 0x02};
    auto blocks = assembler.get_blocks();
    size_t total_size = 0;
    for(const auto& b : blocks) total_size += b.size;

    assert(total_size == expected.size());
    bool mismatch = false;
    for(size_t i = 0; i < expected.size(); ++i) {
        if (bus.peek(i) != expected[i]) mismatch = true;
    }
    assert(!mismatch && "Nested include failed");
    tests_passed++;
}

struct IncludeCompileResult {
    bool success = false;
    std::string error;
    std::vector<uint8_t> bytes;
};

static IncludeCompileResult compile_with_sources(const std::map<std::string, std::string>& sources, const std::string& main_file) {
    MockFileProvider file_provider;
    for (const auto& source : sources)
        file_provider.add_source(source.first, source.second);
    Z80::StandardBus bus;
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    IncludeCompileResult result;
    try {
        assembler.compile(main_file, 0x0000);
        result.success = true;
    } catch (const std::runtime_error& e) {
        result.error = e.what();
        return result;
    }
    for (const auto& block : assembler.get_blocks())
        for (size_t i = 0; i < block.size; ++i)
            result.bytes.push_back(bus.peek(static_cast<uint16_t>(block.start_address + i)));
    return result;
}

static const char* const guarded_library = "IFNDEF LIB\nLIB EQU 1\nDB 0x11\nENDIF\n";

TEST_CASE(IncludeDirective_CircularDependency) {
    auto through_other_file = compile_with_sources({{"a.asm", "INCLUDE \"b.asm\""}, {"b.asm", "INCLUDE \"a.asm\""}}, "a.asm");
    CHECK_TEST(!through_other_file.success && through_other_file.error.find("Circular or duplicate include detected: a.asm") != std::string::npos, "file including itself through another file is a circular include");
    auto directly = compile_with_sources({{"a.asm", "NOP\nINCLUDE \"a.asm\""}}, "a.asm");
    CHECK_TEST(!directly.success && directly.error.find("Circular or duplicate include detected: a.asm") != std::string::npos, "file including itself directly is a circular include");
    auto closed_then_loop = compile_with_sources({{"main.asm", "INCLUDE \"lib.inc\"\nINCLUDE \"loop.asm\""}, {"lib.inc", guarded_library}, {"loop.asm", "INCLUDE \"lib.inc\"\nINCLUDE \"loop.asm\""}}, "main.asm");
    CHECK_TEST(!closed_then_loop.success && closed_then_loop.error.find("Circular or duplicate include detected: loop.asm") != std::string::npos, "loop is detected after a closed file was included again");
}

TEST_CASE(IncludeDirective_SameFileTwice) {
    auto guarded_directly = compile_with_sources({{"main.asm", "INCLUDE \"lib.inc\"\nINCLUDE \"lib.inc\"\nDB 0x22"}, {"lib.inc", guarded_library}}, "main.asm");
    CHECK_TEST(guarded_directly.success && guarded_directly.bytes == std::vector<uint8_t>{0x11, 0x22}, "guarded file included twice directly gives its code once");
    auto guarded_through_other_file = compile_with_sources({{"main.asm", "INCLUDE \"lib.inc\"\nINCLUDE \"other.asm\"\nDB 0x22"}, {"other.asm", "INCLUDE \"lib.inc\"\nDB 0x33"}, {"lib.inc", guarded_library}}, "main.asm");
    CHECK_TEST(guarded_through_other_file.success && guarded_through_other_file.bytes == std::vector<uint8_t>{0x11, 0x33, 0x22}, "guarded file included directly and through another file gives its code once");
    auto unguarded = compile_with_sources({{"main.asm", "INCLUDE \"data.inc\"\nINCLUDE \"data.inc\""}, {"data.inc", "DB 0x44\n"}}, "main.asm");
    CHECK_TEST(unguarded.success && unguarded.bytes == std::vector<uint8_t>{0x44, 0x44}, "file without a guard included twice gives its code twice");
}

TEST_CASE(IncludeDirective_GuardedMacroAndStructureTwice) {
    const std::string library =
        "IFNDEF LIB\n"
        "LIB EQU 1\n"
        "PUT MACRO value\n"
        "DB {value}\n"
        "ENDM\n"
        "Pt STRUCT\n"
        "x BYTE 0x07\n"
        "Pt ENDS\n"
        "ENDIF\n";
    auto result = compile_with_sources({
        {"main.asm", "INCLUDE \"lib.inc\"\nINCLUDE \"other.asm\"\nINCLUDE \"lib.inc\"\nPUT 0x22\npoint Pt"},
        {"other.asm", "INCLUDE \"lib.inc\"\nPUT 0x33"},
        {"lib.inc", library}}, "main.asm");
    CHECK_TEST(result.success, "guarded file with MACRO and STRUCT included three times compiles: " + result.error);
    CHECK_TEST(result.bytes == std::vector<uint8_t>{0x33, 0x22, 0x07}, "guarded MACRO and STRUCT are defined once and usable");
}

TEST_CASE(IncbinDirective) {
    // Basic INCBIN
    {
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", "ORG 0x100\nINCBIN \"data.bin\"\nNOP");
        file_provider.add_binary_source("data.bin", {0xDE, 0xAD, 0xBE, 0xEF});
        Z80::StandardBus bus;
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
        bool success = assembler.compile("main.asm");
        assert(success);

        std::vector<uint8_t> expected = {0xDE, 0xAD, 0xBE, 0xEF, 0x00};
        auto blocks = assembler.get_blocks();
        size_t total_size = 0;
        for(const auto& b : blocks) total_size += b.size;

        assert(!blocks.empty() && blocks[0].start_address == 0x100 && total_size == expected.size());
        for(size_t i = 0; i < expected.size(); ++i) {
            if (bus.peek(0x100 + i) != expected[i]) {
                 assert(false && "Byte mismatch in basic INCBIN test");
            }
        }
        tests_passed++;
    }

    // INCBIN with labels
    {
        MockFileProvider file_provider;
        file_provider.add_source("main.asm", R"(
            ORG 0x8000
            LD HL, SPRITE_DATA
            JP END_LABEL
        SPRITE_DATA:
            INCBIN "sprite.dat"
        END_LABEL:
            NOP
        )");
        file_provider.add_binary_source("sprite.dat", {0xFF, 0x81, 0x81, 0xFF});
        Z80::StandardBus bus;
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
        bool success = assembler.compile("main.asm");
        assert(success);
        auto symbols = assembler.get_symbols();
        assert(symbols["SPRITE_DATA"].value == 0x8006);
        assert(symbols["END_LABEL"].value == 0x800A);
        tests_passed++;
    }

    // INCBIN disabled in options
    {
        Z80::Assembler<Z80::StandardBus>::Config config;
        config.directives.allow_incbin = false;
        MockFileProvider file_provider;
        file_provider.add_binary_source("data.bin", {0x01, 0x02});
        ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("INCBIN \"data.bin\"", config, "Invalid instruction or operands for mnemonic: INCBIN");
    }
}

TEST_CASE(DirectiveOptions) {
    Z80::Assembler<Z80::StandardBus>::Config config;

    // 1. Test directives.enabled = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.enabled = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE EQU 10", config, "Unknown mnemonic: VALUE");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ORG 0x100", config, "Invalid instruction or operands for mnemonic: ORG");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DB 1", config, "Invalid instruction or operands for mnemonic: DB");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IF 1\nENDIF", config, "Invalid instruction or operands for mnemonic: IF");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ALIGN 4", config, "Invalid instruction or operands for mnemonic: ALIGN");

    // 2. Test directives.constants.enabled = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.constants.enabled = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE EQU 10", config, "Unknown mnemonic: VALUE");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE SET 10", config, "Unknown mnemonic: VALUE");
    ASSERT_CODE_WITH_OPTS("ORG 0x100\nNOP", {0x00}, config); // Other directives should work

    // 3. Test directives.constants.allow_equ = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.constants.allow_equ = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE EQU 10", config, "Unknown mnemonic: VALUE");
    ASSERT_CODE_WITH_OPTS("VALUE SET 10\nLD A, VALUE", {0x3E, 10}, config);

    // 4. Test directives.constants.allow_set = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.constants.allow_set = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("VALUE SET 10", config, "Unknown mnemonic: VALUE");
    ASSERT_CODE_WITH_OPTS("VALUE EQU 10\nLD A, VALUE", {0x3E, 10}, config);

    // 5. Test directives.allow_org = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_org = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ORG 0x100", config, "Invalid instruction or operands for mnemonic: ORG");

    // 6. Test directives.allow_align = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_align = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("ALIGN 4", config, "Invalid instruction or operands for mnemonic: ALIGN");

    // 7. Test directives.allow_data_definitions = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_data_definitions = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DB 1", config, "Invalid instruction or operands for mnemonic: DB");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DW 1", config, "Invalid instruction or operands for mnemonic: DW");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DS 1", config, "Invalid instruction or operands for mnemonic: DS");

    // 8. Test directives.allow_includes = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_includes = false;
    MockFileProvider file_provider_no_include;
    file_provider_no_include.add_source("main.asm", "INCLUDE \"other.asm\"");
    file_provider_no_include.add_source("other.asm", "NOP");
    Z80::StandardBus bus_no_include;
    Z80::Assembler<Z80::StandardBus> assembler_no_include(&bus_no_include, &file_provider_no_include, config);
    try {
        assembler_no_include.compile("main.asm");
        tests_failed++;
        std::cerr << "Assertion failed: INCLUDE should have failed but didn't.\n";
    } catch (const std::runtime_error&) {
        tests_passed++; // Expected to fail
    }

    // 9. Test directives.allow_conditional_compilation = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_conditionals = false;
    try {
        ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IF 1\nNOP\nENDIF", config, "Invalid instruction or operands for mnemonic: IF");
    } catch (const std::exception& e) {
        // This is expected. The test macro doesn't propagate the exception, so we catch it here.
    }
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IFDEF SYMBOL\nNOP\nENDIF", config, "Invalid instruction or operands for mnemonic: IFDEF");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("IFNDEF SYMBOL\nNOP\nENDIF", config, "Invalid instruction or operands for mnemonic: IFNDEF");

    // 10. Test directives.allow_rept_endr = false (already tested in its own case, but good for completeness)
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_repeat = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("REPT 2\nNOP\nENDR", config, "Invalid instruction or operands for mnemonic: REPT");

    // 10. Test that disabling conditional compilation doesn't affect other directives
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_conditionals = false;
    ASSERT_CODE_WITH_OPTS(R"(
        VALUE EQU 10
        LD A, VALUE
        DB 0xFF
    )", {0x3E, 10, 0xFF}, config);

    // 11. Test directives.allow_phase = false
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_phase = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("PHASE 0x8000", config, "Invalid instruction or operands for mnemonic: PHASE");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DEPHASE", config, "Invalid instruction or operands for mnemonic: DEPHASE");

    // 12. Test directives.allow_phase = true (default)
    config = Z80::Assembler<Z80::StandardBus>::get_default_config();
    config.directives.allow_phase = true; // Explicitly set for clarity
    ASSERT_CODE_WITH_OPTS(R"(
        PHASE 0x8000
        NOP
    )", {0x00}, config);
}

TEST_CASE(DgDirective) {
    // Test 1: Basic 8-bit definition with '1' and '0'
    ASSERT_CODE("DG \"11110000\"", {0xF0});

    // Test 2: Alternative characters for 0 and 1
    ASSERT_CODE("DG \"XXXX....\"", {0xF0});
    ASSERT_CODE("DG \"____----\"", {0x00});
    ASSERT_CODE("DG \"1_1.1-1.\"", {0b10101010}); // 0xAA

    // Test 3: Multi-byte definition
    ASSERT_CODE("DG \"1111000010101010\"", {0xF0, 0xAA});

    // Test 4: Definition with spaces
    ASSERT_CODE("DG \"1111 0000\"", {0xF0});
    ASSERT_CODE("DG \"11 11 00 00\"", {0xF0});

    // Test 5: Multiple string arguments
    ASSERT_CODE("DG \"11110000\", \"10101010\"", {0xF0, 0xAA});

    // Test 6: Alias DEFG
    ASSERT_CODE("DEFG \"00001111\"", {0x0F});

    // Test 7: Error cases
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DG \"1010101\"", "Bit stream data for DG must be in multiples of 8. Total bits: 7"); // Not a multiple of 8 bits
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DG 123", "DG directive requires a string literal operand."); // Not a string literal
}

TEST_CASE(NewDirectives_D24_DC_DEFD) {
    // D24 - 24-bit integer (3 bytes)
    ASSERT_CODE("D24 0x123456", {0x56, 0x34, 0x12});
    ASSERT_CODE("D24 0xAABBCC, 0x112233", {0xCC, 0xBB, 0xAA, 0x33, 0x22, 0x11});

    // DEFD - 32-bit integer (4 bytes), alias for DD/DWORD
    ASSERT_CODE("DEFD 0x12345678", {0x78, 0x56, 0x34, 0x12});
    ASSERT_CODE("DEFD 0xAABBCCDD, 0x11223344", {0xDD, 0xCC, 0xBB, 0xAA, 0x44, 0x33, 0x22, 0x11});
    ASSERT_CODE("DD 0x12345678", {0x78, 0x56, 0x34, 0x12}); // Verify DD still works
    ASSERT_CODE("DWORD 0x12345678", {0x78, 0x56, 0x34, 0x12}); // Verify DWORD still works

    // DC - String with last character having bit 7 set
    // "A" -> 'A' | 0x80 = 0x41 | 0x80 = 0xC1
    ASSERT_CODE("DC \"A\"", {0xC1});
    // "AB" -> 'A', 'B' | 0x80 = 0x41, 0x42 | 0x80 = 0x41, 0xC2
    ASSERT_CODE("DC \"AB\"", {0x41, 0xC2});
    // "ZX" -> 'Z', 'X' | 0x80 = 0x5A, 0x58 | 0x80 = 0x5A, 0xD8
    ASSERT_CODE("DC \"ZX\"", {0x5A, 0xD8});
    
    // Multiple strings in DC
    // "A", "B" -> ('A'|0x80), ('B'|0x80) -> 0xC1, 0xC2
    ASSERT_CODE("DC \"A\", \"B\"", {0xC1, 0xC2});
}

TEST_CASE(EndDirective) {
    // Test 1: Basic END directive stops assembly.
    ASSERT_CODE(R"(
        NOP
        END
        HALT ; This should be ignored
    )", {0x00});

    // Test 2: END inside an IF block that is true.
    ASSERT_CODE(R"(
        NOP
        IF 1
            END
        ENDIF
        HALT ; This should be ignored
    )", {0x00});

    // Test 3: END inside an IF block that is false is ignored.
    ASSERT_CODE(R"(
        NOP
        IF 0
            END
        ENDIF
        HALT ; This should be processed
    )", {0x00, 0x76});

    // Test 4: END inside a REPT block.
    // With REPT 0, the block is skipped, and END is not processed.
    ASSERT_CODE(R"(
        NOP
        REPT 0
            END
        ENDR
        HALT ; This should be processed
    )", {0x00, 0x76});

    // With REPT 1, the block is processed once, and END terminates assembly.
    ASSERT_CODE(R"(
        NOP
        REPT 1
            END
        ENDR
        HALT ; This should be ignored
    )", {0x00});

    // Test 4b: Code before END inside a REPT block is executed.
    ASSERT_CODE(R"(
        REPT 2
            NOP ; This should be assembled on the first iteration
            END
        ENDR
        HALT ; This should be ignored
    )", {0x00});

    // Test 5: END inside a macro.
    ASSERT_CODE(R"(
        STOP_MACRO MACRO
            END
        ENDM
        NOP
        STOP_MACRO
        HALT ; This should be ignored
    )", {0x00});

    // Test 6: END inside a macro that is not called.
    ASSERT_CODE(R"(
        STOP_MACRO MACRO
            END
        ENDM
        NOP
        HALT ; This should be processed
    )", {0x00, 0x76});
}

TEST_CASE(CustomDirectives) {
    // Test 1: Add a simple directive without arguments
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        assembler.public_add_custom_directive("FOURTY_TWO", &TestAssembler::fourty_two_handler);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "FOURTY_TWO", {42});
    }

    // Test 2: Add a directive with arguments
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);

        assembler.public_add_custom_directive("FILL", &TestAssembler::fill_handler);

        ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, "FILL 3, 0xAA", {0xAA, 0xAA, 0xAA});
    }

    // Test 3: Attempt to override a built-in directive (should fail)
    {
        Z80::StandardBus bus;
        MockFileProvider file_provider;
        TestAssembler assembler(&bus, &file_provider);
        
        bool threw = false;
        std::string message;
        try {
            assembler.public_add_custom_directive("DB", nullptr);
        } catch (const std::runtime_error& e) {
            threw = true;
            message = e.what();
        }
        CHECK_TEST(threw && message.find("Cannot override built-in directive: DB") != std::string::npos, "Custom directive cannot override built-in");
    }
}

TEST_CASE(OptionDirective) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = true;
    config.compilation.enable_undocumented = true;

    // 1. Basic Enable/Disable Z80N (Instruction with no operands)
    // Enabled: SWAPNIB is instruction (2 bytes)
    ASSERT_CODE_WITH_OPTS(R"(
        SWAPNIB
    )", {0xED, 0x23}, config);

    // Disabled: SWAPNIB is label (0 bytes)
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -Z80N
        SWAPNIB
    )", {}, config);

    // Re-enabled: SWAPNIB is instruction
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -Z80N
        OPTION +Z80N
        SWAPNIB
    )", {0xED, 0x23}, config);

    // 2. Basic Enable/Disable Undocumented (Instruction with operands)
    // Enabled: SLL A is instruction
    ASSERT_CODE_WITH_OPTS(R"(
        SLL A
    )", {0xCB, 0x37}, config);

    // Disabled: SLL is label, A is unknown mnemonic -> Fail
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS(R"(
        OPTION -UNDOC
        SLL A
    )", config, "Unknown mnemonic: A");

    // Re-enabled
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -UNDOC
        OPTION +UNDOC
        SLL A
    )", {0xCB, 0x37}, config);

    // 3. PUSH/POP State
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -Z80N    ; Disable Z80N
        OPTION PUSH     ; Save state (Z80N=Off)
        OPTION +Z80N    ; Enable Z80N
        SWAPNIB         ; OK (Instruction)
        OPTION POP      ; Restore state (Z80N=Off)
        SWAPNIB         ; OK (Label, 0 bytes)
    )", {0xED, 0x23}, config); // Only one SWAPNIB generates code

    // 4. Verify Config overrides OPTION (if config says no, OPTION cannot enable)
    Z80::Assembler<Z80::StandardBus>::Config config_disabled;
    config_disabled.compilation.enable_z80n = false;
    
    // Even with OPTION +Z80N, it should remain disabled because config is false.
    // So SWAPNIB is a label (0 bytes).
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION +Z80N
        SWAPNIB
    )", {}, config_disabled);
}

TEST_CASE(OptionDirectiveErrors) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = true;
    config.compilation.enable_undocumented = true;

    // 1. Invalid parameter
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION INVALID_PARAM", config, "Invalid parameter for OPTION: INVALID_PARAM");

    // 2. POP without matching PUSH
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION POP", config, "OPTION POP without matching PUSH");

    // 3. PUSH mixed with other arguments
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION PUSH +Z80N", config, "OPTION PUSH/POP cannot be mixed with other arguments.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION +Z80N PUSH", config, "OPTION PUSH/POP cannot be mixed with other arguments.");

    // 4. POP mixed with other arguments
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION POP +Z80N", config, "OPTION PUSH/POP cannot be mixed with other arguments.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTION +Z80N POP", config, "OPTION PUSH/POP cannot be mixed with other arguments.");
}

TEST_CASE(OptionDirectiveMultiple) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = true;
    config.compilation.enable_undocumented = true;

    // 1. Disable multiple options in one line
    // SLL A should fail if UNDOC is disabled (A is not a mnemonic)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS(R"(
        OPTION -Z80N -UNDOC
        SLL A
    )", config, "Unknown mnemonic: A");

    // 2. Enable multiple options in one line
    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -Z80N -UNDOC
        OPTION +Z80N +UNDOC
        SWAPNIB
        SLL A
    )", {0xED, 0x23, 0xCB, 0x37}, config);
}

TEST_CASE(OptionDirectiveNestedStack) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.enable_z80n = true;

    ASSERT_CODE_WITH_OPTS(R"(
        OPTION -Z80N    ; Level 0: Z80N=Off
        OPTION PUSH     ; Push Level 0
        OPTION +Z80N    ; Level 1: Z80N=On
        SWAPNIB         ; OK (Instruction)
        OPTION PUSH     ; Push Level 1
        OPTION -Z80N    ; Level 2: Z80N=Off
        SWAPNIB: NOP    ; OK (Label 'SWAPNIB' followed by NOP)
        OPTION POP      ; Pop Level 1 (Z80N=On)
        SWAPNIB         ; OK (Instruction)
        OPTION POP      ; Pop Level 0 (Z80N=Off)
        ; SWAPNIB       ; Would be label here
    )", {0xED, 0x23, 0x00, 0xED, 0x23}, config);
}

TEST_CASE(EscapeSequences) {
    // Test string escapes
    ASSERT_CODE("DB \"\\\"\"", {'"'}); // "\"" -> "
    ASSERT_CODE("DB \"\\\\\"", {'\\'}); // "\\" -> \
    ASSERT_CODE("DB \"\\n\"", {0x0A}); // "\n" -> LF
    ASSERT_CODE("DB \"\\r\"", {0x0D}); // "\r" -> CR
    ASSERT_CODE("DB \"\\t\"", {0x09}); // "\t" -> TAB
    ASSERT_CODE("DB \"\\0\"", {0x00}); // "\0" -> NUL
    
    // Test mixed
    ASSERT_CODE("DB \"A\\nB\"", {'A', 0x0A, 'B'});
    
    // Test char literal escapes
    ASSERT_CODE("LD A, '\\n'", {0x3E, 0x0A});
    ASSERT_CODE("LD A, '\\''", {0x3E, '\''});
    ASSERT_CODE("LD A, '\\\\'", {0x3E, '\\'});
    
    // Test in macro arguments (splitting)
    ASSERT_CODE(R"(
        MY_MACRO MACRO arg1, arg2
            DB {arg1}
            DB {arg2}
        ENDM
        MY_MACRO "A,B", "C\"D"
    )", {'A', ',', 'B', 'C', '"', 'D'});

    ASSERT_CODE("DB \"\\a\"", {0x07});
    ASSERT_CODE("DB \"\\b\"", {0x08});
    ASSERT_CODE("DB \"\\f\"", {0x0C});
    ASSERT_CODE("DB \"\\v\"", {0x0B});
    ASSERT_CODE("DB \"\\?\"", {'\\', '?'});
}

TEST_CASE(EscapeSequencesHex) {
    ASSERT_CODE("DB \"\\x41\"", {0x41}); // 'A'
    ASSERT_CODE("DB \"\\x00\"", {0x00});
    ASSERT_CODE("DB \"\\xFF\"", {0xFF});
    ASSERT_CODE("DB \"\\x1\"", {0x01}); // Single digit
    ASSERT_CODE("DB \"\\x61B\"", {0x61, 'B'}); // 'a', 'B'
    ASSERT_CODE("DB \"\\x\"", {'x'}); // Invalid hex, treat as 'x'
    ASSERT_CODE("DB \"\\xG\"", {'x', 'G'}); // Invalid hex, treat as 'x', 'G'
}

TEST_CASE(BlockGeneration) {
    std::string code = R"(
        ORG 0x1000
        NOP             ; Code (1 byte)
        LD A, 0         ; Code (2 bytes)
        DB 0x11         ; Data (1 byte)
        DS 2            ; Data (2 bytes)
        RET             ; Code (1 byte)
        
        ORG 0x2000
        DW 0x1234       ; Data (2 bytes)
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    bool ok = true;
    if (blocks.size() != 4) { std::cerr << "BlockGeneration: Expected 4 blocks, got " << blocks.size() << "\n"; ok = false; }
    else {
        if (blocks[0].start_address != 0x1000 || blocks[0].size != 3 || !blocks[0].is_code) { std::cerr << "Block 0 mismatch\n"; ok = false; }
        if (blocks[1].start_address != 0x1003 || blocks[1].size != 3 || blocks[1].is_code) { std::cerr << "Block 1 mismatch\n"; ok = false; }
        if (blocks[2].start_address != 0x1006 || blocks[2].size != 1 || !blocks[2].is_code) { std::cerr << "Block 2 mismatch\n"; ok = false; }
        if (blocks[3].start_address != 0x2000 || blocks[3].size != 2 || blocks[3].is_code) { std::cerr << "Block 3 mismatch\n"; ok = false; }
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(BlockGeneration_ComplexAddresses) {
    std::string code = R"(
        ORG START_ADDR
    
    CODE_BLOCK_1:
        LD HL, DATA_BLOCK
        LD A, (DATA_BLOCK)
        
        ORG $ + GAP_SIZE
        
    DATA_BLOCK:
        DB 0xAA, 0xBB
        
        ORG $ + GAP_SIZE
        
    CODE_BLOCK_2:
        HALT
        
    START_ADDR EQU 0x2000
    GAP_SIZE   EQU 0x10
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration_ComplexAddresses compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    bool ok = true;
    if (blocks.size() != 3) { std::cerr << "BlockGeneration_ComplexAddresses: Expected 3 blocks, got " << blocks.size() << "\n"; ok = false; }
    else {
        // Block 1: Code at 0x2000, size 6 (LD HL + LD A)
        if (blocks[0].start_address != 0x2000 || blocks[0].size != 6 || !blocks[0].is_code) { 
            std::cerr << "Block 0 mismatch: Addr=" << std::hex << blocks[0].start_address << " Size=" << std::dec << blocks[0].size << " Code=" << blocks[0].is_code << "\n"; 
            ok = false; 
        }
        // Block 2: Data at 0x2016 (0x2006 + 0x10), size 2 (DB, DB)
        if (blocks[1].start_address != 0x2016 || blocks[1].size != 2 || blocks[1].is_code) { 
            std::cerr << "Block 1 mismatch: Addr=" << std::hex << blocks[1].start_address << " Size=" << std::dec << blocks[1].size << " Code=" << blocks[1].is_code << "\n"; 
            ok = false; 
        }
        // Block 3: Code at 0x2028 (0x2018 + 0x10), size 1 (HALT)
        if (blocks[2].start_address != 0x2028 || blocks[2].size != 1 || !blocks[2].is_code) { 
            std::cerr << "Block 2 mismatch: Addr=" << std::hex << blocks[2].start_address << " Size=" << std::dec << blocks[2].size << " Code=" << blocks[2].is_code << "\n"; 
            ok = false; 
        }
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(BlockGeneration_MixedTypes) {
    std::string code = R"(
        ORG 0x1000
        NOP             ; Code (1 byte)
        DB 0x11         ; Data (1 byte)
        LD A, 0         ; Code (2 bytes)
        DW 0x1234       ; Data (2 bytes)
        RET             ; Code (1 byte)
        DS 2            ; Data (2 bytes)
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration_MixedTypes compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    // Expected:
    // 1. 0x1000, size 1, code (NOP)
    // 2. 0x1001, size 1, data (DB)
    // 3. 0x1002, size 2, code (LD A, 0)
    // 4. 0x1004, size 2, data (DW)
    // 5. 0x1006, size 1, code (RET)
    // 6. 0x1007, size 2, data (DS)

    bool ok = true;
    if (blocks.size() != 6) { 
        std::cerr << "BlockGeneration_MixedTypes: Expected 6 blocks, got " << blocks.size() << "\n"; 
        ok = false; 
    } else {
        auto check_block = [&](int idx, uint16_t addr, uint16_t size, bool is_code) {
            if (blocks[idx].start_address != addr || blocks[idx].size != size || blocks[idx].is_code != is_code) {
                std::cerr << "Block " << idx << " mismatch: "
                          << "Addr=" << std::hex << blocks[idx].start_address << " (Exp: " << addr << "), "
                          << "Size=" << std::dec << blocks[idx].size << " (Exp: " << size << "), "
                          << "Code=" << blocks[idx].is_code << " (Exp: " << is_code << ")\n";
                return false;
            }
            return true;
        };

        if (!check_block(0, 0x1000, 1, true)) ok = false;
        if (!check_block(1, 0x1001, 1, false)) ok = false;
        if (!check_block(2, 0x1002, 2, true)) ok = false;
        if (!check_block(3, 0x1004, 2, false)) ok = false;
        if (!check_block(4, 0x1006, 1, true)) ok = false;
        if (!check_block(5, 0x1007, 2, false)) ok = false;
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(BlockGeneration_Directives) {
    std::string code = R"(
        ORG 0x1000
        NOP             ; Code (1 byte) at 0x1000
        ALIGN 4         ; Data (padding 3 bytes: 0x1001, 0x1002, 0x1003) -> Next 0x1004
        LD A, 0         ; Code (2 bytes) at 0x1004
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration_Directives compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    // Expected:
    // 1. 0x1000, size 1, code (NOP)
    // 2. 0x1001, size 3, data (ALIGN padding)
    // 3. 0x1004, size 2, code (LD A, 0)

    bool ok = true;
    if (blocks.size() != 3) { 
        std::cerr << "BlockGeneration_Directives: Expected 3 blocks, got " << blocks.size() << "\n"; 
        ok = false; 
    } else {
        auto check_block = [&](int idx, uint16_t addr, uint16_t size, bool is_code) {
            if (blocks[idx].start_address != addr || blocks[idx].size != size || blocks[idx].is_code != is_code) {
                std::cerr << "Block " << idx << " mismatch: "
                          << "Addr=" << std::hex << blocks[idx].start_address << " (Exp: " << addr << "), "
                          << "Size=" << std::dec << blocks[idx].size << " (Exp: " << size << "), "
                          << "Code=" << blocks[idx].is_code << " (Exp: " << is_code << ")\n";
                return false;
            }
            return true;
        };

        if (!check_block(0, 0x1000, 1, true)) ok = false;
        if (!check_block(1, 0x1001, 3, false)) ok = false;
        if (!check_block(2, 0x1004, 2, true)) ok = false;
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(BlockGeneration_Macros) {
    std::string code = R"(
        MIXED MACRO
            NOP         ; Code (1)
            DB 0xAA     ; Data (1)
            RET         ; Code (1)
        ENDM
        
        ORG 0x1000
        MIXED
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration_Macros compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    // Expected:
    // 1. 0x1000, size 1, code (NOP)
    // 2. 0x1001, size 1, data (DB)
    // 3. 0x1002, size 1, code (RET)

    bool ok = true;
    if (blocks.size() != 3) { 
        std::cerr << "BlockGeneration_Macros: Expected 3 blocks, got " << blocks.size() << "\n"; 
        ok = false; 
    } else {
        auto check_block = [&](int idx, uint16_t addr, uint16_t size, bool is_code) {
            if (blocks[idx].start_address != addr || blocks[idx].size != size || blocks[idx].is_code != is_code) {
                std::cerr << "Block " << idx << " mismatch: "
                          << "Addr=" << std::hex << blocks[idx].start_address << " (Exp: " << addr << "), "
                          << "Size=" << std::dec << blocks[idx].size << " (Exp: " << size << "), "
                          << "Code=" << blocks[idx].is_code << " (Exp: " << is_code << ")\n";
                return false;
            }
            return true;
        };

        if (!check_block(0, 0x1000, 1, true)) ok = false;
        if (!check_block(1, 0x1001, 1, false)) ok = false;
        if (!check_block(2, 0x1002, 1, true)) ok = false;
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(BlockGeneration_Incbin) {
    std::string code = R"(
        ORG 0x1000
        NOP             ; Code (1)
        INCBIN "data.bin" ; Data (4)
        RET             ; Code (1)
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    file_provider.add_binary_source("data.bin", {0x11, 0x22, 0x33, 0x44});
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    bool success = assembler.compile("main.asm");
    if (!success) {
        std::cerr << "BlockGeneration_Incbin compilation failed\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    // Expected:
    // 1. 0x1000, size 1, code
    // 2. 0x1001, size 4, data
    // 3. 0x1005, size 1, code

    bool ok = true;
    if (blocks.size() != 3) { 
        std::cerr << "BlockGeneration_Incbin: Expected 3 blocks, got " << blocks.size() << "\n"; 
        ok = false; 
    } else {
        auto check_block = [&](int idx, uint16_t addr, uint16_t size, bool is_code) {
            if (blocks[idx].start_address != addr || blocks[idx].size != size || blocks[idx].is_code != is_code) {
                std::cerr << "Block " << idx << " mismatch: "
                          << "Addr=" << std::hex << blocks[idx].start_address << " (Exp: " << addr << "), "
                          << "Size=" << std::dec << blocks[idx].size << " (Exp: " << size << "), "
                          << "Code=" << blocks[idx].is_code << " (Exp: " << is_code << ")\n";
                return false;
            }
            return true;
        };

        if (!check_block(0, 0x1000, 1, true)) ok = false;
        if (!check_block(1, 0x1001, 4, false)) ok = false;
        if (!check_block(2, 0x1005, 1, true)) ok = false;
    }
    
    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(MemoryMapGeneration) {
    std::string code = R"(
        ORG 0x1000
        LD A, 0x10      ; Code: 3E 10 (Opcode, Operand)
        DB 0xAA         ; Data: AA
        NOP             ; Code: 00 (Opcode)
        DW 0xBBCC       ; Data: CC BB
        LD BC, 0x1234   ; Code: 01 34 12 (Opcode, Operand, Operand)
        DS 2, 0xFF      ; Data: FF FF
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    std::vector<uint8_t> memory_map;
    bool success = assembler.compile("main.asm", 0x0000, nullptr, nullptr, &memory_map);
    
    if (!success) {
        std::cerr << "MemoryMapGeneration compilation failed\n";
        tests_failed++;
        return;
    }

    if (memory_map.size() != 65536) {
        std::cerr << "MemoryMapGeneration: Expected map size 65536, got " << memory_map.size() << "\n";
        tests_failed++;
        return;
    }

    using Map = Z80::Assembler<Z80::StandardBus>::Map;
    auto check_map = [&](uint16_t addr, Map expected) {
        if (memory_map[addr] != (uint8_t)expected) {
            std::cerr << "MemoryMap mismatch at 0x" << std::hex << addr 
                      << ". Expected " << (int)expected << ", Got " << (int)memory_map[addr] << "\n";
            return false;
        }
        return true;
    };

    bool ok = true;
    if (!check_map(0x1000, Map::Opcode)) ok = false;  // LD A, ...
    if (!check_map(0x1001, Map::Operand)) ok = false; // ... 0x10
    if (!check_map(0x1002, Map::Data)) ok = false;    // DB 0xAA
    if (!check_map(0x1003, Map::Opcode)) ok = false;  // NOP
    if (!check_map(0x1004, Map::Data)) ok = false;    // DW low
    if (!check_map(0x1005, Map::Data)) ok = false;    // DW high
    if (!check_map(0x1006, Map::Opcode)) ok = false;  // LD BC, ...
    if (!check_map(0x1007, Map::Operand)) ok = false; // ... low
    if (!check_map(0x1008, Map::Operand)) ok = false; // ... high
    if (!check_map(0x1009, Map::Data)) ok = false;    // DS byte 1
    if (!check_map(0x100A, Map::Data)) ok = false;    // DS byte 2
    
    // Check uninitialized area
    if (!check_map(0x0000, Map::None)) ok = false;
    if (!check_map(0x2000, Map::None)) ok = false;

    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(MemoryMapPhaseDephase) {
    std::string code = R"(
        ORG 0x1000
        PHASE 0x8000
        NOP             ; Logical 0x8000, Physical 0x1000
        DEPHASE
    )";

    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    std::vector<uint8_t> memory_map;
    bool success = assembler.compile("main.asm", 0x0000, nullptr, nullptr, &memory_map);
    
    if (!success) {
        std::cerr << "MemoryMapPhaseDephase compilation failed\n";
        tests_failed++;
        return;
    }

    using Map = Z80::Assembler<Z80::StandardBus>::Map;
    
    bool ok = true;
    // Should be at physical address 0x1000
    if (memory_map[0x1000] != (uint8_t)Map::Opcode) {
        std::cerr << "MemoryMapPhaseDephase: Expected Opcode at physical 0x1000, got " << (int)memory_map[0x1000] << "\n";
        ok = false;
    }
    // Should NOT be at logical address 0x8000 (unless physical was also 0x8000, which it isn't)
    if (memory_map[0x8000] != (uint8_t)Map::None) {
        std::cerr << "MemoryMapPhaseDephase: Expected None at logical 0x8000, got " << (int)memory_map[0x8000] << "\n";
        ok = false;
    }

    if (ok) tests_passed++; else tests_failed++;
}

TEST_CASE(DirectiveErrorHandling) {
    // ORG
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ORG", "ORG directive requires an address argument.");
    
    // ALIGN
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ALIGN", "ALIGN directive requires a boundary argument.");
    
    // INCLUDE
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCLUDE", "INCLUDE directive requires exactly one argument.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCLUDE \"file1\", \"file2\"", "INCLUDE directive requires exactly one argument.");
    
    // INCBIN
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCBIN", "INCBIN directive requires exactly one argument.");
    
    // DS / DEFS
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS", "DS requires 1 or 2 operands.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DEFS", "DEFS requires 1 or 2 operands.");
    
    // EQU / SET
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LABEL EQU", "Unknown mnemonic: LABEL");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("EQU 10", "Invalid instruction or operands for mnemonic: EQU");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("LABEL SET", "Unknown mnemonic: LABEL");
    
    // PHASE / DEPHASE
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("PHASE", "PHASE directive requires an address argument.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DEPHASE 100", "DEPHASE directive does not take any arguments.");
    
    // IF / ENDIF
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF", "IF directive requires an expression.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("IF 1\nELSE\nELSE\nENDIF", "Multiple ELSE directives for the same IF");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ENDIF", "ENDIF without IF");
    
    // MACRO
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("MACRO", "Invalid instruction or operands for mnemonic: MACRO");
    
    // PROC / ENDP
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ENDP", "Mismatched ENDP.");

    // INCLUDE
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCLUDE \"no_quote.asm", "Malformed INCLUDE directive: filename must be quoted.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCLUDE", "INCLUDE directive requires exactly one argument.");
    
    // OPTIMIZE
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("OPTIMIZE POP", "OPTIMIZE POP without matching PUSH"); // Empty stack
    
    // OPTION
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("OPTION POP", "OPTION POP without matching PUSH"); // Empty stack
    
    // REPT
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("REPT -1", "REPT count cannot be negative.");
    
    // WHILE infinite loop
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.compilation.max_while_iterations = 5;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("WHILE 1\nENDW", config, "WHILE loop exceeded max iterations (5). Possible infinite loop.");
    
    // MACRO
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("123INVALID MACRO\nENDM", "Invalid macro name: '123INVALID'");
    
    // Data directives
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DW invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DC 123", "Unsupported operand for DC: 123");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DQ invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DZ invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DG 123", "DG directive requires a string literal operand.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DH 123", "DH arguments must be string literals. Found: '123'");
    
    // DS
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS 10, invalid", "Invalid expression or unknown operand: 'invalid'");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS 1, 2, 3", "DS requires 1 or 2 operands.");
}

TEST_CASE(ControlDirectivesAndDiagnostics) {
    // IFEXIST
    MockFileProvider file_provider;
    file_provider.add_source("existing.asm", "");
    Z80::StandardBus bus;
    TestAssembler assembler(&bus, &file_provider);
    
    ASSERT_CODE_WITH_ASSEMBLER(bus, assembler, file_provider, R"(
        IFEXIST "existing.asm"
            DB 1
        ELSE
            DB 0
        ENDIF
        IFEXIST "missing.asm"
            DB 1
        ELSE
            DB 0
        ENDIF
    )", {1, 0});
    
    // UNDEFINE
    ASSERT_CODE(R"(
        DEFINE SYM 1
        UNDEFINE SYM
        IFDEF SYM
            DB 1
        ELSE
            DB 0
        ENDIF
    )", {0});
    
    // DISPLAY
    // Just ensure it doesn't crash
    ASSERT_CODE("DISPLAY \"Hello\", 123", {});
    
    // EXITW
    ASSERT_CODE(R"(
        CNT SET 0
        WHILE 1
            CNT SET CNT + 1
            IF CNT == 3
                EXITW
            ENDIF
            DB CNT
        ENDW
    )", {1, 2});
    
    // BREAK (in WHILE)
    ASSERT_CODE(R"(
        CNT SET 0
        WHILE 1
            CNT SET CNT + 1
            IF CNT == 3
                BREAK
            ENDIF
            DB CNT
        ENDW
    )", {1, 2});
    
    // EXITR
    ASSERT_CODE(R"(
        CNT SET 0
        REPT 5
            CNT SET CNT + 1
            IF CNT == 3
                EXITR
            ENDIF
            DB CNT
        ENDR
    )", {1, 2});
    
    // BREAK (in REPT)
    ASSERT_CODE(R"(
        CNT SET 0
        REPT 5
            CNT SET CNT + 1
            IF CNT == 3
                BREAK
            ENDIF
            DB CNT
        ENDR
    )", {1, 2});
    
    // ERROR
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ERROR \"Fail\"", "ERROR: Fail");
    
    // ASSERT
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("ASSERT 0", "ASSERT failed: 0");
    ASSERT_CODE("ASSERT 1", {});
    
    // EXITM with arguments (Error)
    ASSERT_COMPILE_FAILS_WITH_MESSAGE(R"(
        M MACRO
            EXITM 1
        ENDM
        M
    )", "EXITM directive expects no parameters.");
}

TEST_CASE(CompileWithOptionsStruct) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", "SWAPNIB");
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    
    Z80::Assembler<Z80::StandardBus>::InstructionOptions inst_opts;
    inst_opts.enable_z80n = true;
    
    bool success = assembler.compile("main.asm", 0x0000, &inst_opts);
    assert(success);
    assert(bus.peek(0x0000) == 0xED);
    assert(bus.peek(0x0001) == 0x23);
    tests_passed++;
}

TEST_CASE(EscapeSequencesHexLower) {
    ASSERT_CODE("DB \"\\x61\"", {0x61});
    ASSERT_CODE("DB \"\\xab\"", {0xAB});
}

TEST_CASE(IncludeUnquoted) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("INCLUDE no_quote.asm", "Malformed INCLUDE directive: filename must be quoted.");
}

TEST_CASE(IncbinMissingFile) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.directives.allow_incbin = true;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("INCBIN \"missing.bin\"", config, "Could not open file for INCBIN: missing.bin");
}

TEST_CASE(DbOutOfRange) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DB 256", "Unsupported or out-of-range operand for DB: 256");
}

TEST_CASE(DwOutOfRange) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DW 70000", "Unsupported operand for DW: 70000");
}

TEST_CASE(D24TruncatesToThreeBytes) {
    ASSERT_CODE("D24 0x1000000", {0x00, 0x00, 0x00});
}

TEST_CASE(DzOutOfRange) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DZ 300", "Unsupported operand for DZ: 300");
}

TEST_CASE(DsInvalidArgs) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS \"abc\"", "DS size must be a number.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("DS 10, \"abc\"", "DS fill value must be a number.");
}
TEST_CASE(AdditionalDirectiveOptions) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    config.directives.allow_macros = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("MACRO", config, "Invalid instruction or operands for mnemonic: MACRO");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.allow_proc = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("MyProc PROC\nNOP\nENDP", config, "Unknown mnemonic: MYPROC");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.allow_while = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("WHILE 0\nENDW", config, "Invalid instruction or operands for mnemonic: WHILE");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.allow_optimize = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("OPTIMIZE SIZE", config, "Invalid instruction or operands for mnemonic: OPTIMIZE");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.constants.allow_define = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("DEFINE K 1", config, "Invalid instruction or operands for mnemonic: DEFINE");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.constants.allow_undefine = false;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("UNDEFINE K", config, "Invalid instruction or operands for mnemonic: UNDEFINE");
    config = Z80::Assembler<Z80::StandardBus>::Config();
    config.directives.constants.assignments_as_set = false;
    ASSERT_CODE_WITH_OPTS("V = 1\nLD A, V", {0x3E, 0x01}, config);
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS("V = 1\nV SET 2", config, "Cannot redefine constant symbol: V");
}

TEST_CASE(StructureFieldDataTypes) {
    ASSERT_CODE(R"(
        All STRUCT
            a BYTE 1
            b WORD 2
            c DWORD 3
            d DS 4, 0xAA
            e BLOCK 3
        All ENDS
        inst All
    )", {0x01, 0x02, 0x00, 0x03, 0x00, 0x00, 0x00, 0xAA, 0xAA, 0xAA, 0xAA, 0x00, 0x00, 0x00});
    ASSERT_CODE(R"(
        Zeros STRUCT
            a BYTE
            b WORD
            c DWORD
        Zeros ENDS
        inst Zeros
    )", {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
}

TEST_CASE(StructureDefaultRangeErrors) {
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE 256\nSt ENDS\ninst St", "Unsupported or out-of-range operand for DB: 256");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x BYTE -129\nSt ENDS", "Unsupported or out-of-range operand for DB: -129");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x WORD 70000\nSt ENDS", "Unsupported operand for DW: 70000");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x WORD -32769\nSt ENDS", "Unsupported operand for DW: -32769");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n x DWORD \"AB\"\nSt ENDS", "Unsupported operand for DWORD/DD/DEFD: AB");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n b DS \"abc\"\nSt ENDS", "DS size must be a number.");
    ASSERT_COMPILE_FAILS_WITH_MESSAGE("St STRUCT\n b DS 4, \"abc\"\nSt ENDS", "DS fill value must be a number.");
}

TEST_CASE(StructureKeywordCompatibilityData) {
    std::vector<uint8_t> expected = {0x11, 0x22, 0x00, 0x33, 0x00, 0x00, 0x00};
    expected.insert(expected.end(), 17, 0xAA);
    expected.push_back(0x11);
    expected.push_back(0x22);
    ASSERT_CODE(R"(
STRUCT EQU 0x11
ENDS EQU 0x22
BYTE STRUCT
WORD ENDS
DWORD STRUCT + ENDS
BLOCK STRUCT, 0xAA
DB STRUCT, ENDS
    )", expected);
}
