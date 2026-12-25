# Minor-B Compiler Front End

Minor-B includes a lexer, recursive-descent parser, AST, name resolver, symbol table,
static type checker, and ANSI/HTML syntax highlighter.

## Build and test (Linux / macOS)

```sh
make
make test
make clean
```

## Build and test (Windows PowerShell + MinGW)

```powershell
mingw32-make -f Makefile.win
mingw32-make -f Makefile.win test
mingw32-make -f Makefile.win clean
```

## Command-line modes

```sh
./minorb file.b                 # ANSI-highlighted source (default)
./minorb --html file.b -o out.html
./minorb --tokens file.b        # token stream
./minorb --ast file.b           # AST with inferred expression types
./minorb --check file.b         # lexical, syntax and semantic diagnostics
./minorb --symbols file.b       # scopes, symbols and references
```

The grammar and phase-1 design are documented in `docs/grammar.ebnf`,
`docs/lexical_spec.md`, and `docs/design.md`. Phase-2 type checking is implemented
in `src/type_checker.cpp`; semantic regression cases are under `tests/semantic`.
