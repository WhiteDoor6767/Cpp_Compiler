#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "x64c/jit.hpp"
#include "x64c/regalloc.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstring>
#include <dlfcn.h>
#include <format>
#include <limits>
#include <ranges>
#include <sys/mman.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x64c {

namespace {

constexpr std::array<PhysReg, 6> kArgRegs = {
    PhysReg::RDI, PhysReg::RSI, PhysReg::RDX,
    PhysReg::RCX, PhysReg::R8,  PhysReg::R9,
};

constexpr uint8_t lo3(PhysReg r) noexcept {
    return static_cast<uint8_t>(r) & 0x07;
}

constexpr uint8_t hi1(PhysReg r) noexcept {
    return (static_cast<uint8_t>(r) >> 3) & 0x01;
}

constexpr uint8_t make_rex(bool w, uint8_t r_ext, uint8_t b_ext) noexcept {
    return static_cast<uint8_t>(0x40u | (w ? 0x08u : 0u) | ((r_ext & 1u) << 2) | (b_ext & 1u));
}

constexpr uint8_t make_modrm(uint8_t mod, uint8_t reg, uint8_t rm) noexcept {
    return static_cast<uint8_t>(((mod & 3u) << 6) | ((reg & 7u) << 3) | (rm & 7u));
}

struct BranchFixup {
    size_t patch_offset;
    BlockId target_block;
};

struct CallFixup {
    size_t patch_offset;
    std::string_view callee;
};

class CodeBuffer {
public:
    void emit_u8(uint8_t b) { bytes_.push_back(b); }

    void emit_i32(int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        for (int i = 0; i < 4; ++i) {
            bytes_.push_back(static_cast<uint8_t>((u >> (i * 8)) & 0xFFu));
        }
    }

    void emit_u64(uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            bytes_.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
        }
    }

    void patch_i32(size_t offset, int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        for (int i = 0; i < 4; ++i) {
            bytes_[offset + static_cast<size_t>(i)] =
                static_cast<uint8_t>((u >> (i * 8)) & 0xFFu);
        }
    }

    [[nodiscard]] size_t size() const noexcept { return bytes_.size(); }
    [[nodiscard]] const std::vector<uint8_t>& bytes() const noexcept { return bytes_; }

    // --- Raw x86-64 Instruction Encoders ---

    void push_reg(PhysReg r) {
        if (hi1(r) != 0) emit_u8(0x41);
        emit_u8(static_cast<uint8_t>(0x50 + lo3(r)));
    }

    void pop_reg(PhysReg r) {
        if (hi1(r) != 0) emit_u8(0x41);
        emit_u8(static_cast<uint8_t>(0x58 + lo3(r)));
    }

    void ret() { emit_u8(0xC3); }

    void mov_rr(PhysReg dst, PhysReg src) {
        if (dst == src) return;
        emit_u8(make_rex(true, hi1(src), hi1(dst)));
        emit_u8(0x89);
        emit_u8(make_modrm(3, lo3(src), lo3(dst)));
    }

    void mov_ri64(PhysReg dst, uint64_t imm) {
        emit_u8(make_rex(true, 0, hi1(dst)));
        emit_u8(static_cast<uint8_t>(0xB8 + lo3(dst)));
        emit_u64(imm);
    }

    void mov_rm_rbp(PhysReg dst, int32_t disp) {
        emit_u8(make_rex(true, hi1(dst), 0));
        emit_u8(0x8B);
        emit_u8(make_modrm(2, lo3(dst), lo3(PhysReg::RBP)));
        emit_i32(disp);
    }

    void mov_mr_rbp(int32_t disp, PhysReg src) {
        emit_u8(make_rex(true, hi1(src), 0));
        emit_u8(0x89);
        emit_u8(make_modrm(2, lo3(src), lo3(PhysReg::RBP)));
        emit_i32(disp);
    }

    void add_rsp_i32(int32_t imm) {
        emit_u8(0x48);
        emit_u8(0x81);
        emit_u8(make_modrm(3, 0, lo3(PhysReg::RSP)));
        emit_i32(imm);
    }

    void sub_rsp_i32(int32_t imm) {
        emit_u8(0x48);
        emit_u8(0x81);
        emit_u8(make_modrm(3, 5, lo3(PhysReg::RSP)));
        emit_i32(imm);
    }

