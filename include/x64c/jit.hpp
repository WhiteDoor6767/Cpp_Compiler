#pragma once

#include "x64c/ir.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace x64c {

struct JitError {
    std::string message;
};

class JitModule {
public:
    JitModule() = default;
    JitModule(const JitModule&) = delete;
    JitModule& operator=(const JitModule&) = delete;

    JitModule(JitModule&& other) noexcept;
    JitModule& operator=(JitModule&& other) noexcept;
    ~JitModule();

    [[nodiscard]] int64_t run_main() const;
    [[nodiscard]] size_t code_bytes() const noexcept { return code_size_; }

private:
    friend class JitCompiler;

    void release() noexcept;

    void* mem_ = nullptr;
    size_t map_size_ = 0;
    size_t code_size_ = 0;
    size_t main_offset_ = 0;
    std::vector<std::string> rodata_;
};

class JitCompiler {
public:
    [[nodiscard]] std::expected<JitModule, JitError> compile(const IRProgram& program) const;
};

} // namespace x64c