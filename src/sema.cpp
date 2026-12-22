#include "x64c/sema.hpp"

#include <algorithm>
#include <format>
#include <ranges>
#include <unordered_map>
#include <vector>

namespace x64c {

namespace {

struct VarSymbol {
    std::string_view name;
    TypeKind type;
};

constexpr std::string_view type_name(TypeKind t) noexcept {
    switch (t) {
    case TypeKind::I64: return "i64";
    case TypeKind::Bool: return "bool";
    case TypeKind::Str: return "str";
    }
    return "unknown";
}

SemaError err_at(uint32_t line, uint32_t col, std::string msg) {
    return SemaError{.line = line, .col = col, .message = std::move(msg)};
}

bool all_paths_return(const Stmt* stmt) noexcept {
    switch (stmt->kind) {
    case Stmt::Kind::Return:
        return true;
    case Stmt::Kind::Block:
        return std::ranges::any_of(stmt->data.block.stmts, all_paths_return);
    case Stmt::Kind::If:
        return stmt->data.if_stmt.else_branch != nullptr &&
               all_paths_return(stmt->data.if_stmt.then_branch) &&
               all_paths_return(stmt->data.if_stmt.else_branch);
    case Stmt::Kind::While:
    case Stmt::Kind::Let:
    case Stmt::Kind::Assign:
    case Stmt::Kind::ExprStmt:
        return false;
    }
    return false;
}

class FnChecker {
public:
    FnChecker(const std::unordered_map<std::string_view, const FnDecl*>& fns,
              TypeKind expected_ret)
        : fns_(fns), expected_ret_(expected_ret) {}

    [[nodiscard]] std::expected<void, SemaError> check_function(const FnDecl* fn) {
        if (!all_paths_return(fn->body)) {
            return std::unexpected(err_at(
                fn->line, fn->col,
                std::format("not all control paths in '{}' return a value", fn->name)));
        }

        scope_marks_.push_back(0);
        for (const Param& p : fn->params) {
            if (declared_in_current_scope(p.name)) {
                return std::unexpected(err_at(
                    p.line, p.col,
                    std::format("duplicate parameter '{}'", p.name)));
            }
            locals_.push_back(VarSymbol{.name = p.name, .type = p.type});
        }

        for (const Stmt* child : fn->body->data.block.stmts) {
            if (auto res = check_stmt(child); !res) {
                return res;
            }
        }
        return {};
    }

private:
    const VarSymbol* lookup_var(std::string_view name) const noexcept {
        for (const auto& sym : std::views::reverse(locals_)) {
            if (sym.name == name) {
                return &sym;
            }
        }
        return nullptr;
    }

    bool declared_in_current_scope(std::string_view name) const noexcept {
        const size_t start = scope_marks_.empty() ? 0 : scope_marks_.back();
        for (size_t i = start; i < locals_.size(); ++i) {
            if (locals_[i].name == name) {
                return true;
            }
        }
        return false;
    }

