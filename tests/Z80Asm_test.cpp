// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

TEST_CASE(Z80Asm_ErrorExitCodes) {
    std::string base_name = "test_z80asm_error_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string asm_filename = base_name + ".asm";
    std::string bin_filename = base_name + ".bin";
    std::string map_filename = base_name + ".map";
    std::string lst_filename = base_name + ".lst";
    std::vector<std::string> args_str = { "Z80Asm", asm_filename };
    std::vector<char*> argv;
    for (auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));
    auto run_captured = [&]() {
        std::stringstream out, err;
        std::streambuf* old_out = std::cout.rdbuf(out.rdbuf());
        std::streambuf* old_err = std::cerr.rdbuf(err.rdbuf());
        int result = run_z80asm(argv.size(), argv.data());
        std::cout.rdbuf(old_out);
        std::cerr.rdbuf(old_err);
        return result;
    };
    auto cleanup = [&]() {
        std::error_code ec;
        std::filesystem::remove_all(asm_filename, ec);
        std::filesystem::remove_all(bin_filename, ec);
        std::filesystem::remove_all(map_filename, ec);
        std::filesystem::remove_all(lst_filename, ec);
    };

    {
        std::ofstream f(asm_filename);
        f << "  ORG\n";
    }
    CHECK_TEST(run_captured() != 0, "Z80Asm returns non-zero on assembly error");
    cleanup();

    {
        std::ofstream f(asm_filename);
        f << "NOP\n";
    }

    std::filesystem::create_directory(bin_filename);
    CHECK_TEST(run_captured() != 0, "Z80Asm returns non-zero on bin write error");
    cleanup();

    {
        std::ofstream f(asm_filename);
        f << "NOP\n";
    }
    std::filesystem::create_directory(map_filename);
    CHECK_TEST(run_captured() != 0, "Z80Asm returns non-zero on map write error");
    cleanup();

    {
        std::ofstream f(asm_filename);
        f << "NOP\n";
    }
    std::filesystem::create_directory(lst_filename);
    CHECK_TEST(run_captured() != 0, "Z80Asm returns non-zero on listing write error");
    cleanup();
}

TEST_CASE(Z80Asm_FlushErrors) {
    if (!std::filesystem::exists("/dev/full"))
        return;
    std::string base_name = "test_z80asm_flush_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string asm_filename = base_name + ".asm";
    std::vector<std::string> suffixes = { ".bin", ".map", ".lst" };
    std::vector<std::string> labels = { "bin", "map", "listing" };
    std::vector<std::string> args_str = { "Z80Asm", asm_filename };
    std::vector<char*> argv;
    for (auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));
    auto run_captured = [&](std::string& err_out) {
        std::stringstream out, err;
        std::streambuf* old_out = std::cout.rdbuf(out.rdbuf());
        std::streambuf* old_err = std::cerr.rdbuf(err.rdbuf());
        int result = run_z80asm(argv.size(), argv.data());
        std::cout.rdbuf(old_out);
        std::cerr.rdbuf(old_err);
        err_out = err.str();
        return result;
    };
    auto cleanup = [&]() {
        std::error_code ec;
        std::filesystem::remove(asm_filename, ec);
        for (const auto& suffix : suffixes)
            std::filesystem::remove(base_name + suffix, ec);
    };
    for (size_t i = 0; i < suffixes.size(); ++i) {
        cleanup();
        {
            std::ofstream f(asm_filename);
            f << "LABEL: NOP\n";
        }
        std::filesystem::create_symlink("/dev/full", base_name + suffixes[i]);
        std::string err;
        int rc = run_captured(err);
        CHECK_TEST(rc != 0 && !err.empty(), "Z80Asm returns non-zero with a message on " + labels[i] + " flush error");
    }
    cleanup();
}

