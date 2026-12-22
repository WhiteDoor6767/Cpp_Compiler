# x64c

A statically typed imperative compiler and native `x86-64` backend written from scratch in C++23 for Linux (`System V AMD64 ABI`). Compiles source to **AOT ELF binaries** (Intel `.s` linked via `cc`) or executes directly in-process via a **`W^X` `mmap` JIT**.

## Pipeline

```text
source ─▶ zero-copy Lexer ─▶ Pratt Parser (Arena AST) ─▶ 2-pass Sema
       ─▶ Basic-block TAC IR ─▶ [--opt] Fixpoint Opt ─▶ Liveness + Linear Scan
       ├─▶ Codegen (.s, PIE, SysV ABI) ─▶ fork/execvp("cc") ─▶ ELF
       └─▶ [--jit] raw x86-64 CodeBuffer ─▶ mmap(RW)->mprotect(RX) + dlsym
```

## Implementation Notes

- **Frontend** ([`arena.hpp`](include/x64c/arena.hpp), [`lexer.cpp`](src/lexer.cpp), [`parser.cpp`](src/parser.cpp), [`sema.cpp`](src/sema.cpp)): `std::string_view` zero-copy tokens (`std::from_chars`), 64 KiB bump `Arena` requiring `std::is_trivially_destructible_v<T>`, `LL(2)` + Pratt parser (`std::expected`), and `all_paths_return` CFG checks across `i64`, `bool`, and `str`.
- **Optimizer (`--opt`)** ([`opt.cpp`](src/opt.cpp)): Fixpoint loop over local constant/algebraic folding, overwrite-safe copy propagation, unreachable-block pruning, and DCE.
- **Register Allocator** ([`regalloc.cpp`](src/regalloc.cpp)): Iterative bitset backward liveness, `[start, end]` interval coalescing, caller- (`r10`, `r11`) vs. callee-saved (`rbx`, `r12`–`r15`) split across `crosses_call`, and furthest-next-use stack spilling.
- **Codegen & JIT** ([`codegen_x64.cpp`](src/codegen_x64.cpp), [`jit.cpp`](src/jit.cpp)): Full System V ABI (6 register args, 16-byte stack-aligned args 7+, variadic `eax` zeroing, `[rip + ...]` PIE `.rodata`); raw `REX`/`ModR/M`/`rel32` encoder with `dlsym` C calls through `r11`.

## Quick Start

```c
// examples/fib.src
extern fn printf(fmt: str, ...) -> i64;
fn fib(n: i64) -> i64 {
    if (n < 2) { return n; }
    return fib(n - 1) + fib(n - 2);
}
fn main() -> i64 {
    printf("fib(10) = %ld\n", fib(10));
    return 0;
}
```

```sh
./build-rel/x64c examples/fib.src --opt --jit       # prints: fib(10) = 55
./build-rel/x64c examples/fib.src --opt -o fib && ./fib
./build-rel/x64c examples/fib.src --opt --emit-asm  # or --emit-ir
```

## Build & Test

Requires Linux `x86_64`, CMake `>= 3.25`, Ninja, C++23 (`g++` or `clang++`), GoogleTest, and `cc` (`-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror`).

```sh
# Release (GCC -O3 -march=native)
cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build-rel && ctest --test-dir build-rel --output-on-failure

# Debug (Clang ASan + UBSan)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=clang++
cmake --build build && ctest --test-dir build --output-on-failure
```

17 GoogleTest cases ([`part1_test.cpp`](tests/part1_test.cpp), [`part2_test.cpp`](tests/part2_test.cpp), [`part3_test.cpp`](tests/part3_test.cpp)) covering arena alignment, Pratt precedence, short-circuit `SIGFPE` avoidance, 7/8-arg System V ABI alignment, `printf` C interop, optimizer overwrite safety, 12-variable spills, and `mmap` JIT execution.

## Scope & Limits

`x86-64` Linux (System V ABI) only; types limited to `i64`, `bool`, and `str` literals (no floats, arrays, pointers, or structs yet); local non-SSA constant folding/copy propagation.
