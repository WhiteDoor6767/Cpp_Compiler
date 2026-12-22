#include "x64c/arena.hpp"
#include "x64c/codegen_x64.hpp"
#include "x64c/ir.hpp"
#include "x64c/parser.hpp"
#include "x64c/sema.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

struct RunResult {
    int exit_code = -1;
    std::string stdout_text;
};

RunResult run_cmd_capture(const std::vector<std::string>& args) {
    int pipefd[2]{};
    if (::pipe(pipefd) != 0) return {};

    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return {};
    }
    if (pid == 0) {
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::close(pipefd[0]);
        ::close(pipefd[1]);

        std::vector<std::string> copy = args;
        std::vector<char*> argv;
        argv.reserve(copy.size() + 1);
        for (auto& s : copy) argv.push_back(s.data());
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }

    ::close(pipefd[1]);
    std::string out;
    std::array<char, 512> buf{};
    while (true) {
        const ssize_t n = ::read(pipefd[0], buf.data(), buf.size());
        if (n <= 0) break;
        out.append(buf.data(), static_cast<size_t>(n));
    }
    ::close(pipefd[0]);

    int status = 0;
    if (::waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)) {
        return {-1, std::move(out)};
    }
    return {WEXITSTATUS(status), std::move(out)};
}

RunResult compile_and_run(std::string_view src) {
    x64c::Arena arena;
    x64c::Parser parser(src, arena);
    auto prog = parser.parse_program();
    EXPECT_TRUE(prog.has_value()) << (prog ? "" : prog.error().message);
    if (!prog) return {};

    x64c::Sema sema;
    auto sem = sema.check(*prog);
    EXPECT_TRUE(sem.has_value()) << (sem ? "" : sem.error().message);
    if (!sem) return {};

    x64c::IRLower lowerer;
    auto ir = lowerer.lower(*prog);
    EXPECT_TRUE(ir.has_value()) << (ir ? "" : ir.error().message);
    if (!ir) return {};

    x64c::CodegenX64 cg;
    auto asm_src = cg.emit(*ir);
    EXPECT_TRUE(asm_src.has_value()) << (asm_src ? "" : asm_src.error().message);
    if (!asm_src) return {};

    std::string tmpl = (std::filesystem::temp_directory_path() / "x64c_p2_XXXXXX").string();
    char* dir = ::mkdtemp(tmpl.data());
    EXPECT_NE(dir, nullptr);
    if (dir == nullptr) return {};

    const std::filesystem::path tmp_dir(dir);
    const std::filesystem::path asm_path = tmp_dir / "prog.s";
    const std::filesystem::path bin_path = tmp_dir / "prog";
    {
        std::ofstream out(asm_path);
        out << *asm_src;
    }

    const RunResult link_res = run_cmd_capture({"cc", asm_path.string(), "-o", bin_path.string()});
    EXPECT_EQ(link_res.exit_code, 0);
    const RunResult run_res =
        (link_res.exit_code == 0) ? run_cmd_capture({bin_path.string()}) : RunResult{};

    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    return run_res;
}

TEST(Part2ControlFlow, IfElseAndElseIf) {
    const char* src = R"(
        fn classify(x: i64) -> i64 {
            if (x < 0) {
                return 1;
            } else if (x == 0) {
                return 2;
            } else {
                return 3;
            }
        }
        fn main() -> i64 {
            let a: i64 = classify(-5);
            let b: i64 = classify(0);
            let c: i64 = classify(9);
            let bonus: i64 = 0;
            if (c == 3) {
                bonus = 36;
            }
            return a + b + c + bonus;
        }
    )";
    EXPECT_EQ(compile_and_run(src).exit_code, 42);
}

TEST(Part2ControlFlow, WhileLoopAndEarlyReturn) {
    const char* src = R"(
        fn sum_to(n: i64) -> i64 {
            let i: i64 = 1;
            let acc: i64 = 0;
            while (i <= n) {
                acc = acc + i;
                i = i + 1;
            }
            return acc;
        }
        fn first_mult_7(limit: i64) -> i64 {
            let k: i64 = 1;
            while (k <= limit) {
                if (k % 7 == 0 && k > 20) {
                    return k;
                }
                k = k + 1;
            }
            return 0;
        }
        fn main() -> i64 {
            return sum_to(9) + first_mult_7(30);
        }
    )";
    EXPECT_EQ(compile_and_run(src).exit_code, 45 + 21);
}

TEST(Part2FunctionsAndABI, RecursiveFibonacci) {
    const char* src = R"(
        fn main() -> i64 {
            return fib(10);
        }
        fn fib(n: i64) -> i64 {
            if (n < 2) {
                return n;
            }
            return fib(n - 1) + fib(n - 2);
        }
    )";
    EXPECT_EQ(compile_and_run(src).exit_code, 55);
}

TEST(Part2FunctionsAndABI, SevenAndEightArgsStackAlignment) {
    const char* src = R"(
        fn sum7(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64) -> i64 {
            return a + b + c + d + e + f + g * 2;
        }
        fn weighted8(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64, h: i64) -> i64 {
            return a + b + c + d + e + f + g * 2 + h * 3;
        }
        fn main() -> i64 {
            return sum7(1, 2, 3, 4, 5, 6, 7) + weighted8(1, 2, 3, 4, 5, 6, 7, 10);
        }
    )";
    // sum7 = 21 + 14 = 35; weighted8 = 21 + 14 + 30 = 65 -> 100
    EXPECT_EQ(compile_and_run(src).exit_code, 100);
}

TEST(Part2ExternLibc, PrintfAndStringsWork) {
    const char* src = R"(
        extern fn printf(fmt: str, ...) -> i64;
        fn fib(n: i64) -> i64 {
            if (n < 2) { return n; }
            return fib(n - 1) + fib(n - 2);
        }
        fn main() -> i64 {
            let big: i64 = 1000000 * 1000000;
            printf("fib=%ld big=%ld\n", fib(10), big);
            return 0;
        }
    )";
    const RunResult res = compile_and_run(src);
    EXPECT_EQ(res.exit_code, 0);
    EXPECT_EQ(res.stdout_text, "fib=55 big=1000000000000\n");
}

TEST(Part2Diagnostics, RejectsInvalidControlFlowAndCalls) {
    auto rejects = [](std::string_view src) {
        x64c::Arena arena;
        x64c::Parser p(src, arena);
        auto prog = p.parse_program();
        if (!prog) return true;
        x64c::Sema sema;
        return !sema.check(*prog).has_value();
    };

    EXPECT_TRUE(rejects("fn main() -> i64 { if (1) { return 1; } return 0; }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { while (1) { return 1; } return 0; }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { if (true) { return 1; } }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { while (true) { return 1; } }"));
    EXPECT_TRUE(rejects("fn f(x: i64, x: i64) -> i64 { return x; } fn main() -> i64 { return 0; }"));
    EXPECT_TRUE(rejects("fn f(x: i64) -> i64 { return x; } fn main() -> i64 { return f(1, 2); }"));
    EXPECT_TRUE(rejects("fn f(x: i64) -> i64 { return x; } fn main() -> i64 { return f(true); }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { let ok: bool = \"a\" == \"b\"; return 0; }"));
}

} // namespace