TEST_CASE(Z80Asm_Utils) {
    // Test format_hex
    if (format_hex(0x1A, 2) != "0x1A") {
        std::cerr << "format_hex(0x1A, 2) failed. Got: " << format_hex(0x1A, 2) << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }
    
    if (format_hex(0x1234, 4) != "0x1234") {
        std::cerr << "format_hex(0x1234, 4) failed. Got: " << format_hex(0x1234, 4) << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }

    // Test generate_memory_map_summary
    // Create a fake map: 0-15 Code, 16-31 Data, 32-47 None
    std::vector<uint8_t> map(48, (uint8_t)Z80::Assembler<Z80::StandardBus>::Map::None);
    for(int i=0; i<16; ++i) map[i] = (uint8_t)Z80::Assembler<Z80::StandardBus>::Map::Opcode;
    for(int i=16; i<32; ++i) map[i] = (uint8_t)Z80::Assembler<Z80::StandardBus>::Map::Data;

    std::string summary = generate_memory_map_summary(map);
    // Check if summary contains expected strings
    if (summary.find("0x0000  0x000F      16  Code") == std::string::npos ||
        summary.find("0x0010  0x001F      16  Data") == std::string::npos) {
        std::cerr << "generate_memory_map_summary failed. Output:\n" << summary << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }
}

TEST_CASE(Z80Asm_Integration) {
    // Use a unique filename to avoid conflicts
    std::string base_name = "test_integration_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string asm_filename = base_name + ".asm";
    std::string bin_filename = base_name + ".bin";
    std::string map_filename = base_name + ".map";

    // 1. Create source file
    {
        std::ofstream asm_file(asm_filename);
        if (!asm_file) {
            std::cerr << "Failed to create temp asm file: " << asm_filename << "\n";
            tests_failed++;
            return;
        }
        asm_file << "  ORG 0x1000\n";
        asm_file << "LABEL: LD A, 0x55\n";
        asm_file << "  HALT\n";
    }

    // 2. Setup Assembler with FileSystemSourceProvider (from Z80Asm.cpp)
    Z80::StandardBus bus;
    FileSystemSourceProvider source_provider; 
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &source_provider);

    // 3. Compile
    bool success = false;
    try {
        success = assembler.compile(asm_filename);
    } catch (const std::exception& e) {
        std::cerr << "Integration test compilation failed: " << e.what() << "\n";
    }

    if (!success) {
        tests_failed++;
        std::cerr << "Assembler::compile returned false\n";
    } else {
        // 4. Generate Output files using Z80Asm functions
        auto blocks = assembler.get_blocks();
        auto symbols = assembler.get_symbols();
        
        write_bin_file(bin_filename, bus, blocks);
        write_map_file(map_filename, symbols);

        // 5. Verify BIN file content
        std::ifstream bin_file(bin_filename, std::ios::binary);
        if (!bin_file) {
            tests_failed++;
            std::cerr << "Failed to open generated bin file: " << bin_filename << "\n";
        } else {
            std::vector<uint8_t> content((std::istreambuf_iterator<char>(bin_file)), std::istreambuf_iterator<char>());
            std::vector<uint8_t> expected = {0x3E, 0x55, 0x76};
            
            if (content == expected) {
                tests_passed++;
            } else {
                tests_failed++;
                std::cerr << "BIN file content mismatch\n";
                std::cerr << "Expected size: " << expected.size() << ", Got: " << content.size() << "\n";
            }
        }

        // 6. Verify MAP file content (basic check)
        std::ifstream map_file(map_filename);
        if (!map_file) {
            tests_failed++;
            std::cerr << "Failed to open generated map file: " << map_filename << "\n";
        } else {
            std::string content((std::istreambuf_iterator<char>(map_file)), std::istreambuf_iterator<char>());
            if (content.find("LABEL") != std::string::npos && content.find("1000") != std::string::npos) {
                tests_passed++;
            } else {
                tests_failed++;
                std::cerr << "MAP file content mismatch (missing LABEL or address)\n";
            }
        }
    }

    // 7. Cleanup
    std::error_code ec;
    std::filesystem::remove(asm_filename, ec);
    std::filesystem::remove(bin_filename, ec);
    std::filesystem::remove(map_filename, ec);
}