    void add_rax_rcx() {
        emit_u8(0x48);
        emit_u8(0x01);
        emit_u8(make_modrm(3, lo3(PhysReg::RCX), lo3(PhysReg::RAX)));
    }

    void sub_rax_rcx() {
        emit_u8(0x48);
        emit_u8(0x29);
        emit_u8(make_modrm(3, lo3(PhysReg::RCX), lo3(PhysReg::RAX)));
    }

    void imul_rax_rcx() {
        emit_u8(0x48);
        emit_u8(0x0F);
        emit_u8(0xAF);
        emit_u8(make_modrm(3, lo3(PhysReg::RAX), lo3(PhysReg::RCX)));
    }

    void neg_rax() {
        emit_u8(0x48);
        emit_u8(0xF7);
        emit_u8(make_modrm(3, 3, lo3(PhysReg::RAX)));
    }

    void cqo() {
        emit_u8(0x48);
        emit_u8(0x99);
    }

    void idiv_rcx() {
        emit_u8(0x48);
        emit_u8(0xF7);
        emit_u8(make_modrm(3, 7, lo3(PhysReg::RCX)));
    }

    void xor_eax_eax() {
        emit_u8(0x31);
        emit_u8(0xC0);
    }

    void cmp_r_zero(PhysReg r) {
        emit_u8(make_rex(true, 0, hi1(r)));
        emit_u8(0x83);
        emit_u8(make_modrm(3, 7, lo3(r)));
        emit_u8(0x00);
    }

    void cmp_rax_rcx() {
        emit_u8(0x48);
        emit_u8(0x39);
        emit_u8(make_modrm(3, lo3(PhysReg::RCX), lo3(PhysReg::RAX)));
    }

    void setcc_al(IROp op) {
        uint8_t cc = 0x94;
        switch (op) {
        case IROp::Eq: cc = 0x94; break;
        case IROp::Neq: cc = 0x95; break;
        case IROp::Lt: cc = 0x9C; break;
        case IROp::Le: cc = 0x9E; break;
        case IROp::Gt: cc = 0x9F; break;
        case IROp::Ge: cc = 0x9D; break;
        default: break;
        }
        emit_u8(0x0F);
        emit_u8(cc);
        emit_u8(0xC0);
    }

    void movzx_rax_al() {
        emit_u8(0x48);
        emit_u8(0x0F);
        emit_u8(0xB6);
        emit_u8(0xC0);
    }

    void call_r11() {
        emit_u8(0x41);
        emit_u8(0xFF);
        emit_u8(make_modrm(3, 2, lo3(PhysReg::R11)));
    }

    size_t emit_jmp_placeholder() {
        emit_u8(0xE9);
        const size_t pos = bytes_.size();
        emit_i32(0);
        return pos;
    }

    size_t emit_jne_placeholder() {
        emit_u8(0x0F);
        emit_u8(0x85);
        const size_t pos = bytes_.size();
        emit_i32(0);
        return pos;
    }

    size_t emit_call_placeholder() {
        emit_u8(0xE8);
        const size_t pos = bytes_.size();
        emit_i32(0);
        return pos;
    }

private:
    std::vector<uint8_t> bytes_;
};

void load_vreg(CodeBuffer& buf, PhysReg dst, VReg v, const RegAllocation& alloc) {
    const VRegLoc& loc = alloc.locs[v];
    if (loc.kind == VRegLoc::Kind::Reg) {
        buf.mov_rr(dst, loc.reg);
    } else if (loc.kind == VRegLoc::Kind::Spill) {
        buf.mov_rm_rbp(dst, -static_cast<int32_t>(loc.spill_offset));
    }
}

void store_vreg(CodeBuffer& buf, VReg v, PhysReg src, const RegAllocation& alloc) {
    const VRegLoc& loc = alloc.locs[v];
    if (loc.kind == VRegLoc::Kind::Reg) {
        buf.mov_rr(loc.reg, src);
    } else if (loc.kind == VRegLoc::Kind::Spill) {
        buf.mov_mr_rbp(-static_cast<int32_t>(loc.spill_offset), src);
    }
}

} // namespace

