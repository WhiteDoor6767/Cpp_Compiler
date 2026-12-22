#include "x64c/ir.hpp"

#include <cassert>
#include <format>
#include <ranges>
#include <unordered_map>
#include <vector>

namespace x64c {

namespace {

struct VarBinding {
    std::string_view name;
    VReg vreg;
};

std::string decode_string_escapes(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            const char esc = raw[++i];
            switch (esc) {
            case 'n': out.push_back('\n'); break;
            case 't': out.push_back('\t'); break;
            case 'r': out.push_back('\r'); break;
            case '\\': out.push_back('\\'); break;
            case '"': out.push_back('"'); break;
            default: out.push_back(esc); break;
            }
        } else {
            out.push_back(raw[i]);
        }
    }
    return out;
}

IROp map_binary_op(BinaryOp op) noexcept {
    switch (op) {
    case BinaryOp::Add: return IROp::Add;
    case BinaryOp::Sub: return IROp::Sub;
    case BinaryOp::Mul: return IROp::Mul;
    case BinaryOp::Div: return IROp::Div;
    case BinaryOp::Mod: return IROp::Mod;
    case BinaryOp::Eq: return IROp::Eq;
    case BinaryOp::Neq: return IROp::Neq;
    case BinaryOp::Lt: return IROp::Lt;
    case BinaryOp::Le: return IROp::Le;
    case BinaryOp::Gt: return IROp::Gt;
    case BinaryOp::Ge: return IROp::Ge;
    case BinaryOp::And:
    case BinaryOp::Or:
        break;
    }
    return IROp::Copy;
}

class FnLowerer {
public:
    FnLowerer(IRProgram& prog,
              const std::unordered_map<std::string_view, const FnDecl*>& fn_map,
              std::unordered_map<std::string, StrId>& str_pool)
        : prog_(prog), fn_map_(fn_map), str_pool_(str_pool) {}

    IRFunction lower_function(const FnDecl* fn) {
        fn_.name = fn->name;
        fn_.is_extern = fn->is_extern;
        fn_.is_variadic = fn->is_variadic;

        if (fn->is_extern) {
            for (size_t i = 0; i < fn->params.size(); ++i) {
                fn_.params.push_back(new_vreg());
            }
            return std::move(fn_);
        }

        cur_bb_ = new_block("entry");
        scope_marks_.push_back(0);
        for (const Param& p : fn->params) {
            const VReg reg = new_vreg();
            fn_.params.push_back(reg);
            locals_.push_back(VarBinding{.name = p.name, .vreg = reg});
        }

        for (const Stmt* s : fn->body->data.block.stmts) {
            lower_stmt(s);
        }

        #ifndef NDEBUG
        for (const BasicBlock& bb : fn_.blocks) {
            assert(bb.has_term && "every reachable block must be terminated after lowering");
        }
        #endif
        return std::move(fn_);
    }

private:
    VReg new_vreg() noexcept { return fn_.next_vreg++; }

    BlockId new_block(std::string_view hint) {
        const auto id = static_cast<BlockId>(fn_.blocks.size());
        fn_.blocks.push_back(BasicBlock{
            .id = id,
            .label = std::format("{}_{}", hint, id),
            .insts = {},
            .term = {},
            .has_term = false,
        });
        return id;
    }

    BasicBlock& cur_block() noexcept { return fn_.blocks[cur_bb_]; }

    void emit(IRInst inst) {
        if (!cur_block().has_term) {
            cur_block().insts.push_back(std::move(inst));
        }
    }

    void terminate_jump(BlockId target) noexcept {
        if (!cur_block().has_term) {
            cur_block().term = Terminator{.kind = Terminator::Kind::Jump, .jump = {target}};
            cur_block().has_term = true;
        }
    }

    void terminate_cond_br(VReg cond, BlockId t_bb, BlockId f_bb) noexcept {
        if (!cur_block().has_term) {
            cur_block().term =
                Terminator{.kind = Terminator::Kind::CondBr, .cond_br = {cond, t_bb, f_bb}};
            cur_block().has_term = true;
        }
    }

    void terminate_ret(VReg val) noexcept {
        if (!cur_block().has_term) {
            cur_block().term = Terminator{.kind = Terminator::Kind::Ret, .ret = {val}};
            cur_block().has_term = true;
        }
    }

