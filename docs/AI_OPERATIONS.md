# AI operations guide

DearMath is designed for both people and AI agents. The math engine is shared by
the GUI, the CLI, tests and the localhost daemon; agents should use those existing
paths instead of creating a parallel implementation.

## Non-negotiable rules

- Project code, comments, UI strings, documentation and commit messages are in
  English.
- Never auto-push. Commit locally often; push only when the user explicitly asks.
- Do not type passwords, tokens or other credentials into chat or source files.
- GUI automation for this project uses the daemon/console API, not desktop clicks.
- Never leave `DearMath.exe` running after a smoke test. Stop it and verify that
  the process is gone.
- Preserve the machine-readable contract: one JSON object per line, including
  errors; NaN and infinity are represented as `null` in numeric JSON fields.
- Validate JSON by parsing the real CLI output with a JSON parser, not only by
  inspecting a happy-path string.

## Repository map

- `src/expression.cpp/.h`: tokenizer, parser, AST, evaluation and symbolic math.
- `src/guided.cpp/.h`: UI-free validation/expression building for guided forms.
- `src/guided_window.cpp/.h`: ImGui forms with a two-column block palette for
  Sum, Series, Integral, Solve, Differentiate, ODE, Graph and Block calculator;
  the simple Calculator block remains secondary. They delegate to the existing
  engine, Console and Graph rather than duplicating math logic.
- `src/matrix.cpp/.h`: vectors, matrices and the matrix expression layer.
- `src/calculus.cpp/.h`: finite sums, roots, integration, derivatives and ODE solvers.
- `src/series.cpp/.h`: infinite-series convergence analysis; accepts either `n`
  or `x` as the integer index and preserves function identifiers such as `ln`.
- `src/vars.h`: shared typed variable store.
- `src/console.cpp/.h`: GUI console and the common `Console::executeLine` path.
- `src/graph.cpp/.h`: graph window and plot state.
- `cli/main_cli.cpp`: headless CLI and `--json` output.
- `daemon/main_daemon.cpp`: localhost variable-store daemon.
- `daemon/client.h/.cpp`: synchronous daemon client used by CLI and GUI.
- `tests/test_expression.cpp`: headless unit tests.
- `docs/ARCHITECTURE.md`: module map, invariants and extension recipes.

Read `docs/ARCHITECTURE.md` before extending the engine. Keep it updated when
modules, interfaces or invariants change.

## Build and test

From the repository root with the MSYS2 ucrt64 toolchain:

```sh
export PATH=/c/msys64/ucrt64/bin:$PATH
cmake -B build -DCMAKE_BUILD_TYPE=Release -G Ninja
ninja -C build
cd build && ctest --build-config Release
./test_expression.exe
```

The test executable is at the build root and needs the `.exe` suffix on Windows.
For the local MSVC gate, configure `build-msvc` with Visual Studio 2022 and run
the Release tests from `build-msvc/Release/` as well. Rebuild every GUI target
after changing console commands; a stale `DearMath.exe` can make a correctly
wired command appear unknown.

## Headless operations

Evaluate one expression:

```sh
DearMathCLI "2+3*4"
DearMathCLI --json "(3+4*i)*(1-i)"
DearMathCLI --json --calc "1+2" mul "3*4"
DearMathCLI --json --sum "x^2" 1 4
```

The guided calculator operation accepts `add`, `sub`, `mul` and `div` (or the
corresponding `+`, `-`, `*` and `/` symbols). It returns the usual scalar JSON
value or a structured error.

The guided finite-sum operation uses `x` as the summation index and inclusive
integer bounds. It returns `kind:"sum"`; invalid bounds, evaluation failures and
excessive ranges return structured errors. The same operation is available in
the GUI console as `:sum <term> <first> <last>`.

The Solve and Differentiate guided forms reuse the existing analysis surfaces:
`--solve <a> <b> <expr>`, `--deriv <x0> <expr>`, `:solve`, and `:diff` (with an
optional point for numeric differentiation).

The Series guided form uses `--json --series <f(n)>` or `:series <f(n)>`;
both `n` and `x` are accepted as the integer index.

