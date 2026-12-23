// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

int main() {
    std::cout << "=============================\n";
    std::cout << "  Running Z80Assembler Tests \n";
    std::cout << "=============================\n";

    auto start_time = std::chrono::high_resolution_clock::now();

    run_all_tests();

    auto end_time = std::chrono::high_resolution_clock::now();
    long long total_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
    long long ms = total_ms % 1000;
    long long total_seconds = total_ms / 1000;
    long long seconds = total_seconds % 60;
    long long minutes = total_seconds / 60;

    std::cout << "\n=============================\n";
    std::cout << "Test summary:\n";
    std::cout << "  Passed: " << tests_passed << "\n";
    std::cout << "  Failed: " << tests_failed << "\n";
    std::cout << "  Duration: " << std::setfill('0') << std::setw(2) << minutes << "m "
              << std::setfill('0') << std::setw(2) << seconds << "s "
              << std::setw(3) << ms << "ms\n";
    std::cout << "=============================\n";

    return (tests_failed > 0) ? 1 : 0;
}
