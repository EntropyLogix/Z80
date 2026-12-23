#ifndef ASSEMBLER_TEST_COMMON_H
#define ASSEMBLER_TEST_COMMON_H

//  ▄▄▄▄▄▄▄▄    ▄▄▄▄      ▄▄▄▄
//  ▀▀▀▀▀███  ▄██▀▀██▄   ██▀▀██
//      ██▀   ██▄  ▄██  ██    ██
//    ▄██▀     ██████   ██ ██ ██
//   ▄██      ██▀  ▀██  ██    ██
//  ███▄▄▄▄▄  ▀██▄▄██▀   ██▄▄██
//  ▀▀▀▀▀▀▀▀    ▀▀▀▀      ▀▀▀▀   Assemble_test.cpp
// Verson: 1.0.0
//
// This file contains unit tests for the Z80Assembler class.
//
// Copyright (c) 2025-2026 Adam Szulc
// MIT License

#include <Z80/Assembler.h>
#include <cassert>
#include <iostream>
#include <iomanip>
#include <chrono>
#include <map>
#include <vector>
#include <string>
#include <sstream>
#include <stdexcept>
#include <cstring>
#include <regex>
#include <cctype>
#include <functional>
#include <cstdlib>
#include <thread>
#include <mutex>
#include <atomic>
#include <algorithm>

#define Z80ASM_TEST_BUILD
#include "../tools/Z80Asm.cpp"

inline int tests_passed = 0;
inline int tests_failed = 0;

struct TestCase {
    void (*func)();
    const char* name;
};
inline std::vector<TestCase>& get_test_cases() {
    static std::vector<TestCase> tests;
    return tests;
}

#define TEST_CASE(name)                                           \
    void test_##name();                                           \
    struct TestRegisterer_##name {                                \
        TestRegisterer_##name() {                                 \
            get_test_cases().push_back({test_##name, #name});     \
        }                                                         \
    } test_registerer_##name;                                     \
    void test_##name()

inline void run_all_tests() {
    for (const auto& test : get_test_cases()) {
        std::cout << "--- Running test: " << test.name << " ---\n";
        try {
            test.func();
        } catch (const std::exception& e) {
            std::cerr << "ERROR: An uncaught exception occurred in test '" << test.name << "': " << e.what() << std::endl;
            tests_failed++;
        }
    }
}

class MockFileProvider : public Z80::IFileProvider {
public:
    bool read_file(const std::string& identifier, std::vector<uint8_t>& data) override {
        if (m_sources.count(identifier)) {
            data = m_sources[identifier];
            return true;
        }
        return false;
    }

    size_t file_size(const std::string& identifier) override {
        if (m_sources.count(identifier)) {
            return m_sources.at(identifier).size();
        }
        return 0;
    }

    bool exists(const std::string& identifier) override {
        return m_sources.count(identifier) > 0;
    }

    void add_source(const std::string& identifier, const std::string& content) {
        m_sources[identifier] = std::vector<uint8_t>(content.begin(), content.end());
    }

    void add_binary_source(const std::string& identifier, const std::vector<uint8_t>& content) {
        m_sources[identifier] = content;
    }
private:
    std::map<std::string, std::vector<uint8_t>> m_sources;
};

