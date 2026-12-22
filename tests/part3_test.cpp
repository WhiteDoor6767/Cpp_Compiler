#include "x64c/arena.hpp"
#include "x64c/codegen_x64.hpp"
#include "x64c/ir.hpp"
#include "x64c/jit.hpp"
#include "x64c/opt.hpp"
#include "x64c/parser.hpp"
#include "x64c/regalloc.hpp"
#include "x64c/sema.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

x64c::IRProgram build_ir(std::string_view src) {
    x64c::Arena arena;
    x64c::Parser parser(src, arena);
    auto prog = parser.parse_program();
    EXPECT_TRUE(prog.has_value()) << (prog ? "" : prog.error().message);

    x64c::Sema sema;
    auto sem = sema.check(*prog);
    EXPECT_TRUE(sem.has_value()) << (sem ? "" : sem.error().message);

    x64c::IRLower lowerer;
    auto ir = lowerer.lower(*prog);
    EXPECT_TRUE(ir.has_value()) << (ir ? "" : ir.error().message);
    return std::move(*ir);
}

int64_t jit_run(std::string_view src, bool optimize) {
    x64c::IRProgram ir = build_ir(src);
    if (optimize) {
        x64c::Optimizer opt;
        (void)opt.optimize(ir);
    }
    x64c::JitCompiler jit;
    auto mod = jit.compile(ir);
    EXPECT_TRUE(mod.has_value()) << (mod ? "" : mod.error().message);
    if (!mod) return -1;
    return mod->run_main();
}

int aot_run_exit(std::string_view src, bool optimize) {
    x64c::IRProgram ir = build_ir(src);
    if (optimize) {
        x64c::Optimizer opt;
        (void)opt.optimize(ir);
    }
    x64c::CodegenX64 cg;
    auto asm_src = cg.emit(ir);
    EXPECT_TRUE(asm_src.has_value());
    if (!asm_src) return -1;

    std::string tmpl = (std::filesystem::temp_directory_path() / "x64c_p3_XXXXXX").string();
    char* dir = ::mkdtemp(tmpl.data());
    EXPECT_NE(dir, nullptr);
    if (dir == nullptr) return -1;

    const std::filesystem::path tmp_dir(dir);
    const std::filesystem::path asm_path = tmp_dir / "prog.s";
    const std::filesystem::path bin_path = tmp_dir / "prog";
    {
        std::ofstream out(asm_path);
        out << *asm_src;
    }

    auto run_exec = [](const std::vector<std::string>& args) -> int {
        pid_t pid = ::fork();
        if (pid < 0) return -1;
        if (pid == 0) {
            std::vector<std::string> copy = args;
            std::vector<char*> argv;
            for (auto& s : copy) argv.push_back(s.data());
            argv.push_back(nullptr);
            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }
        int status = 0;
        if (::waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)) return -1;
        return WEXITSTATUS(status);
    };

    const int link_rc = run_exec({"cc", asm_path.string(), "-o", bin_path.string()});
    EXPECT_EQ(link_rc, 0);
    const int rc = (link_rc == 0) ? run_exec({bin_path.string()}) : -1;

    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    return rc;
}

TEST(Part3Optimizer, ConstantFoldBranchPruneAndDCE) {
    const char* src = R"(
        fn main() -> i64 {
            let a: i64 = 6;
            let b: i64 = 7;
            let unused: i64 = 100 + 200;
            if (a * b == 42) {
                return a * b;
            } else {
                return 999;
            }
        }
    )";
    x64c::IRProgram ir = build_ir(src);
    x64c::Optimizer opt;
    const x64c::OptStats stats = opt.optimize(ir);

    EXPECT_GT(stats.constants_folded, 0u);
    EXPECT_EQ(stats.branches_simplified, 1u);
    EXPECT_EQ(stats.dead_blocks_removed, 1u);
    EXPECT_GT(stats.dead_insts_removed, 0u);

    // Dead else block is gone; entry jumps straight to return block (or stays small).
    x64c::JitCompiler jit;
    auto mod = jit.compile(ir);
    ASSERT_TRUE(mod.has_value());
    EXPECT_EQ(mod->run_main(), 42);
}