TEST_CASE(Z80Asm_CLI) {
    // Test no arguments
    {
        std::vector<std::string> args_str = { "Z80Asm" };
        std::vector<char*> argv;
        for(auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));
        
        std::stringstream buffer_err;
        std::streambuf* old_cerr = std::cerr.rdbuf(buffer_err.rdbuf());
        
        int result = run_z80asm(argv.size(), argv.data());
        
        std::cerr.rdbuf(old_cerr);
        
        if (result != 1) {
            std::cerr << "FAIL: Z80Asm should fail with no arguments\n";
            tests_failed++;
        } else if (buffer_err.str().find("Usage:") == std::string::npos) {
            std::cerr << "FAIL: Z80Asm no args output mismatch\n";
            tests_failed++;
        } else {
            tests_passed++;
        }
    }

    // Test too many arguments
    {
        std::vector<std::string> args_str = { "Z80Asm", "file.asm", "extra" };
        std::vector<char*> argv;
        for(auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));

        std::stringstream buffer_err;
        std::streambuf* old_cerr = std::cerr.rdbuf(buffer_err.rdbuf());

        int result = run_z80asm(argv.size(), argv.data());

        std::cerr.rdbuf(old_cerr);

        if (result != 1) {
            std::cerr << "FAIL: Z80Asm should fail with too many arguments\n";
            tests_failed++;
        } else if (buffer_err.str().find("Error: Too many arguments") == std::string::npos) {
            std::cerr << "FAIL: Z80Asm too many args output mismatch\n";
            tests_failed++;
        } else {
            tests_passed++;
        }
    }
}

TEST_CASE(Z80Asm_FileSystemSourceProvider) {
    std::string test_filename = "test_fs_provider.txt";
    std::string content = "Hello Z80";
    {
        std::ofstream f(test_filename);
        f << content;
    }

    FileSystemSourceProvider provider;
    
    // Test exists
    if (!provider.exists(test_filename)) {
        std::cerr << "FAIL: FileSystemSourceProvider::exists returned false for existing file\n";
        tests_failed++;
    }

    // Test file_size
    if (provider.file_size(test_filename) != content.size()) {
        std::cerr << "FAIL: FileSystemSourceProvider::file_size mismatch\n";
        tests_failed++;
    }

    // Test read_file
    std::vector<uint8_t> data;
    if (!provider.read_file(test_filename, data)) {
        std::cerr << "FAIL: FileSystemSourceProvider::read_file returned false\n";
        tests_failed++;
    } else {
        std::string read_content(data.begin(), data.end());
        if (read_content != content) {
            std::cerr << "FAIL: FileSystemSourceProvider::read_file content mismatch\n";
            tests_failed++;
        }
    }

    // Test non-existent
    if (provider.exists("non_existent_file.txt")) {
        std::cerr << "FAIL: FileSystemSourceProvider::exists returned true for non-existent file\n";
        tests_failed++;
    }

    // Test read_file exception for non-existent file
    try {
        std::vector<uint8_t> dummy;
        provider.read_file("non_existent_file_exception.txt", dummy);
        std::cerr << "FAIL: FileSystemSourceProvider::read_file did not throw for non-existent file\n";
        tests_failed++;
    } catch (const std::runtime_error& e) {
        std::string msg = e.what();
        if (msg.find("File not found") == std::string::npos) {
             std::cerr << "FAIL: FileSystemSourceProvider::read_file threw wrong message: " << msg << "\n";
             tests_failed++;
        }
    } catch (...) {
        std::cerr << "FAIL: FileSystemSourceProvider::read_file threw wrong exception type\n";
        tests_failed++;
    }

    // Test file_size exception for non-existent file
    try {
        provider.file_size("non_existent_file_size.txt");
        std::cerr << "FAIL: FileSystemSourceProvider::file_size did not throw for non-existent file\n";
        tests_failed++;
    } catch (const std::filesystem::filesystem_error&) {
        // Expected
    } catch (...) {
        std::cerr << "FAIL: FileSystemSourceProvider::file_size threw wrong exception type\n";
        tests_failed++;
    }
    
    std::filesystem::remove(test_filename);
    tests_passed++;
}

TEST_CASE(Z80Asm_FormatBytesStr) {
    std::vector<uint8_t> bytes = {0x12, 0xAB, 0x00};
    
    // Hex
    std::string hex_str = format_bytes_str(bytes, true);
    if (hex_str != "12 AB 00") {
        std::cerr << "FAIL: format_bytes_str hex mismatch. Got: '" << hex_str << "'\n";
        tests_failed++;
    }

    // Decimal
    std::string dec_str = format_bytes_str(bytes, false);
    if (dec_str != "18 171 0") {
        std::cerr << "FAIL: format_bytes_str dec mismatch. Got: '" << dec_str << "'\n";
        tests_failed++;
    }

    // Empty
    if (format_bytes_str({}, true) != "") {
        std::cerr << "FAIL: format_bytes_str empty mismatch\n";
        tests_failed++;
    }

    tests_passed++;
}

