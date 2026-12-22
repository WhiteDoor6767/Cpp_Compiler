#include "x64c/codegen_x64.hpp"
#include "x64c/regalloc.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <ranges>

namespace x64c {

namespace {

constexpr std::array<std::string_view, 6> kArgRegs = {
    "rdi", "rsi", "rdx", "rcx", "r8", "r9",
};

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

void emit_load(std::string_view dst_reg,
               VReg v,
               const RegAllocation& alloc,
               std::string& out) {
    const VRegLoc& loc = alloc.locs[v];
    if (loc.kind == VRegLoc::Kind::Reg) {
        const std::string_view src_reg = phys_reg_name(loc.reg);
        if (src_reg != dst_reg) {
            out += std::format("    mov {}, {}\n", dst_reg, src_reg);
        }
    } else if (loc.kind == VRegLoc::Kind::Spill) {
        out += std::format("    mov {}, [rbp - {}]\n", dst_reg, loc.spill_offset);
    }
}

void emit_store(VReg v,
                std::string_view src_reg,
                const RegAllocation& alloc,
                std::string& out) {
    const VRegLoc& loc = alloc.locs[v];
    if (loc.kind == VRegLoc::Kind::Reg) {
        const std::string_view dst_reg = phys_reg_name(loc.reg);
        if (dst_reg != src_reg) {
            out += std::format("    mov {}, {}\n", dst_reg, src_reg);
        }
    } else if (loc.kind == VRegLoc::Kind::Spill) {
        out += std::format("    mov [rbp - {}], {}\n", loc.spill_offset, src_reg);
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

void emit_inst(const IRInst& inst, const RegAllocation& alloc, std::string& out) {
    const VRegLoc& dst_loc = alloc.locs[inst.dst];

    switch (inst.op) {
    case IROp::ConstI64:
        if (dst_loc.kind == VRegLoc::Kind::Reg) {
            out += std::format("    mov {}, {}\n", phys_reg_name(dst_loc.reg), inst.imm);
        } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
            out += std::format("    mov rax, {}\n", inst.imm);
            out += std::format("    mov [rbp - {}], rax\n", dst_loc.spill_offset);
        }
        return;

    case IROp::ConstStr:
        if (dst_loc.kind == VRegLoc::Kind::Reg) {
            out += std::format("    lea {}, [rip + .L_str_{}]\n",
                               phys_reg_name(dst_loc.reg), inst.str_id);
        } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
            out += std::format("    lea rax, [rip + .L_str_{}]\n", inst.str_id);
            out += std::format("    mov [rbp - {}], rax\n", dst_loc.spill_offset);
        }
        return;

    case IROp::Copy:
        if (dst_loc.kind == VRegLoc::Kind::Reg) {
            emit_load(phys_reg_name(dst_loc.reg), inst.src1, alloc, out);
        } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
            if (alloc.locs[inst.src1].kind == VRegLoc::Kind::Reg) {
                emit_store(inst.dst, phys_reg_name(alloc.locs[inst.src1].reg), alloc, out);
            } else {
                emit_load("rax", inst.src1, alloc, out);
                emit_store(inst.dst, "rax", alloc, out);
            }
        }
        return;

    case IROp::Neg:
        emit_load("rax", inst.src1, alloc, out);
        out += "    neg rax\n";
        emit_store(inst.dst, "rax", alloc, out);
        return;

    case IROp::Not:
        emit_load("rax", inst.src1, alloc, out);
        out += "    cmp rax, 0\n";
        out += "    sete al\n";
        out += "    movzx rax, al\n";
        emit_store(inst.dst, "rax", alloc, out);
        return;

    case IROp::Add:
    case IROp::Sub:
    case IROp::Mul:
    case IROp::Div:
    case IROp::Mod:
        emit_load("rax", inst.src1, alloc, out);
        emit_load("rcx", inst.src2, alloc, out);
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
        emit_store(inst.dst, "rax", alloc, out);
        return;

    case IROp::Eq:
    case IROp::Neq:
    case IROp::Lt:
    case IROp::Le:
    case IROp::Gt:
    case IROp::Ge:
        emit_load("rax", inst.src1, alloc, out);
        emit_load("rcx", inst.src2, alloc, out);
        out += "    cmp rax, rcx\n";
        out += std::format("    {} al\n", cond_set_mnemonic(inst.op));
        out += "    movzx rax, al\n";
        emit_store(inst.dst, "rax", alloc, out);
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
            emit_load("rax", inst.args[i - 1], alloc, out);
            out += "    push rax\n";
        }
        const size_t reg_args = std::min(n_args, kArgRegs.size());
        for (size_t i = 0; i < reg_args; ++i) {
            emit_load(kArgRegs[i], inst.args[i], alloc, out);
        }
        if (inst.is_variadic_call) {
            out += "    xor eax, eax\n";
        }
        out += std::format("    call {}\n", inst.callee);
        if (pushed_bytes > 0) {
            out += std::format("    add rsp, {}\n", pushed_bytes);
        }
        emit_store(inst.dst, "rax", alloc, out);
        return;
    }
    }
}