inline void ASSERT_CODE_WITH_OPTS(const std::string& asm_code, const std::vector<uint8_t>& expected_bytes, const Z80::Assembler<Z80::StandardBus>::Config& config) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", asm_code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
    bool success = true;
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::runtime_error& e) {
        success = false;
    }
    if (!success) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Compilation failed with an exception for '" << asm_code << "'\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    // Calculate total compiled size by summing up all blocks
    size_t compiled_size = 0;
    if (!blocks.empty()) { 
        // Only sum blocks that are contiguous from the start
        uint16_t next_addr = blocks[0].start_address;
        for (const auto& block : blocks) {
            if (block.start_address != next_addr) break;
            compiled_size += block.size;
            next_addr += block.size;
        }
    }

    if (compiled_size != expected_bytes.size()) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Incorrect compiled size for '" << asm_code << "'.\n";
        std::cerr << "  Expected size: " << expected_bytes.size() << ", Got: " << compiled_size << "\n";
        tests_failed++;
        return;
    }

    uint16_t start_address = 0x0000;
    if (!blocks.empty()) {
        start_address = blocks[0].start_address;
    }

    bool mismatch = false;
    for (size_t i = 0; i < expected_bytes.size(); ++i) {
        if (bus.peek(start_address + i) != expected_bytes[i]) {
            mismatch = true;
            break;
        }
    }

    if (mismatch) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Byte mismatch for '" << asm_code << "'\n";
        std::cerr << "  Expected: ";
        for (uint8_t byte : expected_bytes) std::cerr << std::hex << std::setw(2) << std::setfill('0') << (int)byte << " ";
        std::cerr << "\n  Got:      ";
        for (size_t i = 0; i < expected_bytes.size(); ++i) std::cerr << std::hex << std::setw(2) << std::setfill('0') << (int)bus.peek(start_address + i) << " ";
        std::cerr << std::dec << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }
}

inline void ASSERT_CODE_WITH_ASSEMBLER(Z80::StandardBus& bus, Z80::Assembler<Z80::StandardBus>& assembler, MockFileProvider& file_provider, const std::string& asm_code, const std::vector<uint8_t>& expected_bytes) {
    file_provider.add_source("main.asm", asm_code);
    bool success = true;
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::runtime_error& e) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Compilation failed with an exception for '" << asm_code << "': " << e.what() << "\n";
        tests_failed++;
        return;
    }

    auto blocks = assembler.get_blocks();
    
    size_t compiled_size = 0;
    if (!blocks.empty()) {
        uint16_t next_addr = blocks[0].start_address;
        for (const auto& block : blocks) {
            if (block.start_address != next_addr) break;
            compiled_size += block.size;
            next_addr += block.size;
        }
    }

    if (compiled_size != expected_bytes.size()) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Incorrect compiled size for '" << asm_code << "'.\n";
        std::cerr << "  Expected size: " << expected_bytes.size() << ", Got: " << compiled_size << "\n";
        tests_failed++;
        return;
    }

    uint16_t start_address = blocks.empty() ? 0x0000 : blocks[0].start_address;
    for (size_t i = 0; i < expected_bytes.size(); ++i) {
        if (bus.peek(start_address + i) != expected_bytes[i]) {
            // ... (error reporting logic from ASSERT_CODE)
            tests_failed++;
            return;
        }
    }
    tests_passed++;
}

inline void ASSERT_CODE(const std::string& asm_code, const std::vector<uint8_t>& expected_bytes) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    ASSERT_CODE_WITH_OPTS(asm_code, expected_bytes, config);
}

inline void ASSERT_BLOCKS(const std::string& asm_code, const std::map<uint16_t, std::vector<uint8_t>>& expected_blocks) {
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

    auto compiled_blocks = assembler.get_blocks();
    
    // Merge contiguous compiled blocks for comparison
    std::vector<Z80::Assembler<Z80::StandardBus>::BlockInfo> merged_blocks;
    if (!compiled_blocks.empty()) {
        merged_blocks.push_back(compiled_blocks[0]);
        for (size_t i = 1; i < compiled_blocks.size(); ++i) {
            auto& last = merged_blocks.back();
            const auto& curr = compiled_blocks[i];
            if (last.start_address + last.size == curr.start_address) {
                last.size += curr.size;
            } else {
                merged_blocks.push_back(curr);
            }
        }
    }

    if (merged_blocks.size() != expected_blocks.size()) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Incorrect number of compiled blocks for '" << asm_code << "'.\n";
        std::cerr << "  Expected: " << expected_blocks.size() << ", Got: " << merged_blocks.size() << "\n";
        tests_failed++;
        return;
    }

    for (const auto& compiled_block : merged_blocks) {
        uint16_t start_address = compiled_block.start_address;
        if (expected_blocks.find(start_address) == expected_blocks.end()) {
            std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
            std::cerr << "Assertion failed: Unexpected compiled block at address 0x" << std::hex << start_address << "\n";
            tests_failed++;
            continue;
        }

        const auto& expected_bytes = expected_blocks.at(start_address);
        if (compiled_block.size != expected_bytes.size()) {
            std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
            std::cerr << "Assertion failed: Incorrect size for block at 0x" << std::hex << start_address << ".\n";
            std::cerr << "  Expected size: " << expected_bytes.size() << ", Got: " << compiled_block.size << "\n";
            tests_failed++;
            continue;
        }

        for (size_t i = 0; i < expected_bytes.size(); ++i) {
            if (bus.peek(start_address + i) != expected_bytes[i]) {
                std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
                std::cerr << "Assertion failed: Byte mismatch in block at 0x" << std::hex << start_address << " for '" << asm_code << "'\n";
                tests_failed++;
                return; // End after the first error in the block
            }
        }
    }
    tests_passed++;
}

