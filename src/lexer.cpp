#include "x64c/lexer.hpp"

#include <charconv>

namespace x64c {

namespace {

constexpr bool is_ascii_alpha(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

constexpr bool is_ascii_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

constexpr bool is_ident_cont(char c) noexcept {
    return is_ascii_alpha(c) || is_ascii_digit(c);
}

constexpr TokenKind classify_keyword(std::string_view lex) noexcept {
    if (lex == "fn") return TokenKind::KwFn;
    if (lex == "extern") return TokenKind::KwExtern;
    if (lex == "let") return TokenKind::KwLet;
    if (lex == "return") return TokenKind::KwReturn;
    if (lex == "if") return TokenKind::KwIf;
    if (lex == "else") return TokenKind::KwElse;
    if (lex == "while") return TokenKind::KwWhile;
    if (lex == "i64") return TokenKind::KwI64;
    if (lex == "bool") return TokenKind::KwBool;
    if (lex == "str") return TokenKind::KwStr;
    if (lex == "true") return TokenKind::KwTrue;
    if (lex == "false") return TokenKind::KwFalse;
    return TokenKind::Ident;
}

} // namespace

char Lexer::peek(size_t offset) const noexcept {
    if (pos_ >= src_.size() || offset >= src_.size() - pos_) {
        return '\0';
    }
    return src_[pos_ + offset];
}

char Lexer::advance() noexcept {
    const char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

void Lexer::skip_whitespace_and_comments() noexcept {
    while (!at_end()) {
        const char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!at_end() && peek() != '\n') {
                advance();
            }
        } else {
            break;
        }
    }
}

Token Lexer::lex_ident_or_keyword(uint32_t start_line, uint32_t start_col) noexcept {
    const size_t start = pos_ - 1;
    while (!at_end() && is_ident_cont(peek())) {
        advance();
    }
    const std::string_view lex = src_.substr(start, pos_ - start);
    return Token{
        .kind = classify_keyword(lex),
        .lexeme = lex,
        .int_value = 0,
        .line = start_line,
        .col = start_col,
    };
}

Token Lexer::lex_number(uint32_t start_line, uint32_t start_col) noexcept {
    const size_t start = pos_ - 1;
    while (!at_end() && is_ascii_digit(peek())) {
        advance();
    }
    if (!at_end() && is_ident_cont(peek())) {
        while (!at_end() && is_ident_cont(peek())) {
            advance();
        }
        return Token{
            .kind = TokenKind::Invalid,
            .lexeme = src_.substr(start, pos_ - start),
            .int_value = 0,
            .line = start_line,
            .col = start_col,
        };
    }

    const std::string_view lex = src_.substr(start, pos_ - start);
    int64_t val = 0;
    const char* begin = lex.data();
    const char* end = lex.data() + lex.size();
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end) {
        return Token{
            .kind = TokenKind::Invalid,
            .lexeme = lex,
            .int_value = 0,
            .line = start_line,
            .col = start_col,
        };
    }

    return Token{
        .kind = TokenKind::IntLit,
        .lexeme = lex,
        .int_value = val,
        .line = start_line,
        .col = start_col,
    };
}

Token Lexer::lex_string(uint32_t start_line, uint32_t start_col) noexcept {
    const size_t content_start = pos_;
    bool valid = true;

    while (!at_end()) {
        const char c = peek();
        if (c == '"') {
            const std::string_view lex = src_.substr(content_start, pos_ - content_start);
            advance();
            if (!valid) {
                return Token{
                    .kind = TokenKind::Invalid,
                    .lexeme = src_.substr(content_start - 1, pos_ - (content_start - 1)),
                    .int_value = 0,
                    .line = start_line,
                    .col = start_col,
                };
            }
            return Token{
                .kind = TokenKind::StringLit,
                .lexeme = lex,
                .int_value = 0,
                .line = start_line,
                .col = start_col,
            };
        }
        if (c == '\n' || c == '\r') {
            break;
        }
        if (c == '\\') {
            advance();
            if (at_end()) {
                break;
            }
            const char esc = advance();
            if (esc != 'n' && esc != 't' && esc != 'r' && esc != '\\' && esc != '"') {
                valid = false;
            }
            continue;
        }
        advance();
    }

    return Token{
        .kind = TokenKind::Invalid,
        .lexeme = src_.substr(content_start - 1, pos_ - (content_start - 1)),
        .int_value = 0,
        .line = start_line,
        .col = start_col,
    };
}

Token Lexer::next() noexcept {
    skip_whitespace_and_comments();
    if (at_end()) {
        return Token{TokenKind::Eof, {}, 0, line_, col_};
    }

    const size_t start = pos_;
    const uint32_t start_line = line_;
    const uint32_t start_col = col_;
    const char c = advance();

    if (is_ascii_alpha(c)) {
        return lex_ident_or_keyword(start_line, start_col);
    }
    if (is_ascii_digit(c)) {
        return lex_number(start_line, start_col);
    }

    auto make_tok = [&](TokenKind kind) noexcept {
        return Token{kind, src_.substr(start, pos_ - start), 0, start_line, start_col};
    };

    switch (c) {
    case '"': return lex_string(start_line, start_col);
    case '(': return make_tok(TokenKind::LParen);
    case ')': return make_tok(TokenKind::RParen);
    case '{': return make_tok(TokenKind::LBrace);
    case '}': return make_tok(TokenKind::RBrace);
    case ':': return make_tok(TokenKind::Colon);
    case ';': return make_tok(TokenKind::Semi);
    case ',': return make_tok(TokenKind::Comma);
    case '+': return make_tok(TokenKind::Plus);
    case '*': return make_tok(TokenKind::Star);
    case '/': return make_tok(TokenKind::Slash);
    case '%': return make_tok(TokenKind::Percent);
    case '.':
        if (peek() == '.' && peek(1) == '.') {
            advance();
            advance();
            return make_tok(TokenKind::Ellipsis);
        }
        return make_tok(TokenKind::Invalid);
    case '-':
        if (peek() == '>') {
            advance();
            return make_tok(TokenKind::Arrow);
        }
        return make_tok(TokenKind::Minus);
    case '=':
        if (peek() == '=') {
            advance();
            return make_tok(TokenKind::EqEq);
        }
        return make_tok(TokenKind::Assign);
    case '!':
        if (peek() == '=') {
            advance();
            return make_tok(TokenKind::BangEq);
        }
        return make_tok(TokenKind::Bang);
    case '<':
        if (peek() == '=') {
            advance();
            return make_tok(TokenKind::LtEq);
        }
        return make_tok(TokenKind::Lt);
    case '>':
        if (peek() == '=') {
            advance();
            return make_tok(TokenKind::GtEq);
        }
        return make_tok(TokenKind::Gt);
    case '&':
        if (peek() == '&') {
            advance();
            return make_tok(TokenKind::AndAnd);
        }
        return make_tok(TokenKind::Invalid);
    case '|':
        if (peek() == '|') {
            advance();
            return make_tok(TokenKind::OrOr);
        }
        return make_tok(TokenKind::Invalid);
    default:
        return make_tok(TokenKind::Invalid);
    }
}

} // namespace x64c