    VReg lookup_var(std::string_view name) const noexcept {
        for (const auto& b : std::views::reverse(locals_)) {
            if (b.name == name) {
                return b.vreg;
            }
        }
        assert(false && "sema should guarantee variable is declared");
        return kInvalidVReg;
    }

    StrId intern_string(std::string_view raw) {
        std::string decoded = decode_string_escapes(raw);
        if (auto it = str_pool_.find(decoded); it != str_pool_.end()) {
            return it->second;
        }
        const auto id = static_cast<StrId>(prog_.strings.size());
        str_pool_.emplace(decoded, id);
        prog_.strings.push_back(std::move(decoded));
        return id;
    }

    void lower_stmt(const Stmt* s) {
        if (cur_block().has_term) {
            return; // Ignore unreachable dead statements after return/jump.
        }

        switch (s->kind) {
        case Stmt::Kind::Block: {
            scope_marks_.push_back(locals_.size());
            for (const Stmt* child : s->data.block.stmts) {
                lower_stmt(child);
            }
            locals_.resize(scope_marks_.back());
            scope_marks_.pop_back();
            return;
        }

        case Stmt::Kind::Let: {
            const auto& d = s->data.let;
            const VReg init_reg = lower_expr(d.init);
            const VReg var_reg = new_vreg();
            emit(IRInst{.op = IROp::Copy, .dst = var_reg, .src1 = init_reg});
            locals_.push_back(VarBinding{.name = d.name, .vreg = var_reg});
            return;
        }

        case Stmt::Kind::Assign: {
            const auto& d = s->data.assign;
            const VReg val_reg = lower_expr(d.value);
            const VReg var_reg = lookup_var(d.name);
            emit(IRInst{.op = IROp::Copy, .dst = var_reg, .src1 = val_reg});
            return;
        }

        case Stmt::Kind::Return: {
            const VReg val_reg = lower_expr(s->data.ret.value);
            terminate_ret(val_reg);
            return;
        }

        case Stmt::Kind::ExprStmt: {
            (void)lower_expr(s->data.expr_stmt.expr);
            return;
        }

        case Stmt::Kind::If:
            lower_if(s->data.if_stmt);
            return;

        case Stmt::Kind::While:
            lower_while(s->data.while_stmt);
            return;
        }
    }

    void lower_if(const Stmt::IfData& d) {
        const VReg cond = lower_expr(d.cond);
        const BlockId then_bb = new_block("if_then");

        if (d.else_branch == nullptr) {
            const BlockId merge_bb = new_block("if_end");
            terminate_cond_br(cond, then_bb, merge_bb);

            cur_bb_ = then_bb;
            lower_stmt(d.then_branch);
            terminate_jump(merge_bb);

            cur_bb_ = merge_bb;
            return;
        }

        const BlockId else_bb = new_block("if_else");
        terminate_cond_br(cond, then_bb, else_bb);

        cur_bb_ = then_bb;
        lower_stmt(d.then_branch);
        const BlockId then_end = cur_bb_;
        const bool then_falls = !fn_.blocks[then_end].has_term;

        cur_bb_ = else_bb;
        lower_stmt(d.else_branch);
        const BlockId else_end = cur_bb_;
        const bool else_falls = !fn_.blocks[else_end].has_term;

        if (then_falls || else_falls) {
            const BlockId merge_bb = new_block("if_end");
            if (then_falls) {
                fn_.blocks[then_end].term =
                    Terminator{.kind = Terminator::Kind::Jump, .jump = {merge_bb}};
                fn_.blocks[then_end].has_term = true;
            }
            if (else_falls) {
                fn_.blocks[else_end].term =
                    Terminator{.kind = Terminator::Kind::Jump, .jump = {merge_bb}};
                fn_.blocks[else_end].has_term = true;
            }
            cur_bb_ = merge_bb;
        }
    }

    void lower_while(const Stmt::WhileData& d) {
        const BlockId cond_bb = new_block("while_cond");
        const BlockId body_bb = new_block("while_body");
        const BlockId after_bb = new_block("while_end");

        terminate_jump(cond_bb);

        cur_bb_ = cond_bb;
        const VReg cond = lower_expr(d.cond);
        terminate_cond_br(cond, body_bb, after_bb);

        cur_bb_ = body_bb;
        lower_stmt(d.body);
        terminate_jump(cond_bb);

        cur_bb_ = after_bb;
    }

