#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

namespace x64c {

enum class TypeKind : uint8_t {
    I64,
    Bool,
};

enum class UnaryOp : uint8_t {
    Neg,
    Not,
};

enum class BinaryOp : uint8_t {
    Add,
    Sub,
    Mul,
    Div,
    Mod,
    Eq,
    Neq,
    Lt,
    Le,
    Gt,
    Ge,
    And,
    Or,
};

struct Expr {
    enum class Kind : uint8_t {
        IntLit,
        BoolLit,
        Var,
        Unary,
        Binary,
    };

    struct UnaryData {
        UnaryOp op;
        Expr* operand;
    };

    struct BinaryData {
        BinaryOp op;
        Expr* lhs;
        Expr* rhs;
    };

    union Payload {
        int64_t int_val = 0;
        bool bool_val;
        std::string_view var_name;
        UnaryData unary;
        BinaryData binary;
    };

    Kind kind = Kind::IntLit;
    uint32_t line = 0;
    uint32_t col = 0;
    Payload data{};
};

static_assert(std::is_trivially_destructible_v<Expr>);

struct Stmt {
    enum class Kind : uint8_t {
        Let,
        Assign,
        Return,
        ExprStmt,
        Block,
    };

    struct LetData {
        std::string_view name;
        TypeKind type;
        Expr* init;
    };

    struct AssignData {
        std::string_view name;
        Expr* value;
    };

    struct ReturnData {
        Expr* value;
    };

    struct ExprData {
        Expr* expr = nullptr;
    };

    struct BlockData {
        std::span<Stmt*> stmts;
    };

    union Payload {
        ExprData expr_stmt{};
        LetData let;
        AssignData assign;
        ReturnData ret;
        BlockData block;
    };

    Kind kind = Kind::ExprStmt;
    uint32_t line = 0;
    uint32_t col = 0;
    Payload data{};
};

static_assert(std::is_trivially_destructible_v<Stmt>);

struct Param {
    std::string_view name;
    TypeKind type;
    uint32_t line;
    uint32_t col;
};

struct FnDecl {
    std::string_view name;
    std::span<Param> params;
    TypeKind return_type;
    Stmt* body;
    uint32_t line;
    uint32_t col;
};

struct Program {
    std::span<FnDecl*> functions;
};

static_assert(std::is_trivially_destructible_v<FnDecl>);

} // namespace x64c