    std::expected<void, SemaError> check_stmt(const Stmt* s) {
        switch (s->kind) {
        case Stmt::Kind::Block: {
            scope_marks_.push_back(locals_.size());
            for (const Stmt* child : s->data.block.stmts) {
                if (auto res = check_stmt(child); !res) {
                    return res;
                }
            }
            locals_.resize(scope_marks_.back());
            scope_marks_.pop_back();
            return {};
        }

        case Stmt::Kind::Let: {
            const auto& d = s->data.let;
            if (declared_in_current_scope(d.name)) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("duplicate variable '{}' in same block", d.name)));
            }
            auto init_ty = check_expr(d.init);
            if (!init_ty) return std::unexpected(init_ty.error());
            if (*init_ty != d.type) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("cannot initialize '{}' ({}) with {}",
                                d.name, type_name(d.type), type_name(*init_ty))));
            }
            locals_.push_back(VarSymbol{.name = d.name, .type = d.type});
            return {};
        }

        case Stmt::Kind::Assign: {
            const auto& d = s->data.assign;
            const VarSymbol* sym = lookup_var(d.name);
            if (sym == nullptr) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("assignment to undeclared variable '{}'", d.name)));
            }
            auto val_ty = check_expr(d.value);
            if (!val_ty) return std::unexpected(val_ty.error());
            if (*val_ty != sym->type) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("cannot assign {} to '{}' ({})",
                                type_name(*val_ty), d.name, type_name(sym->type))));
            }
            return {};
        }

        case Stmt::Kind::Return: {
            auto val_ty = check_expr(s->data.ret.value);
            if (!val_ty) return std::unexpected(val_ty.error());
            if (*val_ty != expected_ret_) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("return type mismatch: expected {}, got {}",
                                type_name(expected_ret_), type_name(*val_ty))));
            }
            return {};
        }

        case Stmt::Kind::ExprStmt: {
            auto ty = check_expr(s->data.expr_stmt.expr);
            if (!ty) return std::unexpected(ty.error());
            return {};
        }

        case Stmt::Kind::If: {
            const auto& d = s->data.if_stmt;
            auto cond_ty = check_expr(d.cond);
            if (!cond_ty) return std::unexpected(cond_ty.error());
            if (*cond_ty != TypeKind::Bool) {
                return std::unexpected(err_at(
                    d.cond->line, d.cond->col,
                    std::format("if condition must be bool, got {}", type_name(*cond_ty))));
            }
            if (auto res = check_stmt(d.then_branch); !res) {
                return res;
            }
            if (d.else_branch != nullptr) {
                if (auto res = check_stmt(d.else_branch); !res) {
                    return res;
                }
            }
            return {};
        }

        case Stmt::Kind::While: {
            const auto& d = s->data.while_stmt;
            auto cond_ty = check_expr(d.cond);
            if (!cond_ty) return std::unexpected(cond_ty.error());
            if (*cond_ty != TypeKind::Bool) {
                return std::unexpected(err_at(
                    d.cond->line, d.cond->col,
                    std::format("while condition must be bool, got {}", type_name(*cond_ty))));
            }
            return check_stmt(d.body);
        }
        }
        return std::unexpected(err_at(s->line, s->col, "unknown statement kind"));
    }

    std::expected<TypeKind, SemaError> check_expr(const Expr* e) {
        switch (e->kind) {
        case Expr::Kind::IntLit:
            return TypeKind::I64;
        case Expr::Kind::BoolLit:
            return TypeKind::Bool;
        case Expr::Kind::StrLit:
            return TypeKind::Str;

        case Expr::Kind::Var: {
            const VarSymbol* sym = lookup_var(e->data.var_name);
            if (sym == nullptr) {
                return std::unexpected(err_at(
                    e->line, e->col,
                    std::format("use of undeclared variable '{}'", e->data.var_name)));
            }
            return sym->type;
        }

        case Expr::Kind::Unary: {
            const auto& u = e->data.unary;
            auto op_ty = check_expr(u.operand);
            if (!op_ty) return std::unexpected(op_ty.error());
            if (u.op == UnaryOp::Neg) {
                if (*op_ty != TypeKind::I64) {
                    return std::unexpected(err_at(e->line, e->col, "unary '-' requires i64"));
                }
                return TypeKind::I64;
            }
            if (*op_ty != TypeKind::Bool) {
                return std::unexpected(err_at(e->line, e->col, "unary '!' requires bool"));
            }
            return TypeKind::Bool;
        }

        case Expr::Kind::Binary: {
            const auto& b = e->data.binary;
            auto lty = check_expr(b.lhs);
            if (!lty) return std::unexpected(lty.error());
            auto rty = check_expr(b.rhs);
            if (!rty) return std::unexpected(rty.error());

            switch (b.op) {
            case BinaryOp::Add:
            case BinaryOp::Sub:
            case BinaryOp::Mul:
            case BinaryOp::Div:
            case BinaryOp::Mod:
                if (*lty != TypeKind::I64 || *rty != TypeKind::I64) {
                    return std::unexpected(
                        err_at(e->line, e->col, "arithmetic operator requires i64 operands"));
                }
                return TypeKind::I64;

            case BinaryOp::Lt:
            case BinaryOp::Le:
            case BinaryOp::Gt:
            case BinaryOp::Ge:
                if (*lty != TypeKind::I64 || *rty != TypeKind::I64) {
                    return std::unexpected(
                        err_at(e->line, e->col, "relational comparison requires i64 operands"));
                }
                return TypeKind::Bool;

            case BinaryOp::Eq:
            case BinaryOp::Neq:
                if (*lty != *rty || (*lty != TypeKind::I64 && *lty != TypeKind::Bool)) {
                    return std::unexpected(
                        err_at(e->line, e->col,
                               "equality comparison requires matching i64 or bool operands"));
                }
                return TypeKind::Bool;

            case BinaryOp::And:
            case BinaryOp::Or:
                if (*lty != TypeKind::Bool || *rty != TypeKind::Bool) {
                    return std::unexpected(
                        err_at(e->line, e->col, "logical operator requires bool operands"));
                }
                return TypeKind::Bool;
            }
            break;
        }

        case Expr::Kind::Call: {
            const auto& c = e->data.call;
            auto it = fns_.find(c.callee);
            if (it == fns_.end()) {
                return std::unexpected(err_at(
                    e->line, e->col,
                    std::format("call to undeclared function '{}'", c.callee)));
            }
            const FnDecl* target = it->second;
            if (target->is_variadic) {
                if (c.args.size() < target->params.size()) {
                    return std::unexpected(err_at(
                        e->line, e->col,
                        std::format("function '{}' expects at least {} arguments, got {}",
                                    c.callee, target->params.size(), c.args.size())));
                }
            } else if (c.args.size() != target->params.size()) {
                return std::unexpected(err_at(
                    e->line, e->col,
                    std::format("function '{}' expects {} arguments, got {}",
                                c.callee, target->params.size(), c.args.size())));
            }

            for (size_t i = 0; i < c.args.size(); ++i) {
                auto arg_ty = check_expr(c.args[i]);
                if (!arg_ty) return std::unexpected(arg_ty.error());
                if (i < target->params.size() && *arg_ty != target->params[i].type) {
                    return std::unexpected(err_at(
                        c.args[i]->line, c.args[i]->col,
                        std::format("argument {} of '{}' expects {}, got {}",
                                    i + 1, c.callee,
                                    type_name(target->params[i].type),
                                    type_name(*arg_ty))));
                }
            }
            return target->return_type;
        }
        }
        return std::unexpected(err_at(e->line, e->col, "unknown expression kind"));
    }

    const std::unordered_map<std::string_view, const FnDecl*>& fns_;
    TypeKind expected_ret_;
    std::vector<VarSymbol> locals_;
    std::vector<size_t> scope_marks_;
};

} // namespace