JitModule::JitModule(JitModule&& other) noexcept
    : mem_(std::exchange(other.mem_, nullptr)),
      map_size_(std::exchange(other.map_size_, 0)),
      code_size_(std::exchange(other.code_size_, 0)),
      main_offset_(std::exchange(other.main_offset_, 0)),
      rodata_(std::move(other.rodata_)) {}

JitModule& JitModule::operator=(JitModule&& other) noexcept {
    if (this != &other) {
        release();
        mem_ = std::exchange(other.mem_, nullptr);
        map_size_ = std::exchange(other.map_size_, 0);
        code_size_ = std::exchange(other.code_size_, 0);
        main_offset_ = std::exchange(other.main_offset_, 0);
        rodata_ = std::move(other.rodata_);
    }
    return *this;
}

JitModule::~JitModule() { release(); }

void JitModule::release() noexcept {
    if (mem_ != nullptr) {
        ::munmap(mem_, map_size_);
        mem_ = nullptr;
        map_size_ = 0;
        code_size_ = 0;
        main_offset_ = 0;
    }
}

#if defined(__clang__)
__attribute__((no_sanitize("function")))
#endif
int64_t JitModule::run_main() const {
    assert(mem_ != nullptr && "cannot run uninitialized JitModule");
    const auto addr = reinterpret_cast<uintptr_t>(mem_) + main_offset_;
    using MainFn = int64_t (*)();
    const MainFn fn = std::bit_cast<MainFn>(addr);
    return fn();
}