The ODE guided form uses `:ode45 <f(x,y)> <x0> <y0> <x1>` in the console and
`--json --ode <x0> <y0> <x1> <f(x,y)>` headlessly; both use adaptive RK45 and
plot the solution trajectory in the GUI.

Guided numeric fields require complete numeric tokens. Finite forms reject
malformed values, NaN and infinity; integral bounds additionally accept `inf`
and `-inf` and route those cases to the improper-integral solver.

The CLI applies the same full-token rule to numeric option arguments, including
Solve, Differentiate, ODE, BDF, limit, limit-steps, Taylor, Taylor-error,
power-series, Taylor-series, range, sampling, TeX sizing, daemon and log-get
options. Taylor orders and numeric counts/ports use complete integer tokens.
Malformed values in these options produce a nonzero exit and a structured JSON
error with the operation-specific `kind` before any solver runs.

Read a batch from stdin or use the interactive/script REPL for assignments and
stateful commands:

```sh
printf 'a = 2\na*3\n' | DearMathCLI -
```

Other useful headless operations include:

```sh
DearMathCLI --json --plot curve.png "sin(x)" --range -7 7
DearMathCLI --json --tex formula.png '\\frac{a}{b}'
DearMathCLI --json --texexpr formula.png "(a+b)/(a-b)"
DearMathCLI --json --solve 0 3 "x^2-2"
DearMathCLI --json --int 0 1 "x^2"
DearMathCLI --json --deriv 2 "x^3"
DearMathCLI --json --series "1/n^2"
DearMathCLI --json --ode 0 1 1 "-y"
DearMathCLI --schema
```

One-shot CLI mode evaluates an expression; it does not execute console `:`
commands. Use script mode or the daemon when assignments and shared state are
needed.

### JSON contract

A successful scalar result has this shape:

```json
{"ok":true,"input":"2+3*4","kind":"value","value":"14","real":14,"imag":0}
```

An error is still one valid JSON object:

```json
{"ok":false,"input":"x^2 = bad","kind":"var","error":"..."}
```

File-producing modes use `kind:"file"`; analysis modes use their specific
`kind` (for example `root`, `integral`, `sum`, `series`, `derivative`, `ode` or
`points`). Always check `ok`, the `kind`, and the error field before consuming a
result.

## Daemon and GUI operations

Start `DearMathDaemon` on a localhost port (default `48780`). The protocol is
line-based over TCP:

```text
PING
SET name value
GET name
DEL name
KEYS
LOG name
WATCH name
UNWATCH name
EXEC line
EXECPOLL
LOGPOST text
LOGGET n
QUIT
SHUTDOWN
```

A standalone daemon queues `EXEC` lines. To drive a running GUI, start it with
`DEARMATH_DAEMON=<port>` so it connects to the daemon, then use the CLI client:

```sh
DearMathCLI --daemon <port> --exec ":plot sin(x)" --logget 10
```

Use one combined `--exec ... --logget ...` call when read-back is required; the
GUI drains commands on its polling cycle. `EXEC` uses the same
`Console::executeLine` path as typed input, including assignments, plots,
LaTeX and analysis commands. `LOGGET` returns the recent console log for
verification.

## Adding or changing a human interface

1. Reuse the existing engine and, where appropriate, `Console::executeLine`.
   Do not duplicate parsing, evaluation or solver logic in a window.
2. Give the new human operation an equivalent machine-readable CLI/JSON surface
   when it introduces a new operation. Existing `--plot`, `--tex`, `--solve`,
   `--int` and `--deriv` modes already cover their corresponding operations.
3. Add headless tests first for the new behavior and error cases.
4. Keep variables in `VarStore`; do not create a second variable store for a
   window.
5. Update `docs/ARCHITECTURE.md`, `README.md` and `ROADMAP.md` as appropriate.
6. Run the headless tests, build all affected targets, perform a passive GUI
   smoke test through the daemon where possible, stop the GUI and verify it is
   gone, then commit locally.

## Definition of done

An agent change is complete only when the relevant tests pass, JSON output has
been parsed successfully, affected GUI targets have been rebuilt, any smoke-test
process has been stopped and verified, and the local commit contains the actual
code, tests and documentation described in the commit message.