std::expected<void, SemaError> Sema::check(const Program& program) const {
    std::unordered_map<std::string_view, const FnDecl*> fns;

    // Pass 1: register all function signatures first (allows forward & mutual calls).
    for (const FnDecl* fn : program.functions) {
        if (fns.contains(fn->name)) {
            return std::unexpected(
                err_at(fn->line, fn->col, std::format("duplicate function '{}'", fn->name)));
        }
        if (fn->is_variadic && fn->params.empty()) {
            return std::unexpected(err_at(
                fn->line, fn->col,
                std::format("variadic extern '{}' must have at least one named parameter",
                            fn->name)));
        }
        fns.emplace(fn->name, fn);
    }

    auto main_it = fns.find("main");
    if (main_it == fns.end()) {
        return std::unexpected(err_at(1, 1, "program must define 'fn main() -> i64'"));
    }
    const FnDecl* main_fn = main_it->second;
    if (main_fn->is_extern || !main_fn->params.empty() || main_fn->return_type != TypeKind::I64) {
        return std::unexpected(err_at(
            main_fn->line, main_fn->col, "'main' must be a non-extern fn() -> i64"));
    }

    // Pass 2: validate every non-extern function body.
    for (const FnDecl* fn : program.functions) {
        if (fn->is_extern) {
            continue;
        }
        FnChecker checker(fns, fn->return_type);
        if (auto res = checker.check_function(fn); !res) {
            return res;
        }
    }

    return {};
}

} // namespace x64c