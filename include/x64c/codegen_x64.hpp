#pragma once

#include "x64c/ir.hpp"

#include <cstdint>
#include <expected>
#include <string>

namespace x64c {

struct CodegenError {
    uint32_t line = 0;
    uint32_t col = 0;
    std::string message;
};

class CodegenX64 {
public:
    [[nodiscard]] std::expected<std::string, CodegenError> emit(const IRProgram& program);
};

} // namespace x64c