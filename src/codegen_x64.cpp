#include "x64c/codegen_x64.hpp"

#include <algorithm>
#include <format>
#include <ranges>
#include <vector>

namespace x64c {

namespace {

struct LocalVar {
    std::string_view name;
    TypeKind type;
    size_t rbp_offset;
};

CodegenError err_at(uint32_t line, uint32_t col, std::string msg) {
    return CodegenError{.line = line, .col = col, .message = std::move(msg)};
}

bool all_paths_return(const Stmt* stmt) noexcept {
    switch (stmt->kind) {
    case Stmt::Kind::Return:
        return true;
    case Stmt::Kind::Block:
        return std::ranges::any_of(stmt->data.block.stmts, all_paths_return);
    default:
        return false;
    }
}

class FnEmitter {
public:
    explicit FnEmitter(std::string_view fn_name) : fn_name_(fn_name) {}

    [[nodiscard]] std::expected<std::string, CodegenError> emit_function(const FnDecl* fn) {
        if (!fn->params.empty()) {
            return std::unexpected(err_at(
                fn->line, fn->col,
                "function parameters require Part 2 (System V ABI lowering)"));
        }
        if (fn->return_type != TypeKind::I64) {
            return std::unexpected(err_at(
                fn->line, fn->col,
                "Part 1 only supports functions returning i64"));
        }
        if (!all_paths_return(fn->body)) {
            return std::unexpected(err_at(
                fn->line, fn->col,
                std::format("function '{}' must return a value", fn->name)));
        }

        if (auto res = emit_stmt(fn->body); !res) {
            return std::unexpected(res.error());
        }

        const size_t aligned_frame = (max_stack_bytes_ + 15) & ~size_t{15};

        std::string out;
        out += std::format(".globl {}\n", fn_name_);
        out += std::format(".type {}, @function\n", fn_name_);
        out += std::format("{}:\n", fn_name_);
        out += "    push rbp\n";
        out += "    mov rbp, rsp\n";
        if (aligned_frame > 0) {
            out += std::format("    sub rsp, {}\n", aligned_frame);
        }
        out += body_;
        out += std::format(".L_ret_{}:\n", fn_name_);
        out += "    mov rsp, rbp\n";
        out += "    pop rbp\n";
        out += "    ret\n";
        return out;
    }

private:
    size_t next_label_id() noexcept { return label_counter_++; }

    const LocalVar* lookup_var(std::string_view name) const noexcept {
        for (const auto& var : std::views::reverse(locals_)) {
            if (var.name == name) {
                return &var;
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

    std::expected<void, CodegenError> emit_stmt(const Stmt* s) {
        switch (s->kind) {
        case Stmt::Kind::Block: {
            scope_marks_.push_back(locals_.size());
            const size_t saved_stack = current_stack_bytes_;
            for (const Stmt* child : s->data.block.stmts) {
                if (auto res = emit_stmt(child); !res) {
                    return res;
                }
            }
            locals_.resize(scope_marks_.back());
            scope_marks_.pop_back();
            current_stack_bytes_ = saved_stack;
            return {};
        }

        case Stmt::Kind::Let: {
            const auto& d = s->data.let;
            if (declared_in_current_scope(d.name)) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("duplicate variable '{}' in same block", d.name)));
            }
            auto init_ty = emit_expr(d.init);
            if (!init_ty) return std::unexpected(init_ty.error());
            if (*init_ty != d.type) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("type mismatch initializing '{}'", d.name)));
            }
            current_stack_bytes_ += 8;
            max_stack_bytes_ = std::max(max_stack_bytes_, current_stack_bytes_);
            locals_.push_back(LocalVar{
                .name = d.name,
                .type = d.type,
                .rbp_offset = current_stack_bytes_,
            });
            body_ += std::format("    mov [rbp - {}], rax\n", current_stack_bytes_);
            return {};
        }

