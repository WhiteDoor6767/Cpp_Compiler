#include "x64c/parser.hpp"

#include <format>
#include <optional>
#include <vector>

namespace x64c {

namespace {

struct BindingPower {
    int left;
    int right;
    BinaryOp op;
};

constexpr int kPrefixBp = 13;

constexpr std::optional<BindingPower> infix_binding_power(TokenKind kind) noexcept {
    switch (kind) {
    case TokenKind::OrOr: return BindingPower{1, 2, BinaryOp::Or};
    case TokenKind::AndAnd: return BindingPower{3, 4, BinaryOp::And};
    case TokenKind::EqEq: return BindingPower{5, 6, BinaryOp::Eq};
    case TokenKind::BangEq: return BindingPower{5, 6, BinaryOp::Neq};
    case TokenKind::Lt: return BindingPower{7, 8, BinaryOp::Lt};
    case TokenKind::LtEq: return BindingPower{7, 8, BinaryOp::Le};
    case TokenKind::Gt: return BindingPower{7, 8, BinaryOp::Gt};
    case TokenKind::GtEq: return BindingPower{7, 8, BinaryOp::Ge};
    case TokenKind::Plus: return BindingPower{9, 10, BinaryOp::Add};
    case TokenKind::Minus: return BindingPower{9, 10, BinaryOp::Sub};
    case TokenKind::Star: return BindingPower{11, 12, BinaryOp::Mul};
    case TokenKind::Slash: return BindingPower{11, 12, BinaryOp::Div};
    case TokenKind::Percent: return BindingPower{11, 12, BinaryOp::Mod};
    default: return std::nullopt;
    }
}

ParseError make_error(const Token& tok, std::string msg) {
    return ParseError{.line = tok.line, .col = tok.col, .message = std::move(msg)};
}

} // namespace

Parser::Parser(std::string_view source, Arena& arena) : lexer_(source), arena_(arena) {
    cur_ = lexer_.next();
    next_ = lexer_.next();
}

Token Parser::advance() noexcept {
    Token prev = cur_;
    cur_ = next_;
    next_ = lexer_.next();
    return prev;
}

bool Parser::match(TokenKind kind) noexcept {
    if (!check(kind)) {
        return false;
    }
    advance();
    return true;
}

std::expected<Token, ParseError> Parser::expect(TokenKind kind, std::string_view what) {
    if (check(kind)) {
        return advance();
    }
    return std::unexpected(make_error(
        cur_, std::format("expected {}, got '{}'", what, token_kind_name(cur_.kind))));
}

std::expected<Program, ParseError> Parser::parse_program() {
    std::vector<FnDecl*> fns;
    while (!check(TokenKind::Eof)) {
        auto fn = parse_function();
        if (!fn) {
            return std::unexpected(fn.error());
        }
        fns.push_back(*fn);
    }
    return Program{.functions = arena_.alloc_span(fns)};
}

std::expected<FnDecl*, ParseError> Parser::parse_function() {
    const Token start_tok = cur_;
    const bool is_extern = match(TokenKind::KwExtern);

    auto fn_tok = expect(TokenKind::KwFn, "'fn'");
    if (!fn_tok) return std::unexpected(fn_tok.error());

    auto name_tok = expect(TokenKind::Ident, "function name");
    if (!name_tok) return std::unexpected(name_tok.error());

    auto lp = expect(TokenKind::LParen, "'('");
    if (!lp) return std::unexpected(lp.error());

    std::vector<Param> params;
    bool is_variadic = false;
    if (!check(TokenKind::RParen)) {
        do {
            if (is_extern && match(TokenKind::Ellipsis)) {
                is_variadic = true;
                break;
            }
            auto p_name = expect(TokenKind::Ident, "parameter name");
            if (!p_name) return std::unexpected(p_name.error());
            auto colon = expect(TokenKind::Colon, "':'");
            if (!colon) return std::unexpected(colon.error());
            auto p_type = parse_type();
            if (!p_type) return std::unexpected(p_type.error());
            params.push_back(Param{
                .name = p_name->lexeme,
                .type = *p_type,
                .line = p_name->line,
                .col = p_name->col,
            });
        } while (match(TokenKind::Comma));
    }

    auto rp = expect(TokenKind::RParen, "')'");
    if (!rp) return std::unexpected(rp.error());

    auto arrow = expect(TokenKind::Arrow, "'->'");
    if (!arrow) return std::unexpected(arrow.error());

    auto ret_type = parse_type();
    if (!ret_type) return std::unexpected(ret_type.error());

    Stmt* body = nullptr;
    if (is_extern) {
        auto semi = expect(TokenKind::Semi, "';'");
        if (!semi) return std::unexpected(semi.error());
    } else {
        auto parsed_body = parse_block();
        if (!parsed_body) return std::unexpected(parsed_body.error());
        body = *parsed_body;
    }

    return arena_.alloc<FnDecl>(FnDecl{
        .name = name_tok->lexeme,
        .params = arena_.alloc_span(params),
        .return_type = *ret_type,
        .body = body,
        .is_extern = is_extern,
        .is_variadic = is_variadic,
        .line = start_tok.line,
        .col = start_tok.col,
    });
}

std::expected<TypeKind, ParseError> Parser::parse_type() {
    if (match(TokenKind::KwI64)) return TypeKind::I64;
    if (match(TokenKind::KwBool)) return TypeKind::Bool;
    if (match(TokenKind::KwStr)) return TypeKind::Str;
    return std::unexpected(make_error(
        cur_, std::format("expected type ('i64', 'bool', or 'str'), got '{}'", cur_.lexeme)));
}

std::expected<Stmt*, ParseError> Parser::parse_stmt() {
    if (check(TokenKind::LBrace)) return parse_block();
    if (check(TokenKind::KwLet)) return parse_let();
    if (check(TokenKind::KwReturn)) return parse_return();
    if (check(TokenKind::KwIf)) return parse_if();
    if (check(TokenKind::KwWhile)) return parse_while();

    // LL(2): distinguish `ident = expr;` from `expr;` (including `foo();`)
    if (check(TokenKind::Ident) && next_.kind == TokenKind::Assign) {
        Token name_tok = advance();
        advance(); // '='
        auto val = parse_expr(0);
        if (!val) return std::unexpected(val.error());
        auto semi = expect(TokenKind::Semi, "';'");
        if (!semi) return std::unexpected(semi.error());
        return arena_.alloc<Stmt>(Stmt{
            .kind = Stmt::Kind::Assign,
            .line = name_tok.line,
            .col = name_tok.col,
            .data = Stmt::Payload{.assign = {.name = name_tok.lexeme, .value = *val}},
        });
    }

    const Token start_tok = cur_;
    auto expr = parse_expr(0);
    if (!expr) return std::unexpected(expr.error());
    auto semi = expect(TokenKind::Semi, "';'");
    if (!semi) return std::unexpected(semi.error());

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::ExprStmt,
        .line = start_tok.line,
        .col = start_tok.col,
        .data = Stmt::Payload{.expr_stmt = {.expr = *expr}},
    });
}