TEST(Part3Optimizer, CopyPropRespectsOverwrite) {
    const char* src = R"(
        fn main() -> i64 {
            let a: i64 = 42;
            let b: i64 = a;
            a = 99;
            return b;
        }
    )";
    EXPECT_EQ(jit_run(src, false), 42);
    EXPECT_EQ(jit_run(src, true), 42);
}

TEST(Part3RegAlloc, TwelveLiveVariablesTriggerSpillsSafely) {
    const char* src = R"(
        fn bump(x: i64) -> i64 { return x + 1; }
        fn main() -> i64 {
            let v1: i64 = 1;
            let v2: i64 = 2;
            let v3: i64 = 3;
            let v4: i64 = 4;
            let v5: i64 = 5;
            let v6: i64 = 6;
            let v7: i64 = 7;
            let v8: i64 = 8;
            let v9: i64 = 9;
            let v10: i64 = 10;
            let v11: i64 = 11;
            let v12: i64 = bump(11);
            return v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 + v9 + v10 + v11 + v12;
        }
    )";
    x64c::IRProgram ir = build_ir(src);
    x64c::LinearScanAllocator alloc;
    const x64c::RegAllocation ra = alloc.allocate(ir.functions.back());
    EXPECT_GT(ra.spill_bytes, 0u);
    EXPECT_GT(ra.used_callee_saved.size(), 0u);

    EXPECT_EQ(jit_run(src, false), 78);
    EXPECT_EQ(jit_run(src, true), 78);
    EXPECT_EQ(aot_run_exit(src, false), 78);
    EXPECT_EQ(aot_run_exit(src, true), 78);
}

TEST(Part3Jit, LoopsRecursionSignedDivAndEightArgs) {
    const char* src = R"(
        fn fib(n: i64) -> i64 {
            if (n < 2) { return n; }
            return fib(n - 1) + fib(n - 2);
        }
        fn sum_to(n: i64) -> i64 {
            let i: i64 = 1;
            let s: i64 = 0;
            while (i <= n) {
                s = s + i;
                i = i + 1;
            }
            return s;
        }
        fn weighted8(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64, h: i64) -> i64 {
            return a + b + c + d + e + f + g * 2 + h * 3;
        }
        fn main() -> i64 {
            let neg: i64 = (-17 / 5) + (17 % 5); // -3 + 2 = -1
            return fib(12) + sum_to(100) + weighted8(1, 2, 3, 4, 5, 6, 7, 10) + neg;
        }
    )";
    // 144 + 5050 + 65 - 1 = 5258 (full 64-bit return, not truncated to 8 bits!)
    EXPECT_EQ(jit_run(src, false), 5258);
    EXPECT_EQ(jit_run(src, true), 5258);
}

TEST(Part3Jit, ExternPrintfInsideMmapJit) {
    const char* src = R"(
        extern fn printf(fmt: str, ...) -> i64;
        fn fib(n: i64) -> i64 {
            if (n < 2) { return n; }
            return fib(n - 1) + fib(n - 2);
        }
        fn main() -> i64 {
            printf("jit=%ld\n", fib(12));
            return 0;
        }
    )";
    x64c::IRProgram ir = build_ir(src);
    x64c::Optimizer opt;
    (void)opt.optimize(ir);

    x64c::JitCompiler jit;
    auto mod = jit.compile(ir);
    ASSERT_TRUE(mod.has_value()) << (mod ? "" : mod.error().message);

    testing::internal::CaptureStdout();
    const int64_t rc = mod->run_main();
    std::fflush(nullptr);
    const std::string out = testing::internal::GetCapturedStdout();

    EXPECT_EQ(rc, 0);
    EXPECT_EQ(out, "jit=144\n");
}

} // namespace