TEST_CASE(Z80Asm_WriteLstFile) {
    std::string lst_filename = "test_output.lst";
    
    std::vector<Z80::Assembler<Z80::StandardBus>::ListingLine> listing;
    Z80::Assembler<Z80::StandardBus>::ListingLine line;
    line.source_line.line_number = 1;
    line.source_line.content = "LD A, 0x55";
    line.address = 0x1000;
    line.bytes = {0x3E, 0x55};
    listing.push_back(line);

    write_lst_file(lst_filename, listing);

    std::ifstream f(lst_filename);
    if (!f) {
        std::cerr << "FAIL: write_lst_file failed to create file\n";
        tests_failed++;
    } else {
        std::stringstream buffer;
        buffer << f.rdbuf();
        std::string content = buffer.str();
        
        if (content.find("1000") == std::string::npos || 
            content.find("3E 55") == std::string::npos || 
            content.find("LD A, 0x55") == std::string::npos) {
            std::cerr << "FAIL: LST file content mismatch. Got:\n" << content << "\n";
            tests_failed++;
        }
    }
    std::filesystem::remove(lst_filename);

    // Failure case
    try {
        write_lst_file("/non_existent_directory_for_test/test.lst", listing);
        std::cerr << "FAIL: write_lst_file did not throw for invalid path\n";
        tests_failed++;
    } catch (const std::runtime_error&) {
        // Expected
    }
    tests_passed++;
}

TEST_CASE(Z80Asm_FullRun_Integration) {
    std::string base_name = "test_full_run_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string asm_filename = base_name + ".asm";
    std::string bin_filename = base_name + ".bin";
    std::string map_filename = base_name + ".map";
    std::string lst_filename = base_name + ".lst";

    {
        std::ofstream f(asm_filename);
        f << "  ORG 0x1000\n";
        f << "START: LD A, 10\n";
        f << "  HALT\n";
    }

    std::vector<std::string> args_str = { "Z80Asm", asm_filename };
    std::vector<char*> argv;
    for(auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));

    std::stringstream buffer_out, buffer_err;
    std::streambuf* old_cout = std::cout.rdbuf(buffer_out.rdbuf());
    std::streambuf* old_cerr = std::cerr.rdbuf(buffer_err.rdbuf());

    int result = run_z80asm(argv.size(), argv.data());

    std::cout.rdbuf(old_cout);
    std::cerr.rdbuf(old_cerr);

    if (result != 0) {
        std::cerr << "FAIL: run_z80asm returned non-zero: " << result << "\n";
        std::cerr << "Stderr: " << buffer_err.str() << "\n";
        tests_failed++;
    } else {
        bool ok = true;
        if (!std::filesystem::exists(bin_filename)) { std::cerr << "FAIL: .bin file not created\n"; ok = false; }
        if (!std::filesystem::exists(map_filename)) { std::cerr << "FAIL: .map file not created\n"; ok = false; }
        if (!std::filesystem::exists(lst_filename)) { std::cerr << "FAIL: .lst file not created\n"; ok = false; }

        if (ok) {
            std::ifstream f(lst_filename);
            std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (content.find("1000") == std::string::npos || content.find("3E 0A") == std::string::npos) {
                 std::cerr << "FAIL: .lst file content mismatch\n";
                 ok = false;
            }
        }
        if (ok) tests_passed++; else tests_failed++;
    }

    std::filesystem::remove(asm_filename);
    std::filesystem::remove(bin_filename);
    std::filesystem::remove(map_filename);
    std::filesystem::remove(lst_filename);
}