inline void CHECK_TEST(bool condition, const std::string& name) {
    if (condition)
        tests_passed++;
    else {
        std::cerr << "Assertion failed: " << name << "\n";
        tests_failed++;
    }
}

inline void ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS(const std::string& asm_code, const Z80::Assembler<Z80::StandardBus>::Config& config, const std::string& expected_message) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", asm_code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider, config);
    bool success = true;
    std::string error;
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::runtime_error& e) {
        success = false;
        error = e.what();
    }
    if (success) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Compilation succeeded but was expected to fail with '" << expected_message << "'.\n";
        tests_failed++;
    } else if (error.find(expected_message) == std::string::npos) {
        std::cerr << "Failing code:\n---\n" << asm_code << "\n---\n";
        std::cerr << "Assertion failed: Expected error containing '" << expected_message << "', got: " << error << "\n";
        tests_failed++;
    } else {
        tests_passed++;
    }
}

inline void ASSERT_COMPILE_FAILS_WITH_MESSAGE(const std::string& asm_code, const std::string& expected_message) {
    Z80::Assembler<Z80::StandardBus>::Config config;
    ASSERT_COMPILE_FAILS_WITH_MESSAGE_AND_OPTS(asm_code, config, expected_message);
}

template<typename T>
std::string to_binary_string(T n) {
    if (n == 0) return "0";
    std::string binary;
    constexpr size_t bits = sizeof(T) * 8;
    for (size_t i = 0; i < bits; ++i) {
        if ((n >> (bits - 1 - i)) & 1) {
            binary += '1';
        } else if (!binary.empty()) {
            binary += '0';
        }
    }
    return binary.empty() ? "0" : binary;
}

struct ImmediateTestFormatter {
    template <typename T>
    static std::string hex(T value) {
        unsigned long magnitude = value < 0 ? static_cast<unsigned long>(-static_cast<long>(value)) : static_cast<unsigned long>(value);
        char digits[32];
        int length = 0;
        do {
            int digit = static_cast<int>(magnitude % 16);
            digits[length++] = static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10);
            magnitude /= 16;
        } while (magnitude != 0);
        std::string result;
        if (value < 0) result.push_back('-');
        result += "0x";
        while (length > 0) result.push_back(digits[--length]);
        return result;
    }

    template <typename T>
    static std::vector<std::string> formats(T value) {
        std::string decimal = std::to_string(value);
        std::string hexadecimal = hex(value);
        std::string binary = "0b" + to_binary_string(value < 0 ? -value : value);
        if (value < 0) binary.insert(0, "-");
        return {decimal, hexadecimal, binary};
    }
};

