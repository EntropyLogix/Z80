// Copyright (c) 2025-2026 Adam Szulc
// MIT License
#include "AssemblerTestCommon.h"

int main() {
    std::cout << "=============================\n";
    std::cout << "  Running Z80Assembler Tests \n";
    std::cout << "=============================\n";

    run_all_tests();

    std::cout << "\n=============================\n";
    std::cout << "Test summary:\n";
    std::cout << "  Passed: " << tests_passed << "\n";
    std::cout << "  Failed: " << tests_failed << "\n";
    std::cout << "=============================\n";

    return (tests_failed > 0) ? 1 : 0;
}