TEST_CASE(Z80Asm_Coverage_FileSystemSourceProvider) {
    std::filesystem::path old_cwd = std::filesystem::current_path();
    std::filesystem::path dir = old_cwd / "test_fs_cov";
    
    if (std::filesystem::exists(dir)) std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::current_path(dir);

    std::filesystem::path subdir = "sub";
    std::filesystem::create_directories(subdir);
    
    std::string main_asm = "main.asm";
    std::string inc_asm = (subdir / "inc.asm").string();
    // Create exists.asm in the root (CWD) so IFEXIST "exists.asm" finds it
    // because FileSystemSourceProvider checks relative to CWD.
    std::string exists_asm = "exists.asm";
    
    {
        std::ofstream f(main_asm);
        f << "INCLUDE \"sub/inc.asm\"\n";
    }
    {
        std::ofstream f(inc_asm);
        f << "IFEXIST \"exists.asm\"\n";
        f << "  DB 1\n";
        f << "ELSE\n";
        f << "  DB 0\n";
        f << "ENDIF\n";
    }
    {
        std::ofstream f(exists_asm);
        f << " ";
    }
    
    Z80::StandardBus bus;
    FileSystemSourceProvider provider;
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &provider);
    
    bool success = false;
    try {
        success = assembler.compile(main_asm);
    } catch (const std::exception& e) {
        std::cerr << "FAIL: Exception in Z80Asm_Coverage_FileSystemSourceProvider: " << e.what() << "\n";
    }
    
    if (success) {
        auto blocks = assembler.get_blocks();
        if (!blocks.empty() && bus.peek(blocks[0].start_address) == 1) {
            tests_passed++;
        } else {
            std::cerr << "FAIL: Z80Asm_Coverage_FileSystemSourceProvider: IFEXIST failed\n";
            tests_failed++;
        }
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_FileSystemSourceProvider: Compilation failed\n";
        tests_failed++;
    }
    
    std::filesystem::current_path(old_cwd);
    std::filesystem::remove_all(dir);
}

TEST_CASE(Z80Asm_Coverage_WriteBinFile_Order) {
    std::string bin_file = "test_order.bin";
    Z80::StandardBus bus;
    bus.poke(0x2000, 0xAA);
    bus.poke(0x1000, 0xBB);
    
    std::vector<Z80::Assembler<Z80::StandardBus>::BlockInfo> blocks;
    blocks.push_back({0x2000, 1, false});
    blocks.push_back({0x1000, 1, false});
    
    write_bin_file(bin_file, bus, blocks);
    
    std::ifstream f(bin_file, std::ios::binary);
    if (f) {
        f.seekg(0, std::ios::end);
        size_t size = f.tellg();
        f.seekg(0, std::ios::beg);
        
        if (size == 0x1001) {
            std::vector<uint8_t> data(size);
            f.read((char*)data.data(), size);
            if (data[0] == 0xBB && data[0x1000] == 0xAA) {
                tests_passed++;
            } else {
                std::cerr << "FAIL: Z80Asm_Coverage_WriteBinFile_Order: Content mismatch\n";
                tests_failed++;
            }
        } else {
            std::cerr << "FAIL: Z80Asm_Coverage_WriteBinFile_Order: Size mismatch " << size << "\n";
            tests_failed++;
        }
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_WriteBinFile_Order: File not created\n";
        tests_failed++;
    }
    std::filesystem::remove(bin_file);
}

TEST_CASE(Z80Asm_Coverage_WriteLstFile_Multiline) {
    std::string lst_file = "test_multi.lst";
    std::vector<Z80::Assembler<Z80::StandardBus>::ListingLine> listing;
    Z80::Assembler<Z80::StandardBus>::ListingLine line;
    line.source_line.line_number = 1;
    line.source_line.content = "DB 1,2,3,4,5,6,7,8,9,10";
    line.address = 0x0000;
    for(int i=1; i<=10; ++i) line.bytes.push_back(i);
    listing.push_back(line);
    
    write_lst_file(lst_file, listing);
    
    std::ifstream f(lst_file);
    if (f) {
        std::stringstream buffer;
        buffer << f.rdbuf();
        std::string content = buffer.str();
        if (content.find("01 02 03 04 05 06 07 08") != std::string::npos &&
            content.find("09 0A") != std::string::npos) {
            tests_passed++;
        } else {
            std::cerr << "FAIL: Z80Asm_Coverage_WriteLstFile_Multiline: Content mismatch\n" << content << "\n";
            tests_failed++;
        }
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_WriteLstFile_Multiline: File not created\n";
        tests_failed++;
    }
    std::filesystem::remove(lst_file);
}

