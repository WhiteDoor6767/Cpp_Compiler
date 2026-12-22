#pragma once

#include "x64c/ast.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace x64c {

using VReg = uint32_t;
using BlockId = uint32_t;
using StrId = uint32_t;

inline constexpr VReg kInvalidVReg = UINT32_MAX;
inline constexpr BlockId kInvalidBlock = UINT32_MAX;

enum class IROp : uint8_t {
    ConstI64, // dst = imm
    ConstStr, // dst = &strings[str_id]
    Copy,     // dst = src1
    Neg,      // dst = -src1
    Not,      // dst = (src1 == 0) ? 1 : 0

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

    Call, // dst = callee(args...)
};

struct IRInst {
    IROp op = IROp::Copy;
    VReg dst = kInvalidVReg;
    VReg src1 = kInvalidVReg;
    VReg src2 = kInvalidVReg;
    int64_t imm = 0;
    StrId str_id = 0;
    std::string_view callee{};
    std::vector<VReg> args{};
    bool is_variadic_call = false;
};

struct TermJump {
    BlockId target = kInvalidBlock;
};

struct TermCondBr {
    VReg cond = kInvalidVReg;
    BlockId true_target = kInvalidBlock;
    BlockId false_target = kInvalidBlock;
};

struct TermRet {
    VReg val = kInvalidVReg;
};

struct Terminator {
    enum class Kind : uint8_t {
        Jump,
        CondBr,
        Ret,
    };

    Kind kind = Kind::Jump;
    TermJump jump{};
    TermCondBr cond_br{};
    TermRet ret{};
};

struct BasicBlock {
    BlockId id = 0;
    std::string label;
    std::vector<IRInst> insts;
    Terminator term{};
    bool has_term = false;
};

struct IRFunction {
    std::string_view name;
    std::vector<VReg> params;
    std::vector<BasicBlock> blocks;
    uint32_t next_vreg = 0;
    bool is_extern = false;
    bool is_variadic = false;
};

struct IRProgram {
    std::vector<std::string> strings;
    std::vector<IRFunction> functions;
};

struct LowerError {
    uint32_t line = 0;
    uint32_t col = 0;
    std::string message;
};

class IRLower {
public:
    [[nodiscard]] std::expected<IRProgram, LowerError> lower(const Program& program);
};

[[nodiscard]] std::string dump_ir(const IRProgram& program);

} // namespace x64c