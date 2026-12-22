#pragma once

#include "x64c/ast.hpp"

#include <cstdint>
#include <expected>
#include <string>

namespace x64c {

struct SemaError {
    uint32_t line = 0;
    uint32_t col = 0;
    std::string message;
};

class Sema {
public:
    [[nodiscard]] std::expected<void, SemaError> check(const Program& program) const;
};

} // namespace x64c