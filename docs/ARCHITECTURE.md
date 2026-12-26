# DearMath — architecture notes (for humans and AI implementers)

Small C++20 desktop calculator + graph plotter. Everything below is verifiable
by running the commands shown.

## Module map (dependency direction only ever points one way)

```
expression.cpp/.h   tokenizer, parser, AST, scalar + complex evaluation,
                    symbolic differentiation. UI-free. THE core.
guided.cpp/.h       UI-free guided-form validation and expression building
                    for the human Sum/Series/Integral/Solve/Differentiate/ODE/Graph forms;
                    shared by GUI + CLI.
matrix.cpp/.h       dense Matrix + its own small evaluator over named
                    matrices (matEval). Depends only on std. Console layer
                    routes vector/matrix literals here; the scalar engine
                    never sees them.
calculus.cpp/.h     calc::summation / findRoot / integrate / derivative /
                    solveOde / solveOde2. Takes std::function callbacks;
                    compiled Expressions adapt at the call site.
vars.h              VarStore: typed name -> scalar|matrix, provenance
                    (user vs auto), version counter (graph watches it).
console.cpp/.h      GUI console widget: assignments, :commands. Wires
                    VarStore + matrix + calc together.
guided_window.cpp/.h task-based ImGui forms with a two-column block palette
                    (Sum, Series, Integral, Solve, Differentiate, ODE, Graph and
                    Block calculator), delegating to the shared engine, Console and Graph.
graph.cpp/.h        plot window; re-compiles when VarStore.version changes.
variables.cpp/.h    Variables window (scalar popup edit / matrix cell grid).
cli/main_cli.cpp    same engine without ImGui/GLFW; --json for machines.
daemon/main_daemon.cpp  localhost variable store (std + sockets only, no
                    engine deps): line protocol SET/GET/DEL/KEYS/LOG/WATCH/
                    QUIT, WATCH pushes "CHANGED n v", append-only log file
                    replayed at start, thread-per-connection.
daemon/client.h/.cpp  synchronous line-protocol CLIENT (dmd::Client),
                    shared by CLI (--daemon <port>: daemon is the store,
                    local mirror via daemonPull) and the GUI console
                    (:daemon <port>: assignments/forget mirror to it).
src/plotpng.h/.cpp  dependency-free software plotter: samples f(x), draws
                    axes/grid/curve with asymptote pen-lift into RGB8, and
                    writes a real PNG (stored-deflate, hand CRC32/Adler32).
                    CLI --plot uses it headless; GUI export reuses it.
```

## Targets

- `DearMath`     GUI app      (src/**, links imgui_glfw + glfw)
- `DearMathCLI`  console app  (cli/main_cli.cpp + expression.cpp only)
- `test_expression` full unit suite; `ctest` also runs `cli_smoke`
  (`DearMathCLI 2+3*4`).

## Build & test (any OS)

```
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
ctest --test-dir build --build-config Release
```

CI (.github/workflows/main.yaml) runs exactly this on windows / ubuntu /
macOS; test failures there block the merge, so: change code -> run ctest
locally -> green -> commit.

## How to add things (the three common cases)

1. New math function f(x): one `else if (name == "f")` branch in
   `applyUnary` (expression.cpp) + entry in the function list in the help
   text + one assertion in tests/test_expression.cpp.
   If it is differentiable, add its rule to `diffNode` (chain rule helper
   `mulOf(dfdu, du)`); symbolic tests re-parse the printed derivative and
   evaluate it numerically, so an added rule is testable in one line.
2. New console command `:foo`: add a block in `handleCommand` (console.cpp);
   analysis-style commands reuse `splitTrailingNumbers` + compiled
   Expression -> std::function adapter pattern already used by :solve/:ode.
   Update `:help` and the README command list.
3. New variable behavior: extend VarStore (vars.h) — it is the single source
   of truth shared by console, Variables window and graph recompile; do not
   keep parallel stores.

## Invariants an implementer must not break

- The scalar engine (expression.cpp) never handles matrices; matrices live
  in the matrix.cpp layer and reach the console through VarStore(Kind).
- `x`/`y`/`v` are gated: `y`/`v` only parse in analysis contexts
  (compile allowX/allowV flags); plain expressions must keep erroring on
  them with the existing messages.
- `compile-time` 0.0/0.0 is a hard error on MSVC (C2124): use
  `std::numeric_limits<double>::quiet_NaN()`.
- Number formatting: `math::formatNumber` / `math::formatComplex` everywhere
  (console, graph labels, CLI) — never hand-roll %.10g again.
- Guided numeric fields must consume the complete token; never use `atof`-style
  fallback that silently turns malformed input into zero. The same rule applies
  to CLI numeric options, including analysis, BDF, limit/limit-steps, Taylor,
  series, range, sampling, TeX sizing, daemon and log-get settings.
- Every engine feature lands with a unit test first (tests are the spec).
- CLI --json output must stay valid JSON per line in ALL paths, errors
  included (an agent parses it; see `emitJson`).

## Interface surfaces (human / machine)

- Human: GUI (ImGui docking, tiled layout) with a two-column Guided block palette
  for Sum, Series, Integral, Solve, Differentiate, ODE, Graph and Block calculator.
  Numeric fields use full-token validation; finite forms reject malformed or
  non-finite values, while integral bounds also accept `inf`/`-inf`. The interactive
  CLI REPL and advanced console remain available.
- Machine: `DearMathCLI --json "expr"` (one-shot) and `--json -`
  (stdin batch, one JSON object per line; nonzero exit on any error). Guided
  forms are available as `--json --calc <left> <op> <right>` and
  `--json --sum <term> <first> <last>`; series forms map to `--json --series
  <f(n)>`; ODE forms map to `--json --ode <x0> <y0> <x1> <f(x,y)>`; graph forms
  map to `--plot` / `--range`.
- Planned machine surface: localhost variable-store daemon with the
  line protocol in ROADMAP.md — keep that protocol line-based and
  stateless-per-command for the same reason.
- Agent operations: see [AI operations guide](AI_OPERATIONS.md) for build/test
  commands, JSON contracts, daemon workflows, safety rules and GUI smoke tests.
