#include "x64c/codegen_x64.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace x64c {

namespace {

constexpr std::array<std::string_view, 6> kArgRegs = {
    "rdi", "rsi", "rdx", "rcx", "r8", "r9",
};

constexpr size_t slot_offset(VReg reg) noexcept {
    return (static_cast<size_t>(reg) + 1) * 8;
}

std::string block_label(std::string_view fn_name, std::string_view bb_label) {
    return std::format(".L_{}_{}", fn_name, bb_label);
}

std::string_view cond_set_mnemonic(IROp op) noexcept {
    switch (op) {
    case IROp::Eq: return "sete";
    case IROp::Neq: return "setne";
    case IROp::Lt: return "setl";
    case IROp::Le: return "setle";
    case IROp::Gt: return "setg";
    case IROp::Ge: return "setge";
    default: return "sete";
    }
}

void emit_rodata(const IRProgram& program, std::string& out) {
    if (program.strings.empty()) {
        return;
    }
    out += ".section .rodata\n";
    for (size_t i = 0; i < program.strings.size(); ++i) {
        out += std::format(".L_str_{}:\n", i);
        out += "    .byte ";
        for (char ch : program.strings[i]) {
            out += std::format("0x{:02x}, ", static_cast<unsigned char>(ch));
        }
        out += "0x00\n";
    }
}

void emit_inst(const IRInst& inst, std::string& out) {
    switch (inst.op) {
    case IROp::ConstI64:
        out += std::format("    mov rax, {}\n", inst.imm);
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::ConstStr:
        out += std::format("    lea rax, [rip + .L_str_{}]\n", inst.str_id);
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Copy:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.src1));
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Neg:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.src1));
        out += "    neg rax\n";
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Not:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.src1));
        out += "    cmp rax, 0\n";
        out += "    sete al\n";
        out += "    movzx rax, al\n";
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Add:
    case IROp::Sub:
    case IROp::Mul:
    case IROp::Div:
    case IROp::Mod:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.src1));
        out += std::format("    mov rcx, [rbp - {}]\n", slot_offset(inst.src2));
        if (inst.op == IROp::Add) out += "    add rax, rcx\n";
        if (inst.op == IROp::Sub) out += "    sub rax, rcx\n";
        if (inst.op == IROp::Mul) out += "    imul rax, rcx\n";
        if (inst.op == IROp::Div) {
            out += "    cqo\n";
            out += "    idiv rcx\n";
        }
        if (inst.op == IROp::Mod) {
            out += "    cqo\n";
            out += "    idiv rcx\n";
            out += "    mov rax, rdx\n";
        }
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Eq:
    case IROp::Neq:
    case IROp::Lt:
    case IROp::Le:
    case IROp::Gt:
    case IROp::Ge:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.src1));
        out += std::format("    mov rcx, [rbp - {}]\n", slot_offset(inst.src2));
        out += "    cmp rax, rcx\n";
        out += std::format("    {} al\n", cond_set_mnemonic(inst.op));
        out += "    movzx rax, al\n";
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;

    case IROp::Call: {
        const size_t n_args = inst.args.size();
        const size_t stack_args = (n_args > kArgRegs.size()) ? (n_args - kArgRegs.size()) : 0;
        const size_t pad_bytes = (stack_args % 2 == 1) ? 8 : 0;
        const size_t pushed_bytes = pad_bytes + stack_args * 8;

        if (pad_bytes > 0) {
            out += "    sub rsp, 8\n";
        }
        for (size_t i = n_args; i > kArgRegs.size(); --i) {
            out += std::format("    mov rax, [rbp - {}]\n", slot_offset(inst.args[i - 1]));
            out += "    push rax\n";
        }
        const size_t reg_args = std::min(n_args, kArgRegs.size());
        for (size_t i = 0; i < reg_args; ++i) {
            out += std::format("    mov {}, [rbp - {}]\n", kArgRegs[i], slot_offset(inst.args[i]));
        }
        if (inst.is_variadic_call) {
            out += "    xor eax, eax\n";
        }
        out += std::format("    call {}\n", inst.callee);
        if (pushed_bytes > 0) {
            out += std::format("    add rsp, {}\n", pushed_bytes);
        }
        out += std::format("    mov [rbp - {}], rax\n", slot_offset(inst.dst));
        return;
    }
    }
}

void emit_terminator(const IRFunction& fn, const BasicBlock& bb, std::string& out) {
    switch (bb.term.kind) {
    case Terminator::Kind::Jump: {
        const BlockId target = bb.term.jump.target;
        if (target != bb.id + 1) {
            out += std::format("    jmp {}\n", block_label(fn.name, fn.blocks[target].label));
        }
        return;
    }
    case Terminator::Kind::CondBr: {
        const auto& br = bb.term.cond_br;
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(br.cond));
        out += "    cmp rax, 0\n";
        out += std::format("    jne {}\n",
                           block_label(fn.name, fn.blocks[br.true_target].label));
        if (br.false_target != bb.id + 1) {
            out += std::format("    jmp {}\n",
                               block_label(fn.name, fn.blocks[br.false_target].label));
        }
        return;
    }
    case Terminator::Kind::Ret:
        out += std::format("    mov rax, [rbp - {}]\n", slot_offset(bb.term.ret.val));
        out += "    mov rsp, rbp\n";
        out += "    pop rbp\n";
        out += "    ret\n";
        return;
    }
}

void emit_function(const IRFunction& fn, std::string& out) {
    const size_t raw_bytes = static_cast<size_t>(fn.next_vreg) * 8;
    const size_t frame_bytes = (raw_bytes + 15) & ~size_t{15};

    out += std::format(".globl {}\n", fn.name);
    out += std::format(".type {}, @function\n", fn.name);
    out += std::format("{}:\n", fn.name);
    out += "    push rbp\n";
    out += "    mov rbp, rsp\n";
    if (frame_bytes > 0) {
        out += std::format("    sub rsp, {}\n", frame_bytes);
    }

    // Save incoming System V ABI arguments into their parameter VReg slots.
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i < kArgRegs.size()) {
            out += std::format("    mov [rbp - {}], {}\n",
                               slot_offset(fn.params[i]), kArgRegs[i]);
        } else {
            const size_t caller_offset = 16 + (i - kArgRegs.size()) * 8;
            out += std::format("    mov rax, [rbp + {}]\n", caller_offset);
            out += std::format("    mov [rbp - {}], rax\n", slot_offset(fn.params[i]));
        }
    }

    for (const BasicBlock& bb : fn.blocks) {
        out += std::format("{}:\n", block_label(fn.name, bb.label));
        for (const IRInst& inst : bb.insts) {
            emit_inst(inst, out);
        }
        emit_terminator(fn, bb, out);
    }
}

} // namespace

std::expected<std::string, CodegenError> CodegenX64::emit(const IRProgram& program) {
    std::string out = ".intel_syntax noprefix\n";
    emit_rodata(program, out);
    out += ".text\n";

    for (const IRFunction& fn : program.functions) {
        if (fn.is_extern) {
            continue;
        }
        emit_function(fn, out);
    }

    out += ".section .note.GNU-stack,\"\",@progbits\n";
    return out;
}

} // namespace x64c