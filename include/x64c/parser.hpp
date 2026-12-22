#pragma once

#include "x64c/arena.hpp"
#include "x64c/ast.hpp"
#include "x64c/lexer.hpp"

#include <cstdint>
#include <expected>
#include <string>

namespace x64c {

struct ParseError {
    uint32_t line = 0;
    uint32_t col = 0;
    std::string message;
};

class Parser {
public:
    Parser(std::string_view source, Arena& arena);

    [[nodiscard]] std::expected<Program, ParseError> parse_program();

private:
    Token advance() noexcept;
    [[nodiscard]] bool check(TokenKind kind) const noexcept { return cur_.kind == kind; }
    bool match(TokenKind kind) noexcept;
    [[nodiscard]] std::expected<Token, ParseError> expect(TokenKind kind,
                                                          std::string_view what);

    [[nodiscard]] std::expected<FnDecl*, ParseError> parse_function();
    [[nodiscard]] std::expected<TypeKind, ParseError> parse_type();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_stmt();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_block();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_let();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_return();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_if();
    [[nodiscard]] std::expected<Stmt*, ParseError> parse_while();

    [[nodiscard]] std::expected<Expr*, ParseError> parse_expr(int min_bp = 0);
    [[nodiscard]] std::expected<Expr*, ParseError> parse_prefix();
    [[nodiscard]] std::expected<Expr*, ParseError> parse_call(const Token& name_tok);

    Lexer lexer_;
    Arena& arena_;
    Token cur_;
    Token next_;
};

} // namespace x64c