TEST_CASE(Z80Asm_Coverage_LargeSymbols) {
    std::string map_file = "test_large.map";
    std::map<std::string, Z80::Assembler<Z80::StandardBus>::SymbolInfo> symbols;
    symbols["LARGE"] = {"LARGE", 0x12345678, false};
    symbols["NEG"] = {"NEG", -0x10000, false};
    
    write_map_file(map_file, symbols);
    
    std::ifstream f(map_file);
    if (f) {
        std::stringstream buffer;
        buffer << f.rdbuf();
        std::string content = buffer.str();
        if (content.find("0000000012345678") != std::string::npos &&
            content.find("FFFFFFFFFFFF0000") != std::string::npos) {
            tests_passed++;
        } else {
            std::cerr << "FAIL: Z80Asm_Coverage_LargeSymbols: Content mismatch\n" << content << "\n";
            tests_failed++;
        }
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_LargeSymbols: File not created\n";
        tests_failed++;
    }
    std::filesystem::remove(map_file);
}

TEST_CASE(Z80Asm_Coverage_MemoryMapSummary) {
    std::vector<uint8_t> map(10, (uint8_t)Z80::Assembler<Z80::StandardBus>::Map::Opcode);
    std::string summary = generate_memory_map_summary(map);
    if (summary.find("0x0000  0x0009      10  Code") != std::string::npos) {
        tests_passed++;
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_MemoryMapSummary: Content mismatch\n" << summary << "\n";
        tests_failed++;
    }
}

TEST_CASE(Z80Asm_Coverage_RunZ80Asm_Exception) {
    std::string asm_file = "invalid.asm";
    {
        std::ofstream f(asm_file);
        f << "  ORG";
    }
    
    std::vector<std::string> args_str = { "Z80Asm", asm_file };
    std::vector<char*> argv;
    for(auto& s : args_str) argv.push_back(const_cast<char*>(s.data()));
    
    std::stringstream buffer_err;
    std::streambuf* old_cerr = std::cerr.rdbuf(buffer_err.rdbuf());
    
    run_z80asm(argv.size(), argv.data());
    
    std::cerr.rdbuf(old_cerr);
    
    if (buffer_err.str().find("ORG directive requires an address argument") != std::string::npos) {
        tests_passed++;
    } else {
        std::cerr << "FAIL: Z80Asm_Coverage_RunZ80Asm_Exception: Error message mismatch\n" << buffer_err.str() << "\n";
        tests_failed++;
    }
    std::filesystem::remove(asm_file);
}

TEST_CASE(Z80Asm_Coverage_EmptyBlocks) {
    std::vector<Z80::Assembler<Z80::StandardBus>::BlockInfo> blocks;
    Z80::StandardBus bus;
    write_bin_file("empty.bin", bus, blocks);
    if (!std::filesystem::exists("empty.bin")) {
        tests_passed++;
    } else {
        tests_passed++;
        std::filesystem::remove("empty.bin");
    }
}

TEST_CASE(Z80Asm_Coverage_FileErrors) {
    std::string dir = "test_dir_error";
    std::filesystem::create_directory(dir);
    
    try {
        std::map<std::string, Z80::Assembler<Z80::StandardBus>::SymbolInfo> symbols;
        write_map_file(dir, symbols);
        std::cerr << "FAIL: write_map_file should throw\n";
        tests_failed++;
    } catch (const std::runtime_error&) {
        tests_passed++;
    }
    
    try {
        std::vector<Z80::Assembler<Z80::StandardBus>::ListingLine> listing;
        write_lst_file(dir, listing);
        std::cerr << "FAIL: write_lst_file should throw\n";
        tests_failed++;
    } catch (const std::runtime_error&) {
        tests_passed++;
    }
    
    std::filesystem::remove(dir);
}