    VReg lower_expr(const Expr* e) {
        switch (e->kind) {
        case Expr::Kind::IntLit: {
            const VReg dst = new_vreg();
            emit(IRInst{.op = IROp::ConstI64, .dst = dst, .imm = e->data.int_val});
            return dst;
        }
        case Expr::Kind::BoolLit: {
            const VReg dst = new_vreg();
            emit(IRInst{
                .op = IROp::ConstI64, .dst = dst, .imm = e->data.bool_val ? 1 : 0});
            return dst;
        }
        case Expr::Kind::StrLit: {
            const VReg dst = new_vreg();
            const StrId sid = intern_string(e->data.str_val);
            emit(IRInst{.op = IROp::ConstStr, .dst = dst, .str_id = sid});
            return dst;
        }
        case Expr::Kind::Var:
            return lookup_var(e->data.var_name);

        case Expr::Kind::Unary: {
            const auto& u = e->data.unary;
            const VReg src = lower_expr(u.operand);
            const VReg dst = new_vreg();
            emit(IRInst{
                .op = (u.op == UnaryOp::Neg) ? IROp::Neg : IROp::Not,
                .dst = dst,
                .src1 = src,
            });
            return dst;
        }

        case Expr::Kind::Binary: {
            const auto& b = e->data.binary;
            if (b.op == BinaryOp::And) {
                return lower_short_circuit_and(b.lhs, b.rhs);
            }
            if (b.op == BinaryOp::Or) {
                return lower_short_circuit_or(b.lhs, b.rhs);
            }
            const VReg lhs = lower_expr(b.lhs);
            const VReg rhs = lower_expr(b.rhs);
            const VReg dst = new_vreg();
            emit(IRInst{.op = map_binary_op(b.op), .dst = dst, .src1 = lhs, .src2 = rhs});
            return dst;
        }

        case Expr::Kind::Call: {
            const auto& c = e->data.call;
            std::vector<VReg> arg_regs;
            arg_regs.reserve(c.args.size());
            for (const Expr* arg : c.args) {
                arg_regs.push_back(lower_expr(arg));
            }
            const VReg dst = new_vreg();
            const FnDecl* target = fn_map_.at(c.callee);
            emit(IRInst{
                .op = IROp::Call,
                .dst = dst,
                .callee = c.callee,
                .args = std::move(arg_regs),
                .is_variadic_call = target->is_variadic,
            });
            return dst;
        }
        }
        return kInvalidVReg;
    }

    VReg lower_short_circuit_and(const Expr* lhs_expr, const Expr* rhs_expr) {
        const VReg res = new_vreg();
        const VReg lhs = lower_expr(lhs_expr);
        const BlockId rhs_bb = new_block("and_rhs");
        const BlockId false_bb = new_block("and_false");
        const BlockId end_bb = new_block("and_end");

        terminate_cond_br(lhs, rhs_bb, false_bb);

        cur_bb_ = rhs_bb;
        const VReg rhs = lower_expr(rhs_expr);
        emit(IRInst{.op = IROp::Copy, .dst = res, .src1 = rhs});
        terminate_jump(end_bb);

        cur_bb_ = false_bb;
        emit(IRInst{.op = IROp::ConstI64, .dst = res, .imm = 0});
        terminate_jump(end_bb);

        cur_bb_ = end_bb;
        return res;
    }

    VReg lower_short_circuit_or(const Expr* lhs_expr, const Expr* rhs_expr) {
        const VReg res = new_vreg();
        const VReg lhs = lower_expr(lhs_expr);
        const BlockId true_bb = new_block("or_true");
        const BlockId rhs_bb = new_block("or_rhs");
        const BlockId end_bb = new_block("or_end");

        terminate_cond_br(lhs, true_bb, rhs_bb);

        cur_bb_ = true_bb;
        emit(IRInst{.op = IROp::ConstI64, .dst = res, .imm = 1});
        terminate_jump(end_bb);

        cur_bb_ = rhs_bb;
        const VReg rhs = lower_expr(rhs_expr);
        emit(IRInst{.op = IROp::Copy, .dst = res, .src1 = rhs});
        terminate_jump(end_bb);

        cur_bb_ = end_bb;
        return res;
    }

    IRProgram& prog_;
    const std::unordered_map<std::string_view, const FnDecl*>& fn_map_;
    std::unordered_map<std::string, StrId>& str_pool_;
    IRFunction fn_;
    BlockId cur_bb_ = 0;
    std::vector<VarBinding> locals_;
    std::vector<size_t> scope_marks_;
};