std::expected<JitModule, JitError> JitCompiler::compile(const IRProgram& program) const {
    JitModule mod;
    mod.rodata_ = program.strings;

    std::unordered_map<std::string_view, uint64_t> extern_addrs;
    for (const IRFunction& fn : program.functions) {
        if (!fn.is_extern) continue;
        std::string sym_name(fn.name);
        void* addr = ::dlsym(RTLD_DEFAULT, sym_name.c_str());
        if (addr == nullptr) {
            return std::unexpected(
                JitError{std::format("unresolved extern symbol '{}'", fn.name)});
        }
        extern_addrs.emplace(fn.name, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(addr)));
    }

    CodeBuffer buf;
    std::unordered_map<std::string_view, size_t> fn_offsets;
    std::vector<CallFixup> call_fixups;
    const LinearScanAllocator regalloc;

    for (const IRFunction& fn : program.functions) {
        if (fn.is_extern) continue;

        fn_offsets.emplace(fn.name, buf.size());
        const RegAllocation alloc = regalloc.allocate(fn);

        const size_t callee_bytes = alloc.used_callee_saved.size() * 8;
        const size_t total_aligned = (alloc.spill_bytes + callee_bytes + 15) & ~size_t{15};
        const size_t frame_bytes = total_aligned - callee_bytes;

        buf.push_reg(PhysReg::RBP);
        buf.mov_rr(PhysReg::RBP, PhysReg::RSP);
        if (frame_bytes > 0) {
            buf.sub_rsp_i32(static_cast<int32_t>(frame_bytes));
        }
        for (PhysReg r : alloc.used_callee_saved) {
            buf.push_reg(r);
        }

        for (size_t i = 0; i < fn.params.size(); ++i) {
            const VReg p_reg = fn.params[i];
            if (alloc.locs[p_reg].kind == VRegLoc::Kind::Unassigned) continue;
            if (i < kArgRegs.size()) {
                store_vreg(buf, p_reg, kArgRegs[i], alloc);
            } else {
                const int32_t caller_offset =
                    static_cast<int32_t>(16 + (i - kArgRegs.size()) * 8);
                buf.mov_rm_rbp(PhysReg::RAX, caller_offset);
                store_vreg(buf, p_reg, PhysReg::RAX, alloc);
            }
        }

        std::vector<size_t> block_offsets(fn.blocks.size(), 0);
        std::vector<BranchFixup> branch_fixups;

        for (const BasicBlock& bb : fn.blocks) {
            block_offsets[bb.id] = buf.size();

            for (const IRInst& inst : bb.insts) {
                const VRegLoc& dst_loc = alloc.locs[inst.dst];

                switch (inst.op) {
                case IROp::ConstI64: {
                    const auto imm = static_cast<uint64_t>(inst.imm);
                    if (dst_loc.kind == VRegLoc::Kind::Reg) {
                        buf.mov_ri64(dst_loc.reg, imm);
                    } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
                        buf.mov_ri64(PhysReg::RAX, imm);
                        store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    }
                    break;
                }
                case IROp::ConstStr: {
                    const auto str_addr =
                        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(
                            mod.rodata_[inst.str_id].c_str()));
                    if (dst_loc.kind == VRegLoc::Kind::Reg) {
                        buf.mov_ri64(dst_loc.reg, str_addr);
                    } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
                        buf.mov_ri64(PhysReg::RAX, str_addr);
                        store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    }
                    break;
                }
                case IROp::Copy:
                    if (dst_loc.kind == VRegLoc::Kind::Reg) {
                        load_vreg(buf, dst_loc.reg, inst.src1, alloc);
                    } else if (dst_loc.kind == VRegLoc::Kind::Spill) {
                        if (alloc.locs[inst.src1].kind == VRegLoc::Kind::Reg) {
                            store_vreg(buf, inst.dst, alloc.locs[inst.src1].reg, alloc);
                        } else {
                            load_vreg(buf, PhysReg::RAX, inst.src1, alloc);
                            store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                        }
                    }
                    break;
                case IROp::Neg:
                    load_vreg(buf, PhysReg::RAX, inst.src1, alloc);
                    buf.neg_rax();
                    store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    break;
                case IROp::Not:
                    load_vreg(buf, PhysReg::RAX, inst.src1, alloc);
                    buf.cmp_r_zero(PhysReg::RAX);
                    buf.setcc_al(IROp::Eq);
                    buf.movzx_rax_al();
                    store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    break;
                case IROp::Add:
                case IROp::Sub:
                case IROp::Mul:
                case IROp::Div:
                case IROp::Mod:
                    load_vreg(buf, PhysReg::RAX, inst.src1, alloc);
                    load_vreg(buf, PhysReg::RCX, inst.src2, alloc);
                    if (inst.op == IROp::Add) buf.add_rax_rcx();
                    if (inst.op == IROp::Sub) buf.sub_rax_rcx();
                    if (inst.op == IROp::Mul) buf.imul_rax_rcx();
                    if (inst.op == IROp::Div) {
                        buf.cqo();
                        buf.idiv_rcx();
                    }
                    if (inst.op == IROp::Mod) {
                        buf.cqo();
                        buf.idiv_rcx();
                        buf.mov_rr(PhysReg::RAX, PhysReg::RDX);
                    }
                    store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    break;
                case IROp::Eq:
                case IROp::Neq:
                case IROp::Lt:
                case IROp::Le:
                case IROp::Gt:
                case IROp::Ge:
                    load_vreg(buf, PhysReg::RAX, inst.src1, alloc);
                    load_vreg(buf, PhysReg::RCX, inst.src2, alloc);
                    buf.cmp_rax_rcx();
                    buf.setcc_al(inst.op);
                    buf.movzx_rax_al();
                    store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    break;
                case IROp::Call: {
                    const size_t n_args = inst.args.size();
                    const size_t stack_args =
                        (n_args > kArgRegs.size()) ? (n_args - kArgRegs.size()) : 0;
                    const size_t pad_bytes = (stack_args % 2 == 1) ? 8 : 0;
                    const size_t pushed_bytes = pad_bytes + stack_args * 8;

                    if (pad_bytes > 0) {
                        buf.sub_rsp_i32(8);
                    }
                    for (size_t i = n_args; i > kArgRegs.size(); --i) {
                        load_vreg(buf, PhysReg::RAX, inst.args[i - 1], alloc);
                        buf.push_reg(PhysReg::RAX);
                    }
                    const size_t reg_args = std::min(n_args, kArgRegs.size());
                    for (size_t i = 0; i < reg_args; ++i) {
                        load_vreg(buf, kArgRegs[i], inst.args[i], alloc);
                    }
                    if (inst.is_variadic_call) {
                        buf.xor_eax_eax();
                    }

                    if (auto ext = extern_addrs.find(inst.callee); ext != extern_addrs.end()) {
                        // Use R11 (never live across calls) so RAX stays 0 for variadics.
                        buf.mov_ri64(PhysReg::R11, ext->second);
                        buf.call_r11();
                    } else {
                        const size_t patch_pos = buf.emit_call_placeholder();
                        call_fixups.push_back(
                            CallFixup{.patch_offset = patch_pos, .callee = inst.callee});
                    }

                    if (pushed_bytes > 0) {
                        buf.add_rsp_i32(static_cast<int32_t>(pushed_bytes));
                    }
                    store_vreg(buf, inst.dst, PhysReg::RAX, alloc);
                    break;
                }
                }
            }

            switch (bb.term.kind) {
            case Terminator::Kind::Jump:
                if (bb.term.jump.target != bb.id + 1) {
                    const size_t pos = buf.emit_jmp_placeholder();
                    branch_fixups.push_back(
                        BranchFixup{.patch_offset = pos, .target_block = bb.term.jump.target});
                }
                break;
            case Terminator::Kind::CondBr: {
                const auto& br = bb.term.cond_br;
                const VRegLoc& loc = alloc.locs[br.cond];
                if (loc.kind == VRegLoc::Kind::Reg) {
                    buf.cmp_r_zero(loc.reg);
                } else {
                    load_vreg(buf, PhysReg::RAX, br.cond, alloc);
                    buf.cmp_r_zero(PhysReg::RAX);
                }
                const size_t t_pos = buf.emit_jne_placeholder();
                branch_fixups.push_back(
                    BranchFixup{.patch_offset = t_pos, .target_block = br.true_target});
                if (br.false_target != bb.id + 1) {
                    const size_t f_pos = buf.emit_jmp_placeholder();
                    branch_fixups.push_back(
                        BranchFixup{.patch_offset = f_pos, .target_block = br.false_target});
                }
                break;
            }
            case Terminator::Kind::Ret:
                load_vreg(buf, PhysReg::RAX, bb.term.ret.val, alloc);
                for (PhysReg r : std::views::reverse(alloc.used_callee_saved)) {
                    buf.pop_reg(r);
                }
                buf.mov_rr(PhysReg::RSP, PhysReg::RBP);
                buf.pop_reg(PhysReg::RBP);
                buf.ret();
                break;
            }
        }

        for (const BranchFixup& fix : branch_fixups) {
            const int64_t rel = static_cast<int64_t>(block_offsets[fix.target_block]) -
                                static_cast<int64_t>(fix.patch_offset + 4);
            buf.patch_i32(fix.patch_offset, static_cast<int32_t>(rel));
        }
    }

    for (const CallFixup& fix : call_fixups) {
        const auto it = fn_offsets.find(fix.callee);
        if (it == fn_offsets.end()) {
            return std::unexpected(
                JitError{std::format("unresolved internal function '{}'", fix.callee)});
        }
        const int64_t rel = static_cast<int64_t>(it->second) -
                            static_cast<int64_t>(fix.patch_offset + 4);
        buf.patch_i32(fix.patch_offset, static_cast<int32_t>(rel));
    }

    auto main_it = fn_offsets.find("main");
    if (main_it == fn_offsets.end()) {
        return std::unexpected(JitError{"missing 'main' function"});
    }

    const long page_sz_raw = ::sysconf(_SC_PAGESIZE);
    const size_t page_sz = (page_sz_raw > 0) ? static_cast<size_t>(page_sz_raw) : size_t{4096};
    const size_t needed = std::max<size_t>(buf.size(), 1);
    const size_t map_size = ((needed + page_sz - 1) / page_sz) * page_sz;

    void* mem = ::mmap(nullptr, map_size, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        return std::unexpected(JitError{"mmap failed allocating JIT buffer"});
    }

    std::memcpy(mem, buf.bytes().data(), buf.size());
    if (::mprotect(mem, map_size, PROT_READ | PROT_EXEC) != 0) {
        ::munmap(mem, map_size);
        return std::unexpected(JitError{"mprotect failed enabling PROT_EXEC"});
    }

    mod.mem_ = mem;
    mod.map_size_ = map_size;
    mod.code_size_ = buf.size();
    mod.main_offset_ = main_it->second;
    return mod;
}

} // namespace x64c