void emit_terminator(const IRFunction& fn,
                     const BasicBlock& bb,
                     const RegAllocation& alloc,
                     std::string& out) {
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
        const VRegLoc& loc = alloc.locs[br.cond];
        if (loc.kind == VRegLoc::Kind::Reg) {
            out += std::format("    cmp {}, 0\n", phys_reg_name(loc.reg));
        } else {
            emit_load("rax", br.cond, alloc, out);
            out += "    cmp rax, 0\n";
        }
        out += std::format("    jne {}\n",
                           block_label(fn.name, fn.blocks[br.true_target].label));
        if (br.false_target != bb.id + 1) {
            out += std::format("    jmp {}\n",
                               block_label(fn.name, fn.blocks[br.false_target].label));
        }
        return;
    }
    case Terminator::Kind::Ret:
        emit_load("rax", bb.term.ret.val, alloc, out);
        for (PhysReg r : std::views::reverse(alloc.used_callee_saved)) {
            out += std::format("    pop {}\n", phys_reg_name(r));
        }
        out += "    mov rsp, rbp\n";
        out += "    pop rbp\n";
        out += "    ret\n";
        return;
    }
}

void emit_function(const IRFunction& fn, std::string& out) {
    const LinearScanAllocator regalloc;
    const RegAllocation alloc = regalloc.allocate(fn);

    const size_t callee_bytes = alloc.used_callee_saved.size() * 8;
    const size_t total_aligned = (alloc.spill_bytes + callee_bytes + 15) & ~size_t{15};
    const size_t frame_bytes = total_aligned - callee_bytes;

    out += std::format(".globl {}\n", fn.name);
    out += std::format(".type {}, @function\n", fn.name);
    out += std::format("{}:\n", fn.name);
    out += "    push rbp\n";
    out += "    mov rbp, rsp\n";
    if (frame_bytes > 0) {
        out += std::format("    sub rsp, {}\n", frame_bytes);
    }
    for (PhysReg r : alloc.used_callee_saved) {
        out += std::format("    push {}\n", phys_reg_name(r));
    }

    for (size_t i = 0; i < fn.params.size(); ++i) {
        const VReg p_reg = fn.params[i];
        if (alloc.locs[p_reg].kind == VRegLoc::Kind::Unassigned) {
            continue;
        }
        if (i < kArgRegs.size()) {
            emit_store(p_reg, kArgRegs[i], alloc, out);
        } else {
            const size_t caller_offset = 16 + (i - kArgRegs.size()) * 8;
            out += std::format("    mov rax, [rbp + {}]\n", caller_offset);
            emit_store(p_reg, "rax", alloc, out);
        }
    }

    for (const BasicBlock& bb : fn.blocks) {
        out += std::format("{}:\n", block_label(fn.name, bb.label));
        for (const IRInst& inst : bb.insts) {
            emit_inst(inst, alloc, out);
        }
        emit_terminator(fn, bb, alloc, out);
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