inline bool compiled_code_matches(const std::string& asm_code, const std::vector<uint8_t>& expected_bytes) {
    Z80::StandardBus bus;
    MockFileProvider file_provider;
    file_provider.add_source("main.asm", asm_code);
    Z80::Assembler<Z80::StandardBus> assembler(&bus, &file_provider);
    try {
        assembler.compile("main.asm", 0x0000);
    } catch (const std::runtime_error&) {
        return false;
    }
    auto blocks = assembler.get_blocks();
    size_t compiled_size = 0;
    if (!blocks.empty()) {
        uint16_t next_addr = blocks[0].start_address;
        for (const auto& block : blocks) {
            if (block.start_address != next_addr) break;
            compiled_size += block.size;
            next_addr += block.size;
        }
    }
    if (compiled_size != expected_bytes.size()) return false;
    uint16_t start_address = blocks.empty() ? 0x0000 : blocks[0].start_address;
    for (size_t i = 0; i < expected_bytes.size(); ++i) {
        if (bus.peek(start_address + i) != expected_bytes[i]) return false;
    }
    return true;
}

class ImmediateBatch {
public:
    explicit ImmediateBatch(size_t limit) : m_limit(limit) {
        m_code.reserve(limit * 32);
        m_expected.reserve(limit * 4);
    }

    void add(const std::string& code, const std::vector<uint8_t>& bytes) {
        m_code += code;
        m_code += '\n';
        m_expected.insert(m_expected.end(), bytes.begin(), bytes.end());
        ++m_count;
        if (m_count >= m_limit) flush();
    }

    void flush() {
        if (m_count == 0) return;
        if (compiled_code_matches(m_code, m_expected))
            tests_passed += static_cast<int>(m_count);
        else
            ASSERT_CODE(m_code, m_expected);
        m_code.clear();
        m_expected.clear();
        m_count = 0;
    }

private:
    size_t m_limit;
    size_t m_count = 0;
    std::string m_code;
    std::vector<uint8_t> m_expected;
};

inline void TEST_IMMEDIATE_8BIT(const std::string& instruction_format, const std::vector<uint8_t>& opcode_prefix) {
    ImmediateBatch batch(8192);
    auto test_value = [&](int value) {
        for (const auto& value_str : ImmediateTestFormatter::formats(value)) {
            std::string code = instruction_format;
            size_t pos = code.find("{}");
            if (pos != std::string::npos) code.replace(pos, 2, value_str);
            std::vector<uint8_t> expected_bytes = opcode_prefix;
            expected_bytes.push_back(static_cast<uint8_t>(value));
            batch.add(code, expected_bytes);
        }
    };
    for (int i = 0; i <= 255; ++i) test_value(i);
    for (int i = -128; i < 0; ++i) test_value(i);
    batch.flush();
}

