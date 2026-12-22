#pragma once

#include "x64c/token.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace x64c {

class Lexer {
public:
    explicit Lexer(std::string_view source) noexcept : src_(source) {}

    [[nodiscard]] Token next() noexcept;

private:
    [[nodiscard]] bool at_end() const noexcept { return pos_ >= src_.size(); }
    [[nodiscard]] char peek(size_t offset = 0) const noexcept;
    char advance() noexcept;
    void skip_whitespace_and_comments() noexcept;

    [[nodiscard]] Token lex_ident_or_keyword(uint32_t start_line, uint32_t start_col) noexcept;
    [[nodiscard]] Token lex_number(uint32_t start_line, uint32_t start_col) noexcept;
    [[nodiscard]] Token lex_string(uint32_t start_line, uint32_t start_col) noexcept;

    std::string_view src_;
    size_t pos_ = 0;
    uint32_t line_ = 1;
    uint32_t col_ = 1;
};

} // namespace x64c