#include "x64c/opt.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

namespace x64c {

namespace {

constexpr bool is_binary_alu_or_cmp(IROp op) noexcept {
    switch (op) {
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
        return true;
    default:
        return false;
    }
}

std::optional<int64_t> eval_binary_const(IROp op, int64_t a, int64_t b) noexcept {
    constexpr int64_t kMinI64 = std::numeric_limits<int64_t>::min();
    const auto ua = static_cast<uint64_t>(a);
    const auto ub = static_cast<uint64_t>(b);

    switch (op) {
    case IROp::Add: return static_cast<int64_t>(ua + ub);
    case IROp::Sub: return static_cast<int64_t>(ua - ub);
    case IROp::Mul: return static_cast<int64_t>(ua * ub);
    case IROp::Div:
        if (b == 0 || (a == kMinI64 && b == -1)) return std::nullopt;
        return a / b;
    case IROp::Mod:
        if (b == 0 || (a == kMinI64 && b == -1)) return std::nullopt;
        return a % b;
    case IROp::Eq: return (a == b) ? 1 : 0;
    case IROp::Neq: return (a != b) ? 1 : 0;
    case IROp::Lt: return (a < b) ? 1 : 0;
    case IROp::Le: return (a <= b) ? 1 : 0;
    case IROp::Gt: return (a > b) ? 1 : 0;
    case IROp::Ge: return (a >= b) ? 1 : 0;
    default: return std::nullopt;
    }
}

void make_const(IRInst& inst, int64_t imm) noexcept {
    inst.op = IROp::ConstI64;
    inst.src1 = kInvalidVReg;
    inst.src2 = kInvalidVReg;
    inst.imm = imm;
}

void make_copy(IRInst& inst, VReg src) noexcept {
    inst.op = IROp::Copy;
    inst.src1 = src;
    inst.src2 = kInvalidVReg;
    inst.imm = 0;
}

bool fold_constants_and_algebra(IRFunction& fn, OptStats& stats) {
    bool changed = false;

    for (BasicBlock& bb : fn.blocks) {
        std::unordered_map<VReg, int64_t> consts;

        for (IRInst& inst : bb.insts) {
            if (inst.op == IROp::ConstI64) {
                consts[inst.dst] = inst.imm;
                continue;
            }

            if (inst.op == IROp::Copy) {
                if (auto it = consts.find(inst.src1); it != consts.end()) {
                    make_const(inst, it->second);
                    consts[inst.dst] = it->second;
                    ++stats.constants_folded;
                    changed = true;
                } else {
                    consts.erase(inst.dst);
                }
                continue;
            }

            if (inst.op == IROp::Neg || inst.op == IROp::Not) {
                if (auto it = consts.find(inst.src1); it != consts.end()) {
                    if (inst.op == IROp::Neg) {
                        if (it->second != std::numeric_limits<int64_t>::min()) {
                            const int64_t val = -it->second;
                            make_const(inst, val);
                            consts[inst.dst] = val;
                            ++stats.constants_folded;
                            changed = true;
                            continue;
                        }
                    } else {
                        const int64_t val = (it->second == 0) ? 1 : 0;
                        make_const(inst, val);
                        consts[inst.dst] = val;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                }
                consts.erase(inst.dst);
                continue;
            }

            if (is_binary_alu_or_cmp(inst.op)) {
                auto lit = consts.find(inst.src1);
                auto rit = consts.find(inst.src2);

                if (lit != consts.end() && rit != consts.end()) {
                    if (auto val = eval_binary_const(inst.op, lit->second, rit->second)) {
                        make_const(inst, *val);
                        consts[inst.dst] = *val;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                }

                // Algebraic identities when one operand is constant or both are identical.
                bool simplified = false;
                if (inst.op == IROp::Add) {
                    if (rit != consts.end() && rit->second == 0) {
                        make_copy(inst, inst.src1);
                        simplified = true;
                    } else if (lit != consts.end() && lit->second == 0) {
                        make_copy(inst, inst.src2);
                        simplified = true;
                    }
                } else if (inst.op == IROp::Sub) {
                    if (rit != consts.end() && rit->second == 0) {
                        make_copy(inst, inst.src1);
                        simplified = true;
                    } else if (inst.src1 == inst.src2) {
                        make_const(inst, 0);
                        consts[inst.dst] = 0;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                } else if (inst.op == IROp::Mul) {
                    if ((lit != consts.end() && lit->second == 0) ||
                        (rit != consts.end() && rit->second == 0)) {
                        make_const(inst, 0);
                        consts[inst.dst] = 0;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                    if (rit != consts.end() && rit->second == 1) {
                        make_copy(inst, inst.src1);
                        simplified = true;
                    } else if (lit != consts.end() && lit->second == 1) {
                        make_copy(inst, inst.src2);
                        simplified = true;
                    }
                } else if (inst.op == IROp::Div && rit != consts.end() && rit->second == 1) {
                    make_copy(inst, inst.src1);
                    simplified = true;
                } else if (inst.src1 == inst.src2) {
                    if (inst.op == IROp::Eq || inst.op == IROp::Le || inst.op == IROp::Ge) {
                        make_const(inst, 1);
                        consts[inst.dst] = 1;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                    if (inst.op == IROp::Neq || inst.op == IROp::Lt || inst.op == IROp::Gt) {
                        make_const(inst, 0);
                        consts[inst.dst] = 0;
                        ++stats.constants_folded;
                        changed = true;
                        continue;
                    }
                }

                if (simplified) {
                    consts.erase(inst.dst);
                    ++stats.constants_folded;
                    changed = true;
                    continue;
                }
            }

            consts.erase(inst.dst);
        }

        if (bb.term.kind == Terminator::Kind::CondBr) {
            if (auto it = consts.find(bb.term.cond_br.cond); it != consts.end()) {
                const BlockId target = (it->second != 0) ? bb.term.cond_br.true_target
                                                         : bb.term.cond_br.false_target;
                bb.term = Terminator{.kind = Terminator::Kind::Jump, .jump = {target}};
                ++stats.branches_simplified;
                changed = true;
            }
        }
    }
    return changed;
}

VReg resolve_copy(const std::unordered_map<VReg, VReg>& copies, VReg v) noexcept {
    while (true) {
        auto it = copies.find(v);
        if (it == copies.end() || it->second == v) {
            return v;
        }
        v = it->second;
    }
}

bool propagate_copies(IRFunction& fn, OptStats& stats) {
    bool changed = false;

    for (BasicBlock& bb : fn.blocks) {
        std::unordered_map<VReg, VReg> copies;

        auto rewrite_use = [&](VReg& reg) {
            if (reg == kInvalidVReg) return;
            const VReg root = resolve_copy(copies, reg);
            if (root != reg) {
                reg = root;
                ++stats.copies_propagated;
                changed = true;
            }
        };

        for (IRInst& inst : bb.insts) {
            switch (inst.op) {
            case IROp::Copy:
            case IROp::Neg:
            case IROp::Not:
                rewrite_use(inst.src1);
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
                rewrite_use(inst.src1);
                rewrite_use(inst.src2);
                break;
            case IROp::Call:
                for (VReg& arg : inst.args) {
                    rewrite_use(arg);
                }
                break;
            case IROp::ConstI64:
            case IROp::ConstStr:
                break;
            }

            // Kill both `dst`'s old alias and any alias pointing TO `dst`'s old value.
            copies.erase(inst.dst);
            std::erase_if(copies, [&](const auto& kv) { return kv.second == inst.dst; });

            if (inst.op == IROp::Copy && inst.dst != inst.src1) {
                copies[inst.dst] = inst.src1;
            }
        }

        if (bb.term.kind == Terminator::Kind::CondBr) {
            rewrite_use(bb.term.cond_br.cond);
        } else if (bb.term.kind == Terminator::Kind::Ret) {
            rewrite_use(bb.term.ret.val);
        }
    }
    return changed;
}

bool prune_unreachable_blocks(IRFunction& fn, OptStats& stats) {
    if (fn.blocks.empty()) return false;

    std::vector<bool> reachable(fn.blocks.size(), false);
    std::vector<BlockId> stack{0};
    reachable[0] = true;

    while (!stack.empty()) {
        const BlockId id = stack.back();
        stack.pop_back();
        const BasicBlock& bb = fn.blocks[id];

        auto visit = [&](BlockId target) {
            if (!reachable[target]) {
                reachable[target] = true;
                stack.push_back(target);
            }
        };

        if (bb.term.kind == Terminator::Kind::Jump) {
            visit(bb.term.jump.target);
        } else if (bb.term.kind == Terminator::Kind::CondBr) {
            visit(bb.term.cond_br.true_target);
            visit(bb.term.cond_br.false_target);
        }
    }

    const size_t reachable_count = static_cast<size_t>(std::ranges::count(reachable, true));
    if (reachable_count == fn.blocks.size()) {
        return false;
    }

    std::vector<BlockId> remap(fn.blocks.size(), kInvalidBlock);
    std::vector<BasicBlock> kept;
    kept.reserve(reachable_count);
    for (size_t i = 0; i < fn.blocks.size(); ++i) {
        if (reachable[i]) {
            remap[i] = static_cast<BlockId>(kept.size());
            kept.push_back(std::move(fn.blocks[i]));
        }
    }

    stats.dead_blocks_removed += (fn.blocks.size() - kept.size());
    for (size_t i = 0; i < kept.size(); ++i) {
        kept[i].id = static_cast<BlockId>(i);
        if (kept[i].term.kind == Terminator::Kind::Jump) {
            kept[i].term.jump.target = remap[kept[i].term.jump.target];
        } else if (kept[i].term.kind == Terminator::Kind::CondBr) {
            kept[i].term.cond_br.true_target = remap[kept[i].term.cond_br.true_target];
            kept[i].term.cond_br.false_target = remap[kept[i].term.cond_br.false_target];
        }
    }
    fn.blocks = std::move(kept);
    return true;
}

bool inst_reads_vreg(const IRInst& inst, VReg target) noexcept {
    switch (inst.op) {
    case IROp::Copy:
    case IROp::Neg:
    case IROp::Not:
        return inst.src1 == target;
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
        return inst.src1 == target || inst.src2 == target;
    case IROp::Call:
        return std::ranges::find(inst.args, target) != inst.args.end();
    case IROp::ConstI64:
    case IROp::ConstStr:
        return false;
    }
    return false;
}

bool eliminate_dead_code(IRFunction& fn, OptStats& stats) {
    bool changed = false;

    std::vector<uint32_t> uses(fn.next_vreg, 0);
    for (const BasicBlock& bb : fn.blocks) {
        for (const IRInst& inst : bb.insts) {
            if (inst.op == IROp::Copy || inst.op == IROp::Neg || inst.op == IROp::Not) {
                ++uses[inst.src1];
            } else if (is_binary_alu_or_cmp(inst.op)) {
                ++uses[inst.src1];
                ++uses[inst.src2];
            } else if (inst.op == IROp::Call) {
                for (VReg arg : inst.args) {
                    ++uses[arg];
                }
            }
        }
        if (bb.term.kind == Terminator::Kind::CondBr) {
            ++uses[bb.term.cond_br.cond];
        } else if (bb.term.kind == Terminator::Kind::Ret) {
            ++uses[bb.term.ret.val];
        }
    }

    for (BasicBlock& bb : fn.blocks) {
        std::vector<IRInst> kept;
        kept.reserve(bb.insts.size());

        for (size_t i = 0; i < bb.insts.size(); ++i) {
            const IRInst& inst = bb.insts[i];
            if (inst.op == IROp::Call) {
                kept.push_back(inst);
                continue;
            }
            if (inst.op == IROp::Copy && inst.dst == inst.src1) {
                ++stats.dead_insts_removed;
                changed = true;
                continue;
            }
            if (uses[inst.dst] == 0) {
                ++stats.dead_insts_removed;
                changed = true;
                continue;
            }

            // Local dead store: `dst` is overwritten later in this block before any read.
            bool dead_overwrite = false;
            for (size_t j = i + 1; j < bb.insts.size(); ++j) {
                if (inst_reads_vreg(bb.insts[j], inst.dst)) {
                    break;
                }
                if (bb.insts[j].dst == inst.dst) {
                    dead_overwrite = true;
                    break;
                }
            }
            if (dead_overwrite) {
                ++stats.dead_insts_removed;
                changed = true;
                continue;
            }

            kept.push_back(inst);
        }

        bb.insts = std::move(kept);
    }
    return changed;
}

} // namespace

OptStats Optimizer::optimize(IRProgram& program) const {
    OptStats stats;
    for (IRFunction& fn : program.functions) {
        if (fn.is_extern) {
            continue;
        }
        for (int iter = 0; iter < 8; ++iter) {
            bool any = false;
            any |= fold_constants_and_algebra(fn, stats);
            any |= propagate_copies(fn, stats);
            any |= prune_unreachable_blocks(fn, stats);
            any |= eliminate_dead_code(fn, stats);
            if (!any) {
                break;
            }
        }
    }
    return stats;
}

} // namespace x64c