inline void TEST_IMMEDIATE_16BIT(const std::string& instruction_format, const std::vector<uint8_t>& opcode_prefix) {
    constexpr long total_values = 65536 + 32768;
    unsigned thread_count = std::max(1u, std::min<unsigned>(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    std::mutex failure_mutex;
    std::vector<std::pair<std::string, std::vector<uint8_t>>> failures;
    std::atomic<int> passed_total{0};
    for (unsigned thread_index = 0; thread_index < thread_count; ++thread_index) {
        long begin = total_values * static_cast<long>(thread_index) / static_cast<long>(thread_count);
        long end = total_values * static_cast<long>(thread_index + 1) / static_cast<long>(thread_count);
        workers.emplace_back([&, begin, end]() {
            std::string code;
            std::vector<uint8_t> expected;
            code.reserve(4096 * 32);
            expected.reserve(4096 * 4);
            size_t count = 0;
            int local_passed = 0;
            auto flush = [&]() {
                if (count == 0) return;
                if (compiled_code_matches(code, expected)) {
                    local_passed += static_cast<int>(count);
                } else {
                    std::lock_guard<std::mutex> lock(failure_mutex);
                    failures.emplace_back(code, expected);
                }
                code.clear();
                expected.clear();
                count = 0;
            };
            for (long index = begin; index < end; ++index) {
                long value = index <= 65535 ? index : index - total_values;
                for (const auto& value_str : ImmediateTestFormatter::formats(value)) {
                    std::string line = instruction_format;
                    size_t pos = line.find("{}");
                    if (pos != std::string::npos) line.replace(pos, 2, value_str);
                    code += line;
                    code += '\n';
                    expected.insert(expected.end(), opcode_prefix.begin(), opcode_prefix.end());
                    expected.push_back(static_cast<uint8_t>(value & 0xFF));
                    expected.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
                    ++count;
                    if (count >= 4096) flush();
                }
            }
            flush();
            passed_total.fetch_add(local_passed, std::memory_order_relaxed);
        });
    }
    for (auto& worker : workers) worker.join();
    tests_passed += passed_total.load(std::memory_order_relaxed);
    for (auto& failure : failures)
        ASSERT_CODE(failure.first, failure.second);
}

inline void TEST_INDEXED_IMMEDIATE_8BIT(const std::string& instruction_format, uint8_t prefix, uint8_t opcode, bool full_test = false) {
    ImmediateBatch batch(8192);
    auto test_displacement = [&](int d) {
        std::vector<std::string> d_formats;
        d_formats.push_back((d >= 0 ? "+" : "") + std::to_string(d));
        std::string hex_displacement = ImmediateTestFormatter::hex(d);
        if (d >= 0) hex_displacement.insert(0, "+");
        d_formats.push_back(hex_displacement);
        auto test_value_n = [&](int n) {
            std::vector<std::string> n_formats = ImmediateTestFormatter::formats(n);
            for (const auto& d_str : d_formats) {
                for (const auto& n_str : n_formats) {
                    std::string code = instruction_format;
                    size_t pos_d = code.find("{d}");
                    if (pos_d != std::string::npos) code.replace(pos_d, 3, d_str);
                    size_t pos_n = code.find("{n}");
                    if (pos_n != std::string::npos) code.replace(pos_n, 3, n_str);
                    std::vector<uint8_t> expected_bytes;
                    if (prefix) expected_bytes.push_back(prefix);
                    expected_bytes.push_back(opcode);
                    expected_bytes.push_back(static_cast<uint8_t>(d));
                    expected_bytes.push_back(static_cast<uint8_t>(n));
                    batch.add(code, expected_bytes);
                }
            }
        };
        for (int i = 0; i <= 255; ++i) test_value_n(i);
    };
    if (full_test) {
        for (int d = -128; d <= 127; ++d) test_displacement(d);
    } else {
        int representative_displacements[] = {0, 1, -1, 10, -20, 127, -128};
        for (int d : representative_displacements) test_displacement(d);
    }
    batch.flush();
}

class TestAssembler : public Z80::Assembler<Z80::StandardBus> {
public:
    using Z80::Assembler<Z80::StandardBus>::Assembler;
    using BasePolicy = typename Z80::Assembler<Z80::StandardBus>::BasePolicy;

    using OperatorInfo = typename Z80::Assembler<Z80::StandardBus>::Expressions::OperatorInfo;
    using Value = typename Z80::Assembler<Z80::StandardBus>::Expressions::Value;
    using FunctionInfo = typename Z80::Assembler<Z80::StandardBus>::Expressions::FunctionInfo;
    using IPhasePolicy = typename Z80::Assembler<Z80::StandardBus>::IPhasePolicy;
    using Strings = typename Z80::Assembler<Z80::StandardBus>::Strings;
    using Expressions = typename Z80::Assembler<Z80::StandardBus>::Expressions;

    using Context = typename Z80::Assembler<Z80::StandardBus>::Context;

    // Expose report_error for testing purposes
    void report_error(const std::string& message) const override {
        Z80::Assembler<Z80::StandardBus>::report_error(message);
    }

    void public_add_custom_operator(const std::string& op_string, const OperatorInfo& op_info) {
        add_custom_operator(op_string, op_info);
    }

    void public_add_custom_function(const std::string& func_name, const FunctionInfo& func_info) {
        add_custom_function(func_name, func_info);
    }

    void public_add_custom_constant(const std::string& const_name, double value) {
        add_custom_constant(const_name, value);
    }

    void public_add_custom_directive(const std::string& name, std::function<void(IPhasePolicy&, const std::vector<typename Strings::Tokens::Token>&)> func) {
        add_custom_directive(name, func);
    }

    static void fourty_two_handler(IPhasePolicy& policy, const std::vector<typename Strings::Tokens::Token>& args) {
        if (!args.empty()) {
            static_cast<TestAssembler&>(policy.context().assembler).report_error("FOURTY_TWO does not take arguments");
        }
        policy.on_assemble({42}, false);
    }

    static void fill_handler(IPhasePolicy& policy, const std::vector<typename Strings::Tokens::Token>& args) {
        if (args.size() != 2) {
            static_cast<TestAssembler&>(policy.context().assembler).report_error("FILL requires 2 arguments: count and value");
        }
        Expressions expr_eval(policy);
        int64_t count, value;
        if (!expr_eval.evaluate(args[0].original(), count) || !expr_eval.evaluate(args[1].original(), value)) {
            static_cast<TestAssembler&>(policy.context().assembler).report_error("Invalid arguments for FILL");
        }
        std::vector<uint8_t> bytes(count, (uint8_t)value);
        policy.on_assemble(bytes, false);
    }

    static void run_internal_tests() {
        // Immediate tests
        {
            using Immediate = Z80::Assembler<Z80::StandardBus>::Immediate;
            Immediate i(10);
            if (i.getRawBytes() != 10) throw std::runtime_error("Immediate::getRawBytes failed for int");
            Immediate d(1.5);
            uint64_t raw;
            double v = 1.5;
            std::memcpy(&raw, &v, sizeof(double));
            if (d.getRawBytes() != raw) throw std::runtime_error("Immediate::getRawBytes failed for double");
            
            // Exceptions
            try { auto x = i / Immediate(0); (void)x; throw std::runtime_error("Division by zero failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i % Immediate(0); (void)x; throw std::runtime_error("Modulo by zero failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i & d; (void)x; throw std::runtime_error("Bitwise AND float failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i | d; (void)x; throw std::runtime_error("Bitwise OR float failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i ^ d; (void)x; throw std::runtime_error("Bitwise XOR float failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i << d; (void)x; throw std::runtime_error("Bitwise SHL float failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = i >> d; (void)x; throw std::runtime_error("Bitwise SHR float failed to throw"); } catch (const std::runtime_error&) {}
            try { auto x = ~d; (void)x; throw std::runtime_error("Bitwise NOT float failed to throw"); } catch (const std::runtime_error&) {}
            
            std::stringstream ss;
            ss << i;
            if (ss.str() != "10") throw std::runtime_error("Immediate operator<< int failed");
            ss.str("");
            ss << d;
            if (ss.str() != "1.5") throw std::runtime_error("Immediate operator<< double failed");
        }
        
        // Tokens tests
        {
            using Token = typename Strings::Tokens::Token;
            Token t("123");
            int64_t val;
            if (!t.to_number(val)) throw std::runtime_error("Token::to_number failed");
            if (val != 123) throw std::runtime_error("Token::to_number wrong value");
            
            // Test cache
            if (!t.to_number(val)) throw std::runtime_error("Token::to_number cache failed");
            
            Token t2("abc");
            if (t2.to_number(val)) throw std::runtime_error("Token::to_number should fail for abc");
            if (t2.to_number(val)) throw std::runtime_error("Token::to_number cache should fail for abc");
            
            if (!t.matches([](char c){ return isdigit(c); })) throw std::runtime_error("Token::matches failed");
            
            std::regex re("\\d+");
            if (!t.matches_regex(re)) throw std::runtime_error("Token::matches_regex failed");
            
            // Test Tokens class
            typename Strings::Tokens tokens;
            tokens.process("A B");
            try {
                auto x = tokens[2];
                (void)x;
                throw std::runtime_error("Tokens::operator[] did not throw");
            } catch (const std::out_of_range&) {}
            
            tokens.remove(100); // Should not crash
        }
    }
};

#endif // ASSEMBLER_TEST_COMMON_H
