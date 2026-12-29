# NJU Compilers Lab — C-- Compiler

A C-- compiler front-end and intermediate representation (IR) generator implemented in C, Flex, and Bison for the Nanjing University Compilers course (Labs 1–3).

## Implemented Stages

- **Lab 1 — Lexical & Syntax Analysis** (`lexical.l`, `syntax.y`, `tree.c`/`tree.h`):
  - Full C-- lexer and LALR(1) grammar with syntax-tree construction and error recovery.
  - Supports optional Lab 1 features: octal/hexadecimal integer literals, scientific-notation floating-point literals, and `//` / `/* ... */` comments (including unclosed-comment detection).
- **Lab 2 — Semantic Analysis** (`hash.c`/`hash.h`, `semantic.c`/`semantic.h`):
  - PJW-hashed scoped symbol table with lexical block scoping (`DepthStack`).
  - Checks C-- semantic error types 1–19, including function prototypes/declarations (2.1), nested block scopes (2.2), and memoized structural equivalence for structs (2.3).
  - Pre-registers built-in I/O functions `int read()` and `int write(int)`.
- **Lab 3 — Intermediate Code Generation & Optimization** (`intercode.c`/`intercode.h`):
  - Translates validated ASTs into linear three-address IR compatible with the NJU `irsim` virtual machine.
  - Supports structs and struct parameters (3.1), multi-dimensional arrays and 1D array parameters (3.2), and aggregate array/struct assignment.
  - Includes an iterative peephole and control-flow optimization pass (constant folding, algebraic simplification, branch inversion, jump threading, dead label/temp elimination, and temporary fusion).

> Note: Lab 4 (MIPS32 assembly code generation) is not implemented in this repository.

## Repository Layout

```text
Compiler/
├── Lab/
│   ├── Code/           # Compiler source code (Flex, Bison, C99, Makefile)
│   └── Test/           # Sample C-- programs
├── Test1/              # Lab 1 lexical/syntax test suites
├── Test2/              # Lab 2 semantic analysis test suites
├── Test3/              # Lab 3 IR test suites and NJU irsim bytecode
├── L1.pdf..L3.pdf      # Course lab reports (PDF/DOCX) and assignment specs
└── test.sh             # Helper script to run Lab/Test samples
```

## Build

Requires `gcc`, `flex`, `bison`, and `make`:

```bash
cd Lab/Code
make
```

To build with AddressSanitizer and UndefinedBehaviorSanitizer:

```bash
cd Lab/Code
make clean
make CFLAGS="-std=c99 -Wall -Wextra -g -fsanitize=address,undefined"
```

To remove build artifacts:

```bash
cd Lab/Code
make clean
```

## Usage

```bash
# Lab 3 mode: parse, type-check, and emit IR to a file (use "-" for stdout)
./Lab/Code/parser input.cmm output.ir
./Lab/Code/parser input.cmm -

# Lab 2 mode: parse and run semantic analysis only
./Lab/Code/parser input.cmm

# Lab 1 mode: parse and print the syntax tree
./Lab/Code/parser --ast input.cmm
```

Run the bundled sample check:

```bash
cd Lab/Code
make test
```
