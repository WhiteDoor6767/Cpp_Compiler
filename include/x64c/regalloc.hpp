#pragma once

#include "x64c/ir.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace x64c {

enum class PhysReg : uint8_t {
    RAX = 0,
    RCX = 1,
    RDX = 2,
    RBX = 3,
    RSP = 4,
    RBP = 5,
    RSI = 6,
    RDI = 7,
    R8 = 8,
    R9 = 9,
    R10 = 10,
    R11 = 11,
    R12 = 12,
    R13 = 13,
    R14 = 14,
    R15 = 15,
};

[[nodiscard]] constexpr std::string_view phys_reg_name(PhysReg reg) noexcept {
    switch (reg) {
    case PhysReg::RAX: return "rax";
    case PhysReg::RCX: return "rcx";
    case PhysReg::RDX: return "rdx";
    case PhysReg::RBX: return "rbx";
    case PhysReg::RSP: return "rsp";
    case PhysReg::RBP: return "rbp";
    case PhysReg::RSI: return "rsi";
    case PhysReg::RDI: return "rdi";
    case PhysReg::R8: return "r8";
    case PhysReg::R9: return "r9";
    case PhysReg::R10: return "r10";
    case PhysReg::R11: return "r11";
    case PhysReg::R12: return "r12";
    case PhysReg::R13: return "r13";
    case PhysReg::R14: return "r14";
    case PhysReg::R15: return "r15";
    }
    return "unknown";
}

struct VRegLoc {
    enum class Kind : uint8_t {
        Unassigned,
        Reg,
        Spill,
    };

    Kind kind = Kind::Unassigned;
    PhysReg reg = PhysReg::RAX;
    size_t spill_offset = 0; // positive offset from rbp: [rbp - spill_offset]
};

struct LiveInterval {
    VReg vreg = kInvalidVReg;
    uint32_t start = 0;
    uint32_t end = 0;
    bool crosses_call = false;
};

struct RegAllocation {
    std::vector<VRegLoc> locs;
    std::vector<PhysReg> used_callee_saved;
    std::vector<LiveInterval> intervals;
    size_t spill_bytes = 0;
};

class LinearScanAllocator {
public:
    [[nodiscard]] RegAllocation allocate(const IRFunction& fn) const;
};

} // namespace x64c