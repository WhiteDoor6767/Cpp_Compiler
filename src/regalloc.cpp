#include "x64c/regalloc.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace x64c {

namespace {

constexpr std::array<PhysReg, 5> kCalleeSaved = {
    PhysReg::RBX, PhysReg::R12, PhysReg::R13, PhysReg::R14, PhysReg::R15,
};
constexpr std::array<PhysReg, 2> kCallerSaved = {
    PhysReg::R10, PhysReg::R11,
};

constexpr bool is_callee_saved(PhysReg r) noexcept {
    return r == PhysReg::RBX || r == PhysReg::R12 || r == PhysReg::R13 ||
           r == PhysReg::R14 || r == PhysReg::R15;
}

template <typename Fn>
void for_each_use(const IRInst& inst, Fn&& fn) {
    switch (inst.op) {
    case IROp::Copy:
    case IROp::Neg:
    case IROp::Not:
        fn(inst.src1);
        return;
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
        fn(inst.src1);
        fn(inst.src2);
        return;
    case IROp::Call:
        for (VReg arg : inst.args) {
            fn(arg);
        }
        return;
    case IROp::ConstI64:
    case IROp::ConstStr:
        return;
    }
}

template <typename Fn>
void for_each_term_use(const Terminator& term, Fn&& fn) {
    if (term.kind == Terminator::Kind::CondBr) {
        fn(term.cond_br.cond);
    } else if (term.kind == Terminator::Kind::Ret) {
        fn(term.ret.val);
    }
}

void set_bit(std::vector<uint64_t>& bs, VReg v) noexcept {
    bs[static_cast<size_t>(v) / 64] |= (uint64_t{1} << (static_cast<size_t>(v) % 64));
}

bool test_bit(const std::vector<uint64_t>& bs, VReg v) noexcept {
    return (bs[static_cast<size_t>(v) / 64] & (uint64_t{1} << (static_cast<size_t>(v) % 64))) != 0;
}

struct ActiveEntry {
    VReg vreg;
    uint32_t end;
    PhysReg reg;
};

} // namespace