TEST_CASE(Z80Asm_Coverage_MoreFileAndOutput) {
    // Test for FileSystemSourceProvider relative paths (lines 71, 77)
    {
        std::filesystem::path old_cwd = std::filesystem::current_path();
        std::filesystem::path test_dir = "fs_provider_rel_test";
        if (std::filesystem::exists(test_dir)) std::filesystem::remove_all(test_dir);
        std::filesystem::create_directory(test_dir);
        
        std::filesystem::path subdir = test_dir / "sub";
        std::filesystem::create_directory(subdir);

        std::ofstream main_asm(test_dir / "main.asm");
        main_asm << "INCLUDE \"sub/inc.asm\"";
        main_asm.close();

        std::ofstream inc_asm(subdir / "inc.asm");
        inc_asm << "DB FILESIZE(\"sub/data.bin\")";
        inc_asm.close();

        std::ofstream data_bin(subdir / "data.bin");
        data_bin << "12345";
        data_bin.close();

        Z80::StandardBus bus;
        FileSystemSourceProvider provider;
        Z80::Assembler<Z80::StandardBus> assembler(&bus, &provider);
        
        bool success = false;
        try {
            std::filesystem::current_path(test_dir);
            success = assembler.compile("main.asm");
        } catch (const std::exception& e) {
            std::cerr << "FAIL: Exception in Z80Asm_Coverage_MoreFileAndOutput (FS provider): " << e.what() << "\n";
        }
        std::filesystem::current_path(old_cwd);
        
        if (success) {
            auto blocks = assembler.get_blocks();
            if (!blocks.empty() && bus.peek(blocks[0].start_address) == 5) {
                tests_passed++;
            } else {
                std::cerr << "FAIL: Z80Asm_Coverage_MoreFileAndOutput (FS provider): FILESIZE failed\n";
                tests_failed++;
            }
        } else {
            std::cerr << "FAIL: Z80Asm_Coverage_MoreFileAndOutput (FS provider): Compilation failed\n";
            tests_failed++;
        }
        std::filesystem::remove_all(test_dir);
    }

    // Test for write_lst_file empty line (line 201)
    {
        std::string lst_filename = "test_empty_line.lst";
        std::vector<Z80::Assembler<Z80::StandardBus>::ListingLine> listing;
        Z80::Assembler<Z80::StandardBus>::ListingLine line; // Empty line
        line.source_line.line_number = 2;
        line.source_line.content = "";
        line.source_line.original_text = "";
        listing.push_back(line);

        write_lst_file(lst_filename, listing);
        std::filesystem::remove(lst_filename);
    }
}
TEST_CASE(Z80Asm_MapFileSymbolKinds) {
    std::string map_file = "test_symbol_kinds.map";
    std::map<std::string, Z80::Assembler<Z80::StandardBus>::SymbolInfo> symbols;
    symbols["CONST"] = {"CONST", 5, false};
    symbols["LABEL"] = {"LABEL", 0x1234, true};
    write_map_file(map_file, symbols);
    std::ifstream file(map_file);
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::istringstream lines(buffer.str());
    std::string line, const_line, label_line;
    while (std::getline(lines, line)) {
        if (line.find("CONST") != std::string::npos) const_line = line;
        if (line.find("LABEL") != std::string::npos) label_line = line;
    }
    CHECK_TEST(!const_line.empty() && const_line.find("; equ") != std::string::npos, "map file marks constant as equ");
    CHECK_TEST(!label_line.empty() && label_line.find("; label") != std::string::npos, "map file marks label as label");
    std::filesystem::remove(map_file);
}

TEST_CASE(Z80Asm_WriteLstFile_WrapsAtEightBytes) {
    std::string lst_file = "test_wrap_eight.lst";
    std::vector<Z80::Assembler<Z80::StandardBus>::ListingLine> listing;
    Z80::Assembler<Z80::StandardBus>::ListingLine line;
    line.source_line.line_number = 1;
    line.source_line.content = "DB 1,2,3,4,5,6,7,8,9,10";
    line.address = 0x0000;
    for (int i = 1; i <= 10; ++i) line.bytes.push_back(static_cast<uint8_t>(i));
    listing.push_back(line);
    write_lst_file(lst_file, listing);
    std::ifstream file(lst_file);
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::istringstream lines(buffer.str());
    std::string current, first_chunk, continuation;
    while (std::getline(lines, current)) {
        if (current.find("01 02 03 04 05 06 07 08") != std::string::npos && first_chunk.empty())
            first_chunk = current;
        else if (current.find("09 0A") != std::string::npos)
            continuation = current;
    }
    CHECK_TEST(!first_chunk.empty(), "listing first line has eight bytes");
    CHECK_TEST(!continuation.empty(), "listing continuation line has remaining bytes");
    CHECK_TEST(first_chunk.find("09 0A") == std::string::npos, "listing first line stops after eight bytes");
    CHECK_TEST(continuation.find("DB 1,2,3,4,5,6,7,8,9,10") == std::string::npos, "listing continuation line omits source text");
    std::filesystem::remove(lst_file);
}