        case Stmt::Kind::Assign: {
            const auto& d = s->data.assign;
            const LocalVar* var = lookup_var(d.name);
            if (var == nullptr) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("assignment to undeclared variable '{}'", d.name)));
            }
            auto val_ty = emit_expr(d.value);
            if (!val_ty) return std::unexpected(val_ty.error());
            if (*val_ty != var->type) {
                return std::unexpected(err_at(
                    s->line, s->col,
                    std::format("type mismatch assigning to '{}'", d.name)));
            }
            body_ += std::format("    mov [rbp - {}], rax\n", var->rbp_offset);
            return {};
        }

        case Stmt::Kind::Return: {
            auto val_ty = emit_expr(s->data.ret.value);
            if (!val_ty) return std::unexpected(val_ty.error());
            if (*val_ty != TypeKind::I64) {
                return std::unexpected(err_at(
                    s->line, s->col, "return type mismatch: expected i64"));
            }
            body_ += std::format("    jmp .L_ret_{}\n", fn_name_);
            return {};
        }

        case Stmt::Kind::ExprStmt: {
            auto ty = emit_expr(s->data.expr_stmt.expr);
            if (!ty) return std::unexpected(ty.error());
            return {};
        }
        }
        return std::unexpected(err_at(s->line, s->col, "unknown statement kind"));
    }

    std::expected<TypeKind, CodegenError> emit_expr(const Expr* e) {
        switch (e->kind) {
        case Expr::Kind::IntLit:
            body_ += std::format("    mov rax, {}\n", e->data.int_val);
            return TypeKind::I64;

        case Expr::Kind::BoolLit:
            if (e->data.bool_val) {
                body_ += "    mov eax, 1\n";
            } else {
                body_ += "    xor eax, eax\n";
            }
            return TypeKind::Bool;

        case Expr::Kind::Var: {
            const LocalVar* var = lookup_var(e->data.var_name);
            if (var == nullptr) {
                return std::unexpected(err_at(
                    e->line, e->col,
                    std::format("use of undeclared variable '{}'", e->data.var_name)));
            }
            body_ += std::format("    mov rax, [rbp - {}]\n", var->rbp_offset);
            return var->type;
        }

        case Expr::Kind::Unary:
            return emit_unary(e);

        case Expr::Kind::Binary:
            return emit_binary(e);
        }
        return std::unexpected(err_at(e->line, e->col, "unknown expression kind"));
    }

    std::expected<TypeKind, CodegenError> emit_unary(const Expr* e) {
        const auto& u = e->data.unary;
        auto op_ty = emit_expr(u.operand);
        if (!op_ty) return std::unexpected(op_ty.error());

        switch (u.op) {
        case UnaryOp::Neg:
            if (*op_ty != TypeKind::I64) {
                return std::unexpected(err_at(e->line, e->col, "unary '-' requires i64"));
            }
            body_ += "    neg rax\n";
            return TypeKind::I64;

        case UnaryOp::Not:
            if (*op_ty != TypeKind::Bool) {
                return std::unexpected(err_at(e->line, e->col, "unary '!' requires bool"));
            }
            body_ += "    cmp rax, 0\n";
            body_ += "    sete al\n";
            body_ += "    movzx rax, al\n";
            return TypeKind::Bool;
        }
        return std::unexpected(err_at(e->line, e->col, "unknown unary op"));
    }

    std::expected<TypeKind, CodegenError> emit_binary(const Expr* e) {
        const auto& b = e->data.binary;

        if (b.op == BinaryOp::And || b.op == BinaryOp::Or) {
            auto lty = emit_expr(b.lhs);
            if (!lty) return std::unexpected(lty.error());
            if (*lty != TypeKind::Bool) {
                return std::unexpected(err_at(e->line, e->col, "logical op lhs must be bool"));
            }

            const size_t id = next_label_id();
            const std::string short_lbl = std::format(".L_sc_short_{}_{}", fn_name_, id);
            const std::string end_lbl = std::format(".L_sc_end_{}_{}", fn_name_, id);

            body_ += "    cmp rax, 0\n";
            if (b.op == BinaryOp::And) {
                body_ += std::format("    je {}\n", short_lbl);
            } else {
                body_ += std::format("    jne {}\n", short_lbl);
            }

            auto rty = emit_expr(b.rhs);
            if (!rty) return std::unexpected(rty.error());
            if (*rty != TypeKind::Bool) {
                return std::unexpected(err_at(e->line, e->col, "logical op rhs must be bool"));
            }
            body_ += "    cmp rax, 0\n";
            body_ += "    setne al\n";
            body_ += "    movzx rax, al\n";
            body_ += std::format("    jmp {}\n", end_lbl);
            body_ += std::format("{}:\n", short_lbl);
            if (b.op == BinaryOp::And) {
                body_ += "    xor eax, eax\n";
            } else {
                body_ += "    mov eax, 1\n";
            }
            body_ += std::format("{}:\n", end_lbl);
            return TypeKind::Bool;
        }

        auto lty = emit_expr(b.lhs);
        if (!lty) return std::unexpected(lty.error());
        body_ += "    push rax\n";

        auto rty = emit_expr(b.rhs);
        if (!rty) return std::unexpected(rty.error());
        body_ += "    mov rcx, rax\n";
        body_ += "    pop rax\n";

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
            if (b.op == BinaryOp::Add) body_ += "    add rax, rcx\n";
            if (b.op == BinaryOp::Sub) body_ += "    sub rax, rcx\n";
            if (b.op == BinaryOp::Mul) body_ += "    imul rax, rcx\n";
            if (b.op == BinaryOp::Div) {
                body_ += "    cqo\n";
                body_ += "    idiv rcx\n";
            }
            if (b.op == BinaryOp::Mod) {
                body_ += "    cqo\n";
                body_ += "    idiv rcx\n";
                body_ += "    mov rax, rdx\n";
            }
            return TypeKind::I64;

        case BinaryOp::Eq:
        case BinaryOp::Neq:
            if (*lty != *rty) {
                return std::unexpected(
                    err_at(e->line, e->col, "equality comparison requires matching types"));
            }
            body_ += "    cmp rax, rcx\n";
            body_ += (b.op == BinaryOp::Eq) ? "    sete al\n" : "    setne al\n";
            body_ += "    movzx rax, al\n";
            return TypeKind::Bool;

        case BinaryOp::Lt:
        case BinaryOp::Le:
        case BinaryOp::Gt:
        case BinaryOp::Ge:
            if (*lty != TypeKind::I64 || *rty != TypeKind::I64) {
                return std::unexpected(
                    err_at(e->line, e->col, "relational comparison requires i64 operands"));
            }
            body_ += "    cmp rax, rcx\n";
            if (b.op == BinaryOp::Lt) body_ += "    setl al\n";
            if (b.op == BinaryOp::Le) body_ += "    setle al\n";
            if (b.op == BinaryOp::Gt) body_ += "    setg al\n";
            if (b.op == BinaryOp::Ge) body_ += "    setge al\n";
            body_ += "    movzx rax, al\n";
            return TypeKind::Bool;

        case BinaryOp::And:
        case BinaryOp::Or:
            break;
        }
        return std::unexpected(err_at(e->line, e->col, "unknown binary op"));
    }

    std::string_view fn_name_;
    std::string body_;
    std::vector<LocalVar> locals_;
    std::vector<size_t> scope_marks_;
    size_t current_stack_bytes_ = 0;
    size_t max_stack_bytes_ = 0;
    size_t label_counter_ = 0;
};

} // namespace

std::expected<std::string, CodegenError> CodegenX64::emit(const Program& program) {
    bool found_main = false;
    std::vector<std::string_view> seen_fns;
    std::string out = ".intel_syntax noprefix\n.text\n";

    for (const FnDecl* fn : program.functions) {
        if (std::ranges::find(seen_fns, fn->name) != seen_fns.end()) {
            return std::unexpected(
                err_at(fn->line, fn->col, std::format("duplicate function '{}'", fn->name)));
        }
        seen_fns.push_back(fn->name);

        if (fn->name == "main") {
            found_main = true;
        }
        FnEmitter emitter(fn->name);
        auto fn_asm = emitter.emit_function(fn);
        if (!fn_asm) {
            return std::unexpected(fn_asm.error());
        }
        out += *fn_asm;
    }

    if (!found_main) {
        return std::unexpected(err_at(1, 1, "program must define 'fn main() -> i64'"));
    }

    out += ".section .note.GNU-stack,\"\",@progbits\n";
    return out;
}

} // namespace x64c