std::expected<Stmt*, ParseError> Parser::parse_block() {
    auto lb = expect(TokenKind::LBrace, "'{'");
    if (!lb) return std::unexpected(lb.error());

    std::vector<Stmt*> stmts;
    while (!check(TokenKind::RBrace) && !check(TokenKind::Eof)) {
        auto s = parse_stmt();
        if (!s) return std::unexpected(s.error());
        stmts.push_back(*s);
    }

    auto rb = expect(TokenKind::RBrace, "'}'");
    if (!rb) return std::unexpected(rb.error());

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::Block,
        .line = lb->line,
        .col = lb->col,
        .data = Stmt::Payload{.block = {.stmts = arena_.alloc_span(stmts)}},
    });
}

std::expected<Stmt*, ParseError> Parser::parse_let() {
    Token kw = advance(); // 'let'
    auto name = expect(TokenKind::Ident, "variable name");
    if (!name) return std::unexpected(name.error());
    auto colon = expect(TokenKind::Colon, "':'");
    if (!colon) return std::unexpected(colon.error());
    auto type = parse_type();
    if (!type) return std::unexpected(type.error());
    auto eq = expect(TokenKind::Assign, "'='");
    if (!eq) return std::unexpected(eq.error());
    auto init = parse_expr(0);
    if (!init) return std::unexpected(init.error());
    auto semi = expect(TokenKind::Semi, "';'");
    if (!semi) return std::unexpected(semi.error());

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::Let,
        .line = kw.line,
        .col = kw.col,
        .data = Stmt::Payload{
            .let = {.name = name->lexeme, .type = *type, .init = *init}},
    });
}

std::expected<Stmt*, ParseError> Parser::parse_return() {
    Token kw = advance(); // 'return'
    auto val = parse_expr(0);
    if (!val) return std::unexpected(val.error());
    auto semi = expect(TokenKind::Semi, "';'");
    if (!semi) return std::unexpected(semi.error());

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::Return,
        .line = kw.line,
        .col = kw.col,
        .data = Stmt::Payload{.ret = {.value = *val}},
    });
}

