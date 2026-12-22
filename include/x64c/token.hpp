#pragma once

#include <cstdint>
#include <string_view>

namespace x64c {

enum class TokenKind : uint8_t {
    Eof = 0,
    Invalid,

    IntLit,
    StringLit,
    Ident,

    KwFn,
    KwExtern,
    KwLet,
    KwReturn,
    KwIf,
    KwElse,
    KwWhile,
    KwI64,
    KwBool,
    KwStr,
    KwTrue,
    KwFalse,

    LParen,
    RParen,
    LBrace,
    RBrace,
    Colon,
    Semi,
    Comma,
    Arrow,
    Ellipsis,

    Assign,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    EqEq,
    BangEq,
    Lt,
    LtEq,
    Gt,
    GtEq,
    Bang,
    AndAnd,
    OrOr,
};

struct Token {
    TokenKind kind = TokenKind::Invalid;
    std::string_view lexeme{};
    int64_t int_value = 0;
    uint32_t line = 1;
    uint32_t col = 1;
};

[[nodiscard]] constexpr std::string_view token_kind_name(TokenKind kind) noexcept {
    switch (kind) {
    case TokenKind::Eof: return "Eof";
    case TokenKind::Invalid: return "Invalid";
    case TokenKind::IntLit: return "IntLit";
    case TokenKind::StringLit: return "StringLit";
    case TokenKind::Ident: return "Ident";
    case TokenKind::KwFn: return "fn";
    case TokenKind::KwExtern: return "extern";
    case TokenKind::KwLet: return "let";
    case TokenKind::KwReturn: return "return";
    case TokenKind::KwIf: return "if";
    case TokenKind::KwElse: return "else";
    case TokenKind::KwWhile: return "while";
    case TokenKind::KwI64: return "i64";
    case TokenKind::KwBool: return "bool";
    case TokenKind::KwStr: return "str";
    case TokenKind::KwTrue: return "true";
    case TokenKind::KwFalse: return "false";
    case TokenKind::LParen: return "(";
    case TokenKind::RParen: return ")";
    case TokenKind::LBrace: return "{";
    case TokenKind::RBrace: return "}";
    case TokenKind::Colon: return ":";
    case TokenKind::Semi: return ";";
    case TokenKind::Comma: return ",";
    case TokenKind::Arrow: return "->";
    case TokenKind::Ellipsis: return "...";
    case TokenKind::Assign: return "=";
    case TokenKind::Plus: return "+";
    case TokenKind::Minus: return "-";
    case TokenKind::Star: return "*";
    case TokenKind::Slash: return "/";
    case TokenKind::Percent: return "%";
    case TokenKind::EqEq: return "==";
    case TokenKind::BangEq: return "!=";
    case TokenKind::Lt: return "<";
    case TokenKind::LtEq: return "<=";
    case TokenKind::Gt: return ">";
    case TokenKind::GtEq: return ">=";
    case TokenKind::Bang: return "!";
    case TokenKind::AndAnd: return "&&";
    case TokenKind::OrOr: return "||";
    }
    return "Unknown";
}

} // namespace x64c