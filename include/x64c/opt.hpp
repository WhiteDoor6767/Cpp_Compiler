#pragma once

#include "x64c/ir.hpp"

#include <cstddef>

namespace x64c {

struct OptStats {
    size_t constants_folded = 0;
    size_t copies_propagated = 0;
    size_t dead_insts_removed = 0;
    size_t dead_blocks_removed = 0;
    size_t branches_simplified = 0;
};

class Optimizer {
public:
    OptStats optimize(IRProgram& program) const;
};

} // namespace x64c