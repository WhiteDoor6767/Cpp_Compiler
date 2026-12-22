#include "x64c/arena.hpp"
#include "x64c/codegen_x64.hpp"
#include "x64c/ir.hpp"
#include "x64c/jit.hpp"
#include "x64c/opt.hpp"
#include "x64c/parser.hpp"
#include "x64c/sema.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

int assemble_and_link(const std::filesystem::path& asm_path,
                      const std::filesystem::path& out_path) {
    pid_t pid = ::fork();
    if (pid < 0) {
        std::perror("fork");
        return 1;
    }
    if (pid == 0) {
        std::string cc = "cc";
        std::string in_arg = asm_path.string();
        std::string o_flag = "-o";
        std::string out_arg = out_path.string();
        std::vector<char*> argv{cc.data(), in_arg.data(), o_flag.data(), out_arg.data(), nullptr};
        ::execvp(cc.c_str(), argv.data());
        std::perror("execvp(cc)");
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(pid, &status, 0) < 0) {
        std::perror("waitpid");
        return 1;
    }
    if (!WIFEXITED(status)) {
        return 1;
    }
    return WEXITSTATUS(status);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr
            << "usage: x64c <input.src> [-o <output>] [--opt] [--emit-ir] [--emit-asm] [--jit]\n";
        return 2;
    }

    std::filesystem::path input_path;
    std::filesystem::path output_path = "a.out";
    bool run_opt = false;
    bool emit_ir_only = false;
    bool emit_asm_only = false;
    bool run_jit = false;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--opt") {
            run_opt = true;
        } else if (arg == "--emit-ir") {
            emit_ir_only = true;
        } else if (arg == "--emit-asm") {
            emit_asm_only = true;
        } else if (arg == "--jit") {
            run_jit = true;
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "error: -o requires a path\n";
                return 2;
            }
            output_path = argv[++i];
        } else if (input_path.empty()) {
            input_path = arg;
        } else {
            std::cerr << "error: unexpected argument '" << arg << "'\n";
            return 2;
        }
    }

    if (input_path.empty()) {
        std::cerr << "error: missing input file\n";
        return 2;
    }

    std::ifstream in(input_path);
    if (!in) {
        std::cerr << "error: cannot open '" << input_path << "'\n";
        return 1;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    const std::string source = buf.str();

    x64c::Arena arena;
    x64c::Parser parser(source, arena);
    auto prog = parser.parse_program();
    if (!prog) {
        const auto& err = prog.error();
        std::cerr << input_path.string() << ":" << err.line << ":" << err.col
                  << ": parse error: " << err.message << '\n';
        return 1;
    }

    x64c::Sema sema;
    if (auto res = sema.check(*prog); !res) {
        const auto& err = res.error();
        std::cerr << input_path.string() << ":" << err.line << ":" << err.col
                  << ": semantic error: " << err.message << '\n';
        return 1;
    }

    x64c::IRLower lowerer;
    auto ir = lowerer.lower(*prog);
    if (!ir) {
        const auto& err = ir.error();
        std::cerr << input_path.string() << ":" << err.line << ":" << err.col
                  << ": lowering error: " << err.message << '\n';
        return 1;
    }

    if (run_opt) {
        x64c::Optimizer opt;
        (void)opt.optimize(*ir);
    }

    if (emit_ir_only) {
        std::cout << x64c::dump_ir(*ir);
        return 0;
    }

    if (run_jit) {
        x64c::JitCompiler jit;
        auto mod = jit.compile(*ir);
        if (!mod) {
            std::cerr << input_path.string() << ": jit error: " << mod.error().message << '\n';
            return 1;
        }
        return static_cast<int>(mod->run_main() & 0xFF);
    }

    x64c::CodegenX64 codegen;
    auto asm_src = codegen.emit(*ir);
    if (!asm_src) {
        const auto& err = asm_src.error();
        std::cerr << input_path.string() << ":" << err.line << ":" << err.col
                  << ": compile error: " << err.message << '\n';
        return 1;
    }

    if (emit_asm_only) {
        std::cout << *asm_src;
        return 0;
    }

    std::filesystem::path asm_path = output_path;
    asm_path += ".s";
    {
        std::ofstream asm_out(asm_path);
        if (!asm_out) {
            std::cerr << "error: cannot write '" << asm_path << "'\n";
            return 1;
        }
        asm_out << *asm_src;
    }

    const int link_rc = assemble_and_link(asm_path, output_path);
    std::error_code ec;
    std::filesystem::remove(asm_path, ec);
    return link_rc;
}