RegAllocation LinearScanAllocator::allocate(const IRFunction& fn) const {
    RegAllocation result;
    result.locs.resize(fn.next_vreg);

    if (fn.is_extern || fn.blocks.empty() || fn.next_vreg == 0) {
        return result;
    }

    const size_t n_blocks = fn.blocks.size();
    const size_t n_vregs = fn.next_vreg;
    const size_t words = std::max<size_t>(1, (n_vregs + 63) / 64);

    // 1. Linear instruction numbering (entry params at pos 0, then instructions/terminators).
    std::vector<uint32_t> block_start(n_blocks, 0);
    std::vector<uint32_t> block_end(n_blocks, 0);
    std::vector<uint32_t> call_positions;
    uint32_t cur_pos = 1;
    for (size_t b = 0; b < n_blocks; ++b) {
        block_start[b] = cur_pos;
        for (size_t i = 0; i < fn.blocks[b].insts.size(); ++i) {
            if (fn.blocks[b].insts[i].op == IROp::Call) {
                call_positions.push_back(cur_pos);
            }
            ++cur_pos;
        }
        block_end[b] = cur_pos; // terminator position
        ++cur_pos;
    }

    // 2. Per-block upward-exposed `use` and `def` bitsets.
    std::vector<std::vector<uint64_t>> use_set(n_blocks, std::vector<uint64_t>(words, 0));
    std::vector<std::vector<uint64_t>> def_set(n_blocks, std::vector<uint64_t>(words, 0));
    for (size_t b = 0; b < n_blocks; ++b) {
        const BasicBlock& bb = fn.blocks[b];
        for (const IRInst& inst : bb.insts) {
            for_each_use(inst, [&](VReg u) {
                if (!test_bit(def_set[b], u)) {
                    set_bit(use_set[b], u);
                }
            });
            set_bit(def_set[b], inst.dst);
        }
        for_each_term_use(bb.term, [&](VReg u) {
            if (!test_bit(def_set[b], u)) {
                set_bit(use_set[b], u);
            }
        });
    }

    // 3. Iterative backward dataflow fixed point for live_in / live_out.
    std::vector<std::vector<uint64_t>> live_in(n_blocks, std::vector<uint64_t>(words, 0));
    std::vector<std::vector<uint64_t>> live_out(n_blocks, std::vector<uint64_t>(words, 0));
    std::vector<uint64_t> tmp_out(words, 0);
    std::vector<uint64_t> tmp_in(words, 0);

    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t b = n_blocks; b > 0; --b) {
            const size_t idx = b - 1;
            std::ranges::fill(tmp_out, 0);

            auto merge_succ = [&](BlockId succ) {
                for (size_t w = 0; w < words; ++w) {
                    tmp_out[w] |= live_in[succ][w];
                }
            };

            const Terminator& term = fn.blocks[idx].term;
            if (term.kind == Terminator::Kind::Jump) {
                merge_succ(term.jump.target);
            } else if (term.kind == Terminator::Kind::CondBr) {
                merge_succ(term.cond_br.true_target);
                merge_succ(term.cond_br.false_target);
            }

            for (size_t w = 0; w < words; ++w) {
                tmp_in[w] = use_set[idx][w] | (tmp_out[w] & ~def_set[idx][w]);
            }

            if (tmp_out != live_out[idx] || tmp_in != live_in[idx]) {
                live_out[idx] = tmp_out;
                live_in[idx] = tmp_in;
                changed = true;
            }
        }
    }

    // 4. Build coalesced [start, end] live intervals across blocks.
    std::vector<bool> has_range(n_vregs, false);
    std::vector<uint32_t> iv_start(n_vregs, 0);
    std::vector<uint32_t> iv_end(n_vregs, 0);

    auto add_range = [&](VReg v, uint32_t lo, uint32_t hi) noexcept {
        if (!has_range[v]) {
            has_range[v] = true;
            iv_start[v] = lo;
            iv_end[v] = hi;
        } else {
            iv_start[v] = std::min(iv_start[v], lo);
            iv_end[v] = std::max(iv_end[v], hi);
        }
    };

    constexpr uint32_t kNoActiveEnd = std::numeric_limits<uint32_t>::max();
    std::vector<uint32_t> active_end(n_vregs, kNoActiveEnd);

    for (size_t b = 0; b < n_blocks; ++b) {
        std::ranges::fill(active_end, kNoActiveEnd);
        for (VReg v = 0; v < n_vregs; ++v) {
            if (test_bit(live_out[b], v)) {
                active_end[v] = block_end[b];
            }
        }

        const BasicBlock& bb = fn.blocks[b];
        for_each_term_use(bb.term, [&](VReg u) {
            if (active_end[u] == kNoActiveEnd) {
                active_end[u] = block_end[b];
            }
        });

        for (size_t k = bb.insts.size(); k > 0; --k) {
            const uint32_t pos = block_start[b] + static_cast<uint32_t>(k - 1);
            const IRInst& inst = bb.insts[k - 1];

            if (active_end[inst.dst] != kNoActiveEnd) {
                add_range(inst.dst, pos, active_end[inst.dst]);
                active_end[inst.dst] = kNoActiveEnd;
            } else {
                add_range(inst.dst, pos, pos);
            }

            for_each_use(inst, [&](VReg u) {
                if (active_end[u] == kNoActiveEnd) {
                    active_end[u] = pos;
                }
            });
        }

        for (VReg v = 0; v < n_vregs; ++v) {
            if (active_end[v] != kNoActiveEnd) {
                add_range(v, block_start[b], active_end[v]);
            }
        }
    }

    for (VReg param_v : fn.params) {
        if (has_range[param_v]) {
            add_range(param_v, 0, iv_end[param_v]);
        }
    }

    for (VReg v = 0; v < n_vregs; ++v) {
        if (!has_range[v]) continue;
        bool crosses = false;
        for (uint32_t cpos : call_positions) {
            if (iv_start[v] < cpos && iv_end[v] > cpos) {
                crosses = true;
                break;
            }
        }
        result.intervals.push_back(LiveInterval{
            .vreg = v,
            .start = iv_start[v],
            .end = iv_end[v],
            .crosses_call = crosses,
        });
    }

    std::ranges::sort(result.intervals, [](const LiveInterval& a, const LiveInterval& b) {
        if (a.start != b.start) return a.start < b.start;
        if (a.end != b.end) return a.end < b.end;
        return a.vreg < b.vreg;
    });

    // 5. Linear Scan register assignment + spilling.
    std::array<bool, 16> reg_in_use{};
    std::vector<ActiveEntry> active;

    auto allocate_spill = [&](VReg v) {
        result.spill_bytes += 8;
        result.locs[v] = VRegLoc{
            .kind = VRegLoc::Kind::Spill,
            .reg = PhysReg::RAX,
            .spill_offset = result.spill_bytes,
        };
    };

    auto pick_free_reg = [&](bool need_callee_saved) -> std::pair<bool, PhysReg> {
        if (!need_callee_saved) {
            for (PhysReg r : kCallerSaved) {
                if (!reg_in_use[static_cast<size_t>(r)]) return {true, r};
            }
        }
        for (PhysReg r : kCalleeSaved) {
            if (!reg_in_use[static_cast<size_t>(r)]) return {true, r};
        }
        return {false, PhysReg::RAX};
    };

    for (const LiveInterval& iv : result.intervals) {
        // Expire intervals that ended at or before `iv.start`.
        std::erase_if(active, [&](const ActiveEntry& act) {
            if (act.end <= iv.start) {
                reg_in_use[static_cast<size_t>(act.reg)] = false;
                return true;
            }
            return false;
        });

        auto [found, free_reg] = pick_free_reg(iv.crosses_call);
        if (found) {
            reg_in_use[static_cast<size_t>(free_reg)] = true;
            result.locs[iv.vreg] = VRegLoc{.kind = VRegLoc::Kind::Reg, .reg = free_reg};
            active.push_back(ActiveEntry{.vreg = iv.vreg, .end = iv.end, .reg = free_reg});
            continue;
        }

        // Spill the active interval with the furthest end among eligible registers.
        size_t best_idx = active.size();
        for (size_t i = 0; i < active.size(); ++i) {
            if (iv.crosses_call && !is_callee_saved(active[i].reg)) {
                continue;
            }
            if (best_idx == active.size() || active[i].end > active[best_idx].end) {
                best_idx = i;
            }
        }

        if (best_idx < active.size() && active[best_idx].end > iv.end) {
            const PhysReg stolen_reg = active[best_idx].reg;
            allocate_spill(active[best_idx].vreg);
            active[best_idx] = ActiveEntry{.vreg = iv.vreg, .end = iv.end, .reg = stolen_reg};
            result.locs[iv.vreg] = VRegLoc{.kind = VRegLoc::Kind::Reg, .reg = stolen_reg};
        } else {
            allocate_spill(iv.vreg);
        }
    }

    // Record callee-saved registers actually used so prologue/epilogue only saves those.
    std::array<bool, 16> seen_callee{};
    for (const VRegLoc& loc : result.locs) {
        if (loc.kind == VRegLoc::Kind::Reg && is_callee_saved(loc.reg)) {
            const size_t idx = static_cast<size_t>(loc.reg);
            if (!seen_callee[idx]) {
                seen_callee[idx] = true;
                result.used_callee_saved.push_back(loc.reg);
            }
        }
    }

    return result;
}

} // namespace x64c