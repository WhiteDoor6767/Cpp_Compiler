#include "x64c/arena.hpp"
#include "x64c/codegen_x64.hpp"
#include "x64c/ir.hpp"
#include "x64c/lexer.hpp"
#include "x64c/parser.hpp"
#include "x64c/sema.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

int run_cmd(const std::vector<std::string>& args) {
    pid_t pid = ::fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        std::vector<std::string> copy = args;
        std::vector<char*> argv;
        argv.reserve(copy.size() + 1);
        for (auto& s : copy) argv.push_back(s.data());
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(pid, &status, 0) < 0) return -1;
    if (!WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

int compile_and_run(std::string_view src) {
    x64c::Arena arena;
    x64c::Parser parser(src, arena);
    auto prog = parser.parse_program();
    EXPECT_TRUE(prog.has_value()) << (prog ? "" : prog.error().message);
    if (!prog) return -1;

    x64c::Sema sema;
    auto sem = sema.check(*prog);
    EXPECT_TRUE(sem.has_value()) << (sem ? "" : sem.error().message);
    if (!sem) return -1;

    x64c::IRLower lowerer;
    auto ir = lowerer.lower(*prog);
    EXPECT_TRUE(ir.has_value()) << (ir ? "" : ir.error().message);
    if (!ir) return -1;

    x64c::CodegenX64 cg;
    auto asm_src = cg.emit(*ir);
    EXPECT_TRUE(asm_src.has_value()) << (asm_src ? "" : asm_src.error().message);
    if (!asm_src) return -1;

    std::string tmpl = (std::filesystem::temp_directory_path() / "x64c_test_XXXXXX").string();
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

    const int link_rc = run_cmd({"cc", asm_path.string(), "-o", bin_path.string()});
    EXPECT_EQ(link_rc, 0);
    const int exit_code = (link_rc == 0) ? run_cmd({bin_path.string()}) : -1;

    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    return exit_code;
}

TEST(ArenaTest, MultiBlockAndAlignment) {
    x64c::Arena arena(256);
    struct alignas(32) Aligned {
        uint64_t vals[4];
    };
    for (int i = 0; i < 32; ++i) {
        auto* p = arena.alloc<Aligned>(Aligned{{1, 2, 3, 4}});
        EXPECT_EQ(reinterpret_cast<uintptr_t>(p) % 32, 0u);
    }
    EXPECT_GT(arena.bytes_allocated(), 256u);
}

TEST(LexerTest, MaximalMunchAndInvalidNumbers) {
    x64c::Lexer lex("fn return_1 -> 42 99999999999999999999999 12abc // comment\n;");
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::KwFn);
    const auto id = lex.next();
    EXPECT_EQ(id.kind, x64c::TokenKind::Ident);
    EXPECT_EQ(id.lexeme, "return_1");
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::Arrow);
    const auto num = lex.next();
    EXPECT_EQ(num.kind, x64c::TokenKind::IntLit);
    EXPECT_EQ(num.int_value, int64_t{42});
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::Invalid);
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::Invalid);
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::Semi);
    EXPECT_EQ(lex.next().kind, x64c::TokenKind::Eof);
}

TEST(EndToEndTest, ArithmeticAndPrecedence) {
    EXPECT_EQ(compile_and_run("fn main() -> i64 { return 2 + 5 * 8; }"), 42);
    EXPECT_EQ(compile_and_run("fn main() -> i64 { return (10 - 3 - 2) * -(-3); }"), 15);
    EXPECT_EQ(compile_and_run("fn main() -> i64 { return (-17 / 5) + (17 % 5) + 10; }"), 9);
}

TEST(EndToEndTest, LocalsShadowingAndComparisons) {
    const char* src = R"(
        fn main() -> i64 {
            let x: i64 = 10;
            {
                let x: i64 = x + 5;
                x = x + 1;
            }
            let ok: bool = !(x < 10) && (x == 10 || false);
            x = x + 32;
            return x;
        }
    )";
    EXPECT_EQ(compile_and_run(src), 42);
}

TEST(EndToEndTest, ShortCircuitPreventsDivideByZero) {
    const char* src = R"(
        fn main() -> i64 {
            let d: i64 = 0;
            let safe: bool = (d != 0) && ((100 / d) > 1);
            let safe2: bool = (d == 0) || ((100 / d) > 1);
            let ok: bool = !safe && safe2;
            return 42;
        }
    )";
    EXPECT_EQ(compile_and_run(src), 42);
}

TEST(DiagnosticsTest, RejectsSemanticErrors) {
    auto rejects = [](std::string_view src) {
        x64c::Arena arena;
        x64c::Parser p(src, arena);
        auto prog = p.parse_program();
        if (!prog) return true;
        x64c::Sema sema;
        return !sema.check(*prog).has_value();
    };

    EXPECT_TRUE(rejects("fn main() -> i64 { return 1 + true; }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { return missing_var; }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { let x: i64 = 1; let x: i64 = 2; return x; }"));
    EXPECT_TRUE(rejects("fn main() -> i64 { let x: i64 = 1; }"));
    EXPECT_TRUE(rejects("fn helper() -> i64 { return 1; }"));
}

} // namespace