std::expected<Stmt*, ParseError> Parser::parse_if() {
    Token kw = advance(); // 'if'
    auto lp = expect(TokenKind::LParen, "'('");
    if (!lp) return std::unexpected(lp.error());
    auto cond = parse_expr(0);
    if (!cond) return std::unexpected(cond.error());
    auto rp = expect(TokenKind::RParen, "')'");
    if (!rp) return std::unexpected(rp.error());
    auto then_branch = parse_block();
    if (!then_branch) return std::unexpected(then_branch.error());

    Stmt* else_branch = nullptr;
    if (match(TokenKind::KwElse)) {
        if (check(TokenKind::KwIf)) {
            auto elif_stmt = parse_if();
            if (!elif_stmt) return std::unexpected(elif_stmt.error());
            else_branch = *elif_stmt;
        } else {
            auto eb = parse_block();
            if (!eb) return std::unexpected(eb.error());
            else_branch = *eb;
        }
    }

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::If,
        .line = kw.line,
        .col = kw.col,
        .data = Stmt::Payload{
            .if_stmt = {.cond = *cond, .then_branch = *then_branch, .else_branch = else_branch}},
    });
}

std::expected<Stmt*, ParseError> Parser::parse_while() {
    Token kw = advance(); // 'while'
    auto lp = expect(TokenKind::LParen, "'('");
    if (!lp) return std::unexpected(lp.error());
    auto cond = parse_expr(0);
    if (!cond) return std::unexpected(cond.error());
    auto rp = expect(TokenKind::RParen, "')'");
    if (!rp) return std::unexpected(rp.error());
    auto body = parse_block();
    if (!body) return std::unexpected(body.error());

    return arena_.alloc<Stmt>(Stmt{
        .kind = Stmt::Kind::While,
        .line = kw.line,
        .col = kw.col,
        .data = Stmt::Payload{.while_stmt = {.cond = *cond, .body = *body}},
    });
}

std::expected<Expr*, ParseError> Parser::parse_expr(int min_bp) {
    auto lhs = parse_prefix();
    if (!lhs) return std::unexpected(lhs.error());

    while (true) {
        const auto bp = infix_binding_power(cur_.kind);
        if (!bp || bp->left < min_bp) {
            break;
        }
        const Token op_tok = advance();
        auto rhs = parse_expr(bp->right);
        if (!rhs) return std::unexpected(rhs.error());

        lhs = arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::Binary,
            .line = op_tok.line,
            .col = op_tok.col,
            .data = Expr::Payload{.binary = {.op = bp->op, .lhs = *lhs, .rhs = *rhs}},
        });
    }
    return lhs;
}

std::expected<Expr*, ParseError> Parser::parse_prefix() {
    const Token tok = cur_;
    if (match(TokenKind::IntLit)) {
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::IntLit,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.int_val = tok.int_value},
        });
    }
    if (match(TokenKind::KwTrue)) {
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::BoolLit,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.bool_val = true},
        });
    }
    if (match(TokenKind::KwFalse)) {
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::BoolLit,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.bool_val = false},
        });
    }
    if (match(TokenKind::StringLit)) {
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::StrLit,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.str_val = tok.lexeme},
        });
    }
    if (match(TokenKind::Ident)) {
        if (check(TokenKind::LParen)) {
            return parse_call(tok);
        }
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::Var,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.var_name = tok.lexeme},
        });
    }
    if (match(TokenKind::LParen)) {
        auto inner = parse_expr(0);
        if (!inner) return std::unexpected(inner.error());
        auto rp = expect(TokenKind::RParen, "')'");
        if (!rp) return std::unexpected(rp.error());
        return inner;
    }
    if (match(TokenKind::Minus)) {
        auto operand = parse_expr(kPrefixBp);
        if (!operand) return std::unexpected(operand.error());
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::Unary,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.unary = {.op = UnaryOp::Neg, .operand = *operand}},
        });
    }
    if (match(TokenKind::Bang)) {
        auto operand = parse_expr(kPrefixBp);
        if (!operand) return std::unexpected(operand.error());
        return arena_.alloc<Expr>(Expr{
            .kind = Expr::Kind::Unary,
            .line = tok.line,
            .col = tok.col,
            .data = Expr::Payload{.unary = {.op = UnaryOp::Not, .operand = *operand}},
        });
    }

    return std::unexpected(make_error(
        tok, std::format("unexpected token '{}' in expression", token_kind_name(tok.kind))));
}

std::expected<Expr*, ParseError> Parser::parse_call(const Token& name_tok) {
    advance(); // '('
    std::vector<Expr*> args;
    if (!check(TokenKind::RParen)) {
        do {
            auto arg = parse_expr(0);
            if (!arg) return std::unexpected(arg.error());
            args.push_back(*arg);
        } while (match(TokenKind::Comma));
    }
    auto rp = expect(TokenKind::RParen, "')'");
    if (!rp) return std::unexpected(rp.error());

    return arena_.alloc<Expr>(Expr{
        .kind = Expr::Kind::Call,
        .line = name_tok.line,
        .col = name_tok.col,
        .data = Expr::Payload{
            .call = {.callee = name_tok.lexeme, .args = arena_.alloc_span(args)}},
    });
}

} // namespace x64c