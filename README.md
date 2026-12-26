# DearMath
[![Build Status](https://github.com/Raven-s-Soul/DearMath/actions/workflows/main.yaml/badge.svg)](https://github.com/Raven-s-Soul/DearMath/actions?workflow=Build)

A desktop graphing calculator built with [Dear ImGui](https://github.com/ocornut/imgui), [GLFW](https://www.glfw.org) and [OpenGL](https://en.wikipedia.org/wiki/OpenGL). Planned features are tracked in [ROADMAP.md](ROADMAP.md).

### Features:
•  **Guided workspace** — task-based Sum, Series, Integral, Solve, Differentiate
    and ODE forms with labeled fields, automatic expression previews and no LaTeX
    requirement, plus the Graph form. A two-column block palette keeps every
    operation visible without truncated tabs; the selected form shows its result
    and steps. Numeric fields require complete finite numbers, while integral
    bounds also accept `inf`/`-inf`. Calculator remains available as an advanced
    block. The Guided window is the default left pane; Console, CLI and Variables
    remain available as advanced tools.
•  **Console window** — type an expression to evaluate it, or use commands:
    - `:plot x^2-3` — set the function graphed in the Graph window (`x` is the variable)
    - `:sum x^2 1 4` — finite sum with inclusive integer bounds
    - `:series 1/n^2` — convergence analysis of a series whose general term uses `n`
    - `:int x^2 0 1` — definite integral with labeled bounds in the Guided form
    - `:solve x^2-2 1 3` — root search in a labeled interval
    - `:diff x^3 2` — numeric derivative; `:diff x^3` for symbolic d/dx
    - `:ode45 -y 0 1 1` — adaptive RK45 solution of y' = -y, plotted in Graph
    - `:hold on` + `:plot cos(x)` — stack extra curves (own colour + legend) instead of replacing;
      `:hold off` restores replace behaviour, Graph menu clears the stack
    - `:range -5 5 -10 10` — set the graph view (xMin xMax yMin yMax)
    - `:help` / `:clear` — help text / clear the log
    - Up/Down arrows browse command history
    - Supports operators `+ - * / % ^`, parentheses, implicit multiplication (`2pi`, `2(3+4)`),
      scientific notation (`1.5e3`), constants (`pi`, `e`, `tau`, `phi`) and functions
      (`sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`..., `exp`, `ln`, `log`, `log2`,
      `sqrt`, `cbrt`, `abs`, `floor`, `ceil`, `round`, `sign`, `sec`, `csc`, `cot`, `pow`, `min`, `max`,
      `re`, `im`, `conj`, `arg`)

•  **Graph window** — plots y=f(x) with auto-scaled grid and axes, wheel zoom, drag pan,
    automatic Y fit (toggleable) and discontinuity detection for asymptotes

•  **Logger window** — colored output log, copy-to-clipboard and save-to-file

•  **Sane default layout** — first run tiles Guided on the left, Graph on
    the right, and Logs + Console in the middle. Variables is available as a tab
    or from the Windows menu. Everything is dockable/undockable; delete
    `imgui.ini` (or remove `dearmath.layout` to rebuild the default) to restore it.

•  **Multi-Viewports** ([ImGui docking/multi-viewport](https://github.com/ocornut/imgui/wiki/Multi-Viewports)) — windows can be undocked to their own OS windows

•  **Event-driven render loop** — sleeps when idle (no CPU burn), refreshes on any event, including clicks in detached viewport windows

•  **Variables window** — tracks every variable in one place: your assignments (`a = 1+2`, `v = [1,2,3]`, `m = [1,2;3,4]` (also `[[1,2],[3,4]]`)) and auto-generated ones (`ans`, tagged `(auto)`); click a row to edit scalars by expression or matrices with a cell grid, and every change is echoed to the Logs window

•  **Vectors, matrices, complex numbers** — matrix literals and mixed math in the console **and the CLI** (`v = [1,2,3]`, `m = [1,2;3,4]` (also `[[1,2],[3,4]]`), `2*v`, `m*m`, `det(m)`), plus `norm`, `cross`, `inv`, `eye`, `solve(m, b)` for linear systems, `rref(m)` / `rank(m)`, `element(r, c, m)`, `trace(m)` (and `tr(m)` = transpose), and statistics over all elements (`sum`, `mean`, `std`, `var`, `median`, `min`, `max`, `len`); complex numbers with `i` (`(3+4i)*(1-i)`, `sqrt(-4) = 2i`, `exp(i*pi) = -1`, `abs(3+4i) = 5`) in both console and CLI

•  **Linear algebra, by hand** — GUI `:eig [2,1;1,2]` (characteristic polynomial, rational-root + Ruffini, quadratic formula, eigenvectors from `rref(A-λI)`, diagonalizable/defective), `:gs [1,1;1,0]` (Gram-Schmidt with projection coefficients), `:rc [1,2,3;2,4,7]` (Rouché-Capelli: ranks, unique/infinite/no solution); CLI `--eig`/`--gs`/`--rc` (JSON `kind:"eig"`/`"gs"`/`"rc"`).
•  **Limits & Taylor (Peano) expansions** — GUI `:limit sin(x)/x 0` (two-sided probe with one-sided honesty and ±∞ handling), `:taylor sin(x) 0 5` (derivative table + `c_k = f^(k)(x0)/k!` + little-o remainder); CLI `--limit <a|inf> <expr>` / `--taylor <x0> <n> <expr>` (JSON `kind:"limit"`/`"taylor"`).
•  **Number theory & combinatorics, traced like homework** — GUI `:gcd 1071 462`, `:bezout`, `:modinv 7 26`, `:cong 6 8 14`, `:crt 2 3 3 5 2 7` (Chinese Remainder), `:prime 360`, `:fact 10`, `:choose 10 3`, `:pascal 6`, `:binom 4` (Newton expansion); CLI `--nt <op> <integers>` (JSON `kind:"nt"`). Every line shows the hand method (Euclid chain, Bézout back-substitution, discriminant-style steps) with a LaTeX render.
•  **Series convergence tests** — Guided **Series** tab and GUI `:series 1/n^2`, CLI `--series <f(n)>`: term test, ratio, root, Leibniz (conditional flagged), p-series comparison with a p-fit from the sampled terms, plus a partial-sum/tail estimate of the sum (e.g. `1/n^2 -> p = 2 > 1, sum ~= 1.6449`). Both `n` and `x` are accepted as the index.
•  **Vector geometry (module 8)** — GUI `:cross [1,2,3] [4,5,6]`, `:proj`, `:angle`, `:dep`; CLI `--cross/--proj/--angle <u> <v>`, `--dep <rows=vectors>`: component formula + perpendicularity check + parallelogram area, projection coefficient + distance to the line, angle via cos-theta in degrees, rank-based dependence with a relation when dependent.
•  **Power series, radius included** — GUI `:powseries 1/(x*2^x) [x0]`, CLI `--powseries <x0> <c_n>`: coefficient table, ratio test on |c_n| (with factorial-like decay detection: the ratio itself shrinks → R = ∞), fallback root test, then honest endpoint verdicts by running the full series test battery at x0±R (Σ xⁿ/(n·2ⁿ) → `R = 2, at x = 2: diverges (harmonic-type), at x = -2: converges (Leibniz)`).
•  **Taylor series of f** — GUI `:taylorseries ln(x) 1`, CLI `--taylorseries <x0> <expr>`: builds the c_k = f^(k)(x0)/k! chain, prints the series, then the radius (nearest-singularity scan with bisection, e.g. ln at 1 -> R = 1) with endpoint convergence verdicts.
•  **Lagrange remainder** — GUI `:taylorerr exp(x) 0 2 1`, CLI `--taylorerr <x0> <n> <x> <expr>`: samples |f^(n+1)| on the segment between x0 and x for the bound M, then reports `|R_n| <= M|x-x0|^(n+1)/(n+1)!` AND the actual |f(x)-P_n(x)| with a consistency check. New `fact(n)`/`factorial(n)` built-in in the expression parser (integers to 170, overflow -> inf).
•  **Full function study** — GUI `:study x*exp(-x^2)`, CLI `--study <expr>`: the textbook single-function study — domain (poles, boundary points), limits at every break point and at ±∞, vertical/horizontal/oblique asymptotes, extrema via f' sign-change bisection classified by f'', monotone intervals, inflection points and convexity, closing with a one-line summary.
•  **Improper integrals** — GUI `:improper 1 inf 1/x^2`, CLI `--improper <a> <b> <expr>` (a/b may be `inf`): splits the interval where f blows up, attacks each bad end the student way — cutoff sequence (trend of the pieces) + p-behaviour of |f| near the end (log-log regression), analytic tail when p is clear-cut, and an honest ‘oscillates faster than the grid’ cut with a tail bound for cases like ∫₁^∞ sin(x)/x.
•  **Inequalities by sign table** — GUI `:ineq (x^2-1)/(x-2) >= 0`, CLI `--ineq "<lhs> >= <rhs>"`: the textbook method — bring everything to the left, factor when polynomial, find zeros/poles/domain boundaries (exact roots via the Ruffini machinery, else scanned with snapped poles), test-point sign table per interval, then the solution set with correct open/closed endpoints, including single touch-points for `(x-1)^2 <= 0`.
•  **Trigonometric equations** — `:trigeq sin(x) = 0.5` finds the period, the zeros in one period, then writes the solution families `x = pi/6 + 2kpi or x = 5pi/6 + 2kpi, k any integer` (evenly spaced zeros merge into one family; aperiodic input is solved honestly on a window)
•  **Limits by hand method** — `:limsteps (x^2-1)/(x-1) 1`: direct substitution first, then factor + cancel common (x-a) factors for 0/0 rationals, dominant-power rule at +/-infinity (with correct sign), tangent replacement `u ~ u'(a)(x-a)` for sin/tan/ln shapes; anything else falls back to the numeric probe and says so
•  **Trigonometric inequalities** — `:triineq sin(x) > 0.5`: solves one period with the sign table then translates by k·period: `(pi/6, 5pi/6) + 2kpi`; `cos(x) >= 0` merges the two edge pieces into `[-pi/2, pi/2] + 2kpi`; poles stay open, touching zeros give isolated families like `x = pi + 2kpi`
•  **Plot export** — `DearMathCLI --plot curve.png "tan(x)" --range -7 7`
    renders a real PNG (axes, nice grid, pen lifts at asymptotes) with no
    display involved — an AI agent can produce and attach figures headless.
    The same module backs the GUI's graph view export.



•  **LaTeX typesetting** — one typesetting pipeline: the AST prints to real
    LaTeX (`Expression::toLatex`) and MicroTeX renders it headless to PNG:
    `DearMathCLI --tex eq.png "\frac{-b \pm \sqrt{b^2-4ac}}{2a}"` (raw LaTeX),
    `DearMathCLI --texexpr eq.png "(-b+sqrt(b^2-4ac))/(2a)"` (your expression,
    pretty-printed for you), `DearMathCLI --latex "sin(x)/x"` (the LaTeX string,
    also in `--json` as `kind:"latex"` for agents). In the GUI, `:tex <expr>`
    opens a Formula window with the rendered equation — same renderer as CLI, and
    raw LaTeX works there too (`:tex \frac{a}{b}` passes straight to the renderer).

•  **Step-by-step showing** — GUI `:steps 2+3*4` / `:diffsteps x^2*sin(x)` and CLI `--steps` / `--diffsteps`; headless numeric analysis via CLI `--solve a b` / `--ode x0 y0 x1`, `--int a b`, `--deriv x0`, `--solvesteps`, `--factor`, `--bdf x0 y0 x1` (stiff), `--points --range a b` (polyline JSON) (JSON-friendly)
    trace the evaluation one rewrite at a time (`start → multiplication →
    addition`), every state printed as LaTeX with its own [TeX] render button;
    `--json` exposes `kind:"steps"` `[{rule,latex}...]` for agents.

•  **Inline math in the log** — every evaluation result line carries
    `[TeX]` (toggle the typeset formula right under the line) and `[plot]` (plot
    that line's expression in the Graph window).

•  **Analysis commands** — `:solve x^2-2 1 3` (roots), `:solvesteps x^2-5x+6` (step-by-step exact algebra: rational roots, Ruffini, quadratic formula, Cardano; bisection fallback for non-polynomials), `:factor x^4-5x^2+4` (factorization with multiplicity, irreducibles kept), `:bdf -100*(y-cos(x)) 0 0 5` (stiff BDF1/BDF2, A-stable), `:int sin(x) 0 pi` (definite integrals), `:diff x^3 2` (numerical derivative) and `:diff x^3` (symbolic d/dx — simplified, printed and plotted), `:ode -y 0 1 1 0.1` (RK4 initial-value problem, curve drawn in orange), `:ode2 -y 0 1 0 1.57 0.01` (second-order y'' = f), `:sys y2 ; -y1 0 1.57 0.01 1 0` (first-order systems)

•  **CLI** (`DearMathCLI`) — same engine, no GUI dependency:
    ```
    DearMathCLI "2+3*4"          # one-shot: prints 14
    DearMathCLI --json --calc "1+2" mul "3*4"  # guided calculator form
    DearMathCLI --json --sum "x^2" 1 4       # finite guided sum
    DearMathCLI -                # script mode: read lines from stdin
    DearMathCLI                  # interactive REPL
    ```
    In REPL/script mode you can assign variables (`rate = 0.07`, then
    `capital * (1 + rate)^2`), list them (`:vars`), drop them (`:forget`),

    user values shadow the constants too (`pi = 3` makes `pi*2` = 6, and

    `:forget pi` restores 3.14159...; only the imaginary unit `i` is reserved).
    TAB autocompletes functions, constants, your variables and :commands.
    and draw ASCII plots (`:plot a*sin(x)`, `:range -10 10`). Nonzero exit
    code on errors, so it composes in scripts/pipelines.
    `--json` gives machine-readable output (one JSON object per line) for
    scripts and AI agents — every line parses cleanly, errors included:
    ```
    DearMathCLI --json "(2+3*i)*(2-3*i)"
    {"ok":true,"input":"(2+3*i)*(2-3*i)","kind":"value","value":"13","real":13,"imag":0}
    echo "x^2 = bad" | DearMathCLI --json -
    {"ok":false,"input":"x^2 = bad","kind":"var","error":"..."}
    ```
    Numeric option arguments are validated as complete tokens. Malformed values
    in analysis, BDF, limit, Taylor, series, range, sampling, TeX sizing, daemon
    and log-get options return a nonzero exit with a structured JSON error
    instead of being coerced to zero.
    `DearMathCLI --schema` prints a machine-readable capability manifest
    (syntax, function lists, JSON schemas, daemon protocol) that an AI
    agent can turn directly into tool definitions.
    The same engine serves the GUI, the CLI and the planned localhost daemon,
    so a human, a shell pipeline and an AI agent can all talk to one math core.
    Agent workflows and safe operation recipes are documented in
    [docs/AI_OPERATIONS.md](docs/AI_OPERATIONS.md).

•  **DearMathDaemon** — localhost-only variable store (shared live state):
    ```
    DearMathDaemon                 # listens on 127.0.0.1:48780
    PING / SET n v / GET n / DEL n / KEYS / LOG n / EXEC line / EXECPOLL
    / LOGPOST x / LOGGET n / WATCH n / QUIT
    ```
    Line protocol over TCP, one command per line; `WATCH n` makes the
    daemon push `CHANGED n v` to subscribers whenever anyone sets/deletes
    the key. Every change is appended to a log file and replayed at start,
    so no app ever loses the store. Same machine, no auth, no remote bind.
    DearMath itself plugs in: `DearMathCLI --daemon 48780 ...` uses the
    daemon as its variable store, and the GUI console takes `:daemon
    <port>` / `:daemon off` / `:daemon shutdown` to mirror assignments live
    and stop the store process from inside the GUI.
    Read the whole shared store in one call:
    `DearMathCLI --daemon <port> --state` (JSON `kind:"state"` — every live key/value).

    And agents can type into the GUI console itself: launch the GUI with
    `DEARMATH_DAEMON=<port>` (auto-connect) and then
    `DearMathCLI --daemon <port> --exec ":plot sin(x)/x"` runs that line in
    the human's console (echoed as `agent> ...`), while
    `--exec <line> --logget 10` waits and prints the console's recent output
    back. Same pipeline as human typing: assignments, evaluation, plots,
    LaTeX, analysis, everything.

•  [GLFW](https://github.com/glfw/glfw) window creation and [OpenGL](https://en.wikipedia.org/wiki/OpenGL) rendering

### Building:
Requires [CMake](https://github.com/Kitware/CMake) (3.27+) and a C++17 compiler.
Git submodules (`external/imgui`, `external/glfw`) are fetched automatically by CMake.

Windows:
```
buildWin.bat
```
Linux / macOS:
```
./buildUnixDarwin.sh
```
Or manually:
```
cmake -B build
cmake --build build
```

### Tests:
The expression engine is UI-free and covered by unit tests (plus a CLI smoke test):
```
cmake -B build && cmake --build build && ctest --test-dir build
```

### License:
MIT — see [LICENSE](LICENSE).