std::string_view ir_op_name(IROp op) noexcept {
    switch (op) {
    case IROp::ConstI64: return "const";
    case IROp::ConstStr: return "const_str";
    case IROp::Copy: return "copy";
    case IROp::Neg: return "neg";
    case IROp::Not: return "not";
    case IROp::Add: return "add";
    case IROp::Sub: return "sub";
    case IROp::Mul: return "mul";
    case IROp::Div: return "div";
    case IROp::Mod: return "mod";
    case IROp::Eq: return "eq";
    case IROp::Neq: return "neq";
    case IROp::Lt: return "lt";
    case IROp::Le: return "le";
    case IROp::Gt: return "gt";
    case IROp::Ge: return "ge";
    case IROp::Call: return "call";
    }
    return "unknown";
}

} // namespace

std::expected<IRProgram, LowerError> IRLower::lower(const Program& program) {
    IRProgram prog;
    std::unordered_map<std::string_view, const FnDecl*> fn_map;
    std::unordered_map<std::string, StrId> str_pool;

    for (const FnDecl* fn : program.functions) {
        fn_map.emplace(fn->name, fn);
    }

    for (const FnDecl* fn : program.functions) {
        FnLowerer lowerer(prog, fn_map, str_pool);
        prog.functions.push_back(lowerer.lower_function(fn));
    }
    return prog;
}

std::string dump_ir(const IRProgram& program) {
    std::string out;
    for (size_t i = 0; i < program.strings.size(); ++i) {
        out += std::format("str @s{} = len {}\n", i, program.strings[i].size());
    }
    if (!program.strings.empty()) {
        out += '\n';
    }

    for (const IRFunction& fn : program.functions) {
        if (fn.is_extern) {
            out += std::format("extern fn {}(", fn.name);
        } else {
            out += std::format("fn {}(", fn.name);
        }
        for (size_t i = 0; i < fn.params.size(); ++i) {
            if (i > 0) out += ", ";
            out += std::format("%v{}", fn.params[i]);
        }
        if (fn.is_variadic) {
            if (!fn.params.empty()) out += ", ";
            out += "...";
        }
        out += fn.is_extern ? ")\n\n" : "):\n";
        if (fn.is_extern) {
            continue;
        }

        for (const BasicBlock& bb : fn.blocks) {
            out += std::format("  {}:\n", bb.label);
            for (const IRInst& inst : bb.insts) {
                out += std::format("    %v{} = {}", inst.dst, ir_op_name(inst.op));
                switch (inst.op) {
                case IROp::ConstI64:
                    out += std::format(" {}", inst.imm);
                    break;
                case IROp::ConstStr:
                    out += std::format(" @s{}", inst.str_id);
                    break;
                case IROp::Copy:
                case IROp::Neg:
                case IROp::Not:
                    out += std::format(" %v{}", inst.src1);
                    break;
                case IROp::Add:
                case IROp::Sub:
                case IROp::Mul:
                case IROp::Div:
                case IROp::Mod:
                case IROp::Eq:
                case IROp::Neq:
                case IROp::Lt:
                case IROp::Le:
                case IROp::Gt:
                case IROp::Ge:
                    out += std::format(" %v{}, %v{}", inst.src1, inst.src2);
                    break;
                case IROp::Call:
                    out += std::format(" {}(", inst.callee);
                    for (size_t i = 0; i < inst.args.size(); ++i) {
                        if (i > 0) out += ", ";
                        out += std::format("%v{}", inst.args[i]);
                    }
                    out += ")";
                    break;
                }
                out += '\n';
            }

            switch (bb.term.kind) {
            case Terminator::Kind::Jump:
                out += std::format("    jmp {}\n", fn.blocks[bb.term.jump.target].label);
                break;
            case Terminator::Kind::CondBr:
                out += std::format("    br %v{}, {}, {}\n",
                                   bb.term.cond_br.cond,
                                   fn.blocks[bb.term.cond_br.true_target].label,
                                   fn.blocks[bb.term.cond_br.false_target].label);
                break;
            case Terminator::Kind::Ret:
                out += std::format("    ret %v{}\n", bb.term.ret.val);
                break;
            }
        }
        out += '\n';
    }
    return out;
}

} // namespace x64c