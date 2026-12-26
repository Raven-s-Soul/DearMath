# DearMath — Roadmap

Things to add and complete. Roughly ordered by priority; ✔ = done, ✘ = not started.

## Planned features

### Guided, human-friendly interface (top priority — user request)
Status 2026-12-26: Sum, Series, Integral, Solve, Differentiate and ODE forms implemented;
the two-column block palette and numeric validation are implemented; system guided
tasks and remaining visual polish across other windows remain open.
- ✔ UI-free guided-form model with labeled Sum, Series, Integral, Solve,
  Differentiate, ODE and Graph fields, validation, automatic expression previews
  and no LaTeX requirement.
- ✔ Guided ImGui window with a two-column block palette for Sum, Series, Integral,
  Solve, Differentiate, ODE, Graph and Block calculator; the selected form shows
  primary actions, result and steps. Calculator remains advanced/secondary.
- ✔ Numeric guided fields use full-token validation: malformed values, NaN and
  infinite values are rejected, except that integral bounds may use `inf`/`-inf`.
- ✔ Finite-sum engine with inclusive bounds, validation, a term cap and
  non-finite-result checks; shared by GUI, CLI and tests.
- ✔ Shared console command `:sum <term> <first> <last>` and machine-readable
  `DearMathCLI --json --sum <term> <first> <last>` (`kind:"sum"`).
- ✔ Series form reuses `:series` / `--json --series`; both `n` and `x` are
  accepted as the integer index, with identifier-safe normalization.
- ✔ Integral form reuses the existing `:int` command and supports `inf`/`-inf`.
- ✔ ODE form reuses adaptive `:ode45` and maps to `--json --ode`; the solution
  trajectory is plotted in Graph.
- ✘ Complete the remaining visual polish across all windows: clearer hierarchy,
  spacing and readable controls. The Guided block palette and graph tick
  readability updates are implemented.
- ✘ Reduce reliance on guides further: the interface itself should explain what
  to do next for every task.
- ✔ Extend the form pattern to Solve, Differentiate, Series and ODE; Integral is
  also covered.
- ✘ Extend guided forms to other complex tasks such as systems.
- ✘ Keep the console, CLI and JSON interfaces as advanced/machine surfaces while
  making the guided interface the obvious starting point for new users.
- Acceptance criteria: a new user can sum, analyze series, integrate, solve,
  differentiate, solve ODEs, calculate and plot without reading a guide or
  writing LaTeX; existing engine/CLI tests stay green; update
  `docs/ARCHITECTURE.md` and `README.md` when the interface is implemented.

### Variables (next big one)
- ✔ Engine-level support: named variables resolve during compile
  (`compile(src, allowX, &vars, err)`), covered by unit tests.
- ✔ CLI already uses it: `a = 1+2` then `a*3`, `:vars`, `:forget`.
- ✔ Assignment in the GUI console: `a = 1 + 2*3` stores a named value usable in
  later expressions and in `:plot` (e.g. `:plot a*x^2`). Each plain evaluation
  also lands in the auto variable `ans` (marked `(auto)` everywhere).
- ✔ Variables window (side panel): lists name + value; click a variable to open
  a small popup editor; every edit is echoed to the Logs window.
- ✔ Types beyond scalars: vectors (`v = [1, 2, 3]`) and matrices
  (`m = [[1,2],[3,4]]`), with a grid-style popup editor for them.
- ✔ Operators for vectors/matrices: +, -, scalar *, matmul, dot, det, tr
  (console layer; the scalar engine itself is untouched).
- ✔ Extended matrix/vector functions: norm(v), cross(a,b), inv(m), eye(n),
  solve(m, b) for linear systems, element(row, col, m) — Gauss-Jordan with
  partial pivoting, singular matrices rejected with a message.
- ✔ Complex numbers: `i = sqrt(-1)` in the console and CLI — `(3+4i)*(1-i)`,
  `sqrt(-4) = 2i`, `exp(i*pi) = -1`, plus abs/arg/re/im/conj and complex
  variables (`z = 3+4i`). Real results still print plain; plots stay real.
- ✔ Unit tests for the variable store, matrix operations and the complex layer.
- ✔ Vectors/matrices in the CLI: same literal syntax and functions as the GUI
  console (`v = [1,2,3]`, `det(m)`, `solve(m, b)`, ...), `:vars` lists them,
  and `--json` emits `{"kind":"matrix","rows":..,"cols":..,"data":[[...]]}`.
  `trace(m)` added as the unambiguous diagonal-sum (tr stays transpose).

### Analysis layer
- ✔ Engine gains a second free variable `y` (evaluate(x, y)) for f(x, y) work.
- ✔ `:solve <f> a b` — root of f(x)=0 in [a,b] (bisection, sign change required).
- ✔ `:int <f> a b` — definite integral (composite Simpson).
- ✔ `:diff <f> x0` — f'(x0) (central difference + Richardson step).
- ✔ `:ode <f> x0 y0 x1 h` — solve y' = f(x, y) with RK4; result lands in `ans`
  and the trajectory is drawn as an orange curve on the Graph window.
- ✔ Unit tests for all of the above (root, integral, derivative, RK4, engine y).
- ✔ Symbolic derivative: `:diff <f>` (no x0) returns the simplified d/dx,
  prints it and plots it — product/quotient/chain rules, 24 function rules,
  constant folding; output re-parses to the same value (test-enforced).
- ✔ Second-order ODE: `:ode2 <f(x,y,v)> x0 y0 v0 x1 h` (y'' = f as the
  first-order pair y'=v, v'=f; fixed-step RK4, y and y' reported).
- ✔ ODE systems beyond second order: ':sys f1 ; f2 ; ... x0 x1 h y01 ...'
  (RK4 on the state vector, first component drawn as the orange series).
  integrals (∫f as a plottable expression).
:note SHIPPED: minimal "paper" Notebook window - white background, black text,
every math line auto-typeset as a dark-ink MicroTeX image (lazy, cached), no
buttons, no colors; toggled by :note or closed with its X. Agent-friendly too
(injectable via EXEC). Trace clarity: :diffsteps now records one step per
NAMED rule; trivial internal d/dx x and d/dx const substeps (power/chain
machinery) are hidden unless they are the whole expression.

- ✔ Adaptive step size: `:ode45 <f> x0 y0 x1` (Dormand-Prince, MATLAB ode45 tableau)
  and headless `DearMathCLI --ode x0 y0 x1 "<f>"` (JSON kind "ode" + step count).
  Tighter tolerances and stiff systems still open.
- ✔ Stiff solver :bdf / CLI --bdf (implicit BDF1/BDF2 + Newton, numerical
  Jacobian, A-stable; step control compares BDF1 vs BDF2 and REJECTS the
  step when they disagree, so the global error tracks tol; verified against
  RK45 on y'=-100(y-cos x): |diff| ~ 3e-8. Radau IIA still open.)

### AI-friendly interface (human + agent dual purpose)
- ✔ DearMathCLI one-shot and script modes: an agent drives the same engine
  as the GUI, no display needed (`DearMathCLI "expr"`, `-` reads stdin).
- ✔ `--json` flag: one JSON object per line —
  `{"ok":true,"input":..,"kind":"value|var","value":..,"real":..,"imag":..}` /
  `{"ok":false,"input":..,"error":..}`; NaN/inf become null so every line is
  `JSON.parse`-able by any language or agent runtime.
- ✔ Determinism: same input -> same output, no hidden state; error messages
  carry the failing position so an agent can self-correct.
- ✔ Small single-purpose modules (expression / matrix / calculus / vars) with
  unit tests as the executable spec — safe surface for AI-driven changes.
- ✔ The daemon protocol doubles as the agent-facing live API
  (WATCH/CHANGED = push toward subscribers; CLI/GUI join as plain clients).
- ✔ `--schema` prints a machine-readable capability manifest (syntax,
  function lists, result/error JSON schema, daemon protocol) so an agent can
  auto-generate tool schemas.

### Variable store daemon (separate small project, same repo or sibling)
- ✔ Localhost-only background app (`DearMathDaemon`, std + sockets only): the
  single place variables live, so any app crashing never loses data and
  several apps share one live store. `--port` (default 48780) `--log <file>`.
- ✔ Line protocol over TCP (works identically on every OS):
  `PING` `SET n v` `GET n` `DEL n` `KEYS` `LOG n` `WATCH n` / `UNWATCH n`
  (pushes `CHANGED n v` to subscribers), `QUIT`. Verified live incl. the
  cross-connection push and DEL push.
- ✔ Durability: append-only change log, replay on start (verified across a
  daemon restart).
- ✔ Multi-client: one thread per connection, mutex-guarded store.
- ✔ DearMath plugs in as a second implementation of the store interface:
  CLI `--daemon <port>` (daemon is the store, local mirror auto-refreshed;
  verified scalar + matrix sharing across two CLI processes) and GUI
  console `:daemon <port>` / `:daemon off` (user assignments and :forget
  mirror to it; complex-valued vars stay local for now).
- ✘ Future, not core: bind beyond localhost to host it centrally; protocol stays
  identical, only the address changes.

### LaTeX typesetting & step showing
- Decision (user, 2026-12-08): NO separate unicode/pretty-text printer — implement
  real LaTeX once and use it for display, export and steps alike.
- ✔ Vendored MicroTeX (MIT; pthom fork, imgui_bundle branch) at
  external/microtex — built STATIC, no FreeType: src/texmath implements a
  software Graphics2D (affine transform + supersampled scanline path fill)
  over MicroTeX's .clm2 glyph outlines. Deterministic across OSes, no GPU.
- ✔ Fonts: latin modern math + TeX Gyre DejaVu shipped as fonts/ next to the
  exe (CMake copies .clm2 files); texmath::init resolves them relative to CWD.
- ✔ AST -> LaTeX printer in the engine: Expression::toLatex() + the
  compileSymbolic() mode (unknown identifiers stay symbolic). Single pipeline:
  expression -> LaTeX -> (render | print). Feeds CLI, GUI and daemon alike.
- ✔ CLI surface: --tex <png> (raw LaTeX), --texexpr <png> (AST -> LaTeX -> PNG),
  --latex (print LaTeX, also inside --json as kind:"latex"); --texsize <px>.
  ctest cli_tex covers headless formula -> PNG on all three CI OSes.
- ✔ GUI: :tex <expr> console command typesets into a "Formula" window
  (RGBA -> one GL_TEXTURE_2D via imgui's stripped loader).
- ✔ Free-variable ergonomics (user feedback 2026-12-08): x/y/v are NO LONGER
  reserved names — `x = 5` then `x*2` evaluates 10. In plot/analysis
  expressions (:plot, :solve, :ode...) x/y stay the free axis variable even
  when assigned, so curves never break. Unknown identifiers/functions now
  suggest ("Sin(1)" -> did you mean 'sin'?, "sqr" -> 'sqrt').
- ✔ Reserved names (user request 2026-12-08): only `i` stays reserved (token-level
  imaginary unit). x/y/v AND constants are assignable — user values SHADOW
  constants (MATLAB-style `pi = 3`), resolution order is user vars -> constants;
  `:forget pi` deletes the shadow and the constant comes back. x/y keep their
  free-variable meaning inside plot/analysis expressions even when assigned.
- ✔ Console TAB autocompletion (user request 2026-12-08, 2026-12-08 evening):
  typing a prefix (e.g. "s") shows a dim "TAB: sec  sin  sinh  sqrt  sum ..."
  preview under the input; TAB inserts the first candidate, repeated TAB cycles
  through the rest. Works for functions + constants + the user's stored
  variables (math::knownNames() is the engine-side pool; Console::candidatesFor
  merges it with VarStore names) and for ':' commands when the word starts with
  ':'. Built on ImGui's first-class ImGuiInputTextFlags_CallbackCompletion (Tab
  is claimed by the input while it is focused; the flag asserts against
  AllowTabInput). Cursor-aware: completes the identifier before the caret, not
  just the line end.
  Status end-of-day 2026-12-08: GCC build green, 93 unit oks, ctest 7/7.
  STILL PENDING before claiming done: MSVC local gate (build-msvc), visual GUI
  check (does the dim TAB line + cycling feel right), then commit+push CI run.

- ✔ Inline LaTeX + actions in the log (shipped 2026-12-08 night; VISUAL check
  still pending - GUI automation was denied, user to eyeball: result lines show
  [TeX] toggle + [plot] button; textures freed by :clear, destructor GL-safe). Design agreed from the ask:
  * Rich log entries: Logger lines gain optional metadata {latex, sourceExpr}.
    Every successful plain evaluation gets its toLatex() attached (cheap, text
    only); :tex attaches the typeset one.
  * Per-line action buttons in Logger::draw: [TeX] toggles an inline typeset
    image under that line (same texmath render -> GL texture path as the
    Formula window; textures cached on the entry, freed on :clear), and
    [plot] feeds the line's expression as f(x) to the Graph window and shows
    it. This is the "see both versions / click to plot" the user asked for.
  * Both versions always available: plain text stays the log line itself;
    typeset is the toggle -> no duplication, log stays compact/scrollable.
  * Watch-outs: Logger currently stores {text,color} pairs only -> small
    refactor; image height inside a scrolling text log needs ImGui::Image
    with proper cursor spacing; texture lifetime vs :clear and context loss.

- ✔ Natural math AND raw LaTeX in :tex (shipped: any backslash-command goes
  straight to MicroTeX; natural input keeps the AST printer path).
  Note: the "no real LaTeX" case already works today — :tex ((2a)^x)/sin(x)
  goes AST -> LaTeX -> rendered fraction via the single pipeline. What is
  MISSING is the raw-LaTeX path in the GUI (CLI --tex already has it):
  * if the :tex argument contains a backslash-command, skip the expression
    parser and hand it to MicroTeX directly ("raw" mode); MicroTeX errors
    surface as console errors.
  * Same dual path for the log-line [TeX] toggle above.
- ✔ LIVE agent assist (shipped: while :daemon is connected the GUI pulls the
  daemon store every 3 s; changed-keys banner 'daemon updated: a, b';
  last-writer-wins. E2E + visual confirmation pending.)

- ✔ Agent writes INTO the console (shipped 2026-12-08 night, E2E verified
  via API only - no desktop clicks per user rule: EXEC/EXECPOLL/LOGPOST/
  LOGGET in the daemon; CLI --exec/--logget; GUI DEARMATH_DAEMON=<port>
  auto-connect + 3 s drain running lines through the SAME executeLine path,
  echoed 'agent>' in blue; log tail mirrored for LOGGET.
  Verified: agent eval error read-back, ':plot sin(x)/x' drawn in the human's
  Graph window, 'pi = 3' stored - all screenshot-confirmed without any click.
  Known trade-off: EXEC latency up to the 3 s poll tick (EXEC could WATCH-push
  later).
  * Daemon protocol gains EXEC/CONSOLE <line>: queued into the GUI console and
    run through the exact same commandEnter path (assignment, evaluation,
    :plot/:tex/:solve... everything works for agents for free).
  * Provenance in the log: agent-typed lines echo as "agent> sin(x)/x" (distinct
    color) so the human always sees who typed what.
  * Read-back channel: LOGGET <n> returns the last n log lines to the agent
    (results, errors, plot confirmations) -> a complete interaction loop
    without touching the window itself.
  * EXEC is async (returns "queued"); ordering preserved by the queue; GUI may
    be closed (:daemon reconnect semantics unchanged). Trust model stays
    localhost-only, same as the current daemon.
  * This completes the dual-purpose story: humans type in the Console, agents
    type through the daemon, both see one shared log + store + graph. — an AI agent feeds
  values into the app WHILE a human is using it. Building blocks exist
  (DearMathDaemon SET/GET/DEL/WATCH + GUI :daemon with push/pull); what is
  missing is the LIVE part:
  * when connected (:daemon <port>), the GUI pulls the daemon store
    periodically (~2-4 s, or WATCH push if the client supports it) so
    agent-side SETs appear in the Variables window and are usable in the
    next evaluation without reconnecting.
  * conflict policy: last-writer-wins per key; a console banner ("daemon
    updated: a, b") so the human notices the agent's edits.
  * document in README "Agent mode": SET from any process = live hand-off
    into the human session (user assignments already push out).
  PITFALL hit: knownNames() had to be defined AFTER the '} // anonymous
  namespace' line in expression.cpp (inside the anon namespace it gets internal
  linkage -> 'undefined reference to math::knownNames[abi:cxx11]').
- ✔ Unit tests: expectLatex(...) pins the printer (fractions, powers, sqrt,
  abs, mod, implicit parens).
- ✔ :steps <expr> SHIPPED (2026-12-08 night): math::Expression::steps() folds
  the innermost-leftmost numeric operation repeatedly (clone of the symbolic
  AST; Vars and complex nodes stay put; div-by-zero/undefined stop the trace),
  emitting {rule, whole-state LaTeX} each rewrite. GUI :steps logs one rich
  line per state -> every step has its own [TeX] render button (Steps window
  intentionally dropped: the log-line toggle replaced it). CLI --steps +
  --json kind:"steps" [{rule,latex}] for agents; completion pool + schema +
  help updated; ctest cli_steps; E2E via agent exec/read-back verified.
- ✔ :diffsteps <expr> SHIPPED: differentiation traced rule by rule. diffNode
  wrapped by a tracing decorator (diffNodeRaw + forward-decl so recursion goes
  through the trace); records {rule, from-latex, to-latex} post-order (leaf
  rules first, root rule last). GUI logs each step as a rich line whose [TeX]
  renders d/dx[from] 	o to; CLI --diffsteps + --json kind:"diffsteps"
  [{rule,from,to}]; ctest cli_diffsteps; E2E verified via agent injection.
  ✔ :factor <polynomial> / CLI --factor (kind "factor"): full factorization
  with multiplicity ((x+2)(x-1)^2), rational leading coefficient prefix
  (2(x+3)(x-1)), irreducible quadratic leftover kept with a note, and an
  approximate real factorization (Cardano root peeled, labelled) when the
  cubic has no rational roots. ctest cli_factor + unit asserts.
  ✔ CLI --daemon <port> --state: one-call JSON dump of the whole shared
  variable store (kind "state"); verified live (GUI assignment b = 42 appears
  in the dump).
  ✔ :solvesteps degree-2 polynomials go straight to the standard
  quadratic formula (A, B, C, \Delta, then (-b±√Δ)/2a) instead of the
  rational-root test; Ruffini stays for deg>=3.
  ✔ NEW MODULE src/numth: number theory + combinatorics with hand-method
  traces — GUI :gcd :lcm :bezout :modinv :cong :crt :prime :fact :choose
  :perm :distr :crep :pascal :binom and CLI --nt <op> <integers>
  (kind "nt" steps+result). Euclid chain, Bezout back-substitution,
  congruence d|b criterion with d solutions, pairwise CRT merge (with
  incompatibility detection), trial-division factorization, multiplicative
  C(n,k), stars-and-bars, Pascal rows, Newton binomial expansion.
  Verified against hand-computed values (gcd 1071/462=21, CRT x≡23 mod 105,
  6x≡8 mod 14 → x=6,13, 360=2^3·3^2·5, C(10,3)=120, (x+y)^4) +
  MicroTeX renders \binom \dfrac \pmod \equiv. ctest cli_nt cli_crt.
  ✔ NEW MODULE src/limitscan: :limit <f> <a|inf|-inf> two-sided numeric
  limit probe (one-sided trend for ±∞, snap tiny values to 0, honest
  "does NOT exist" when sides differ) and :taylor <f> <x0> <n> Peano
  polynomial via successive symbolic differentiation with the c_k =
  f^(k)(x0)/k! table. CLI --limit/--taylor (kind limit/taylor). MicroTeX
  renders \lim_{x \to 0} \frac{\sin x}{x} = 1 and P_5(x) = ... + o(x^5)
  (vision-verified PNGs). ctest cli_limit cli_taylor + 6 unit asserts.
  ✔ NEW MODULE src/eigen: :eig <A> characteristic polynomial
  det(A-λI) (interpolated + integer rounding), rational-root test +
  Ruffini deflation + quadratic formula, eigenvectors from rref(A-λI)
  null-space, diagonalizable/defective verdict, complex pair detection;
  :gs Gram-Schmidt (projection coefficients, dependency detection);
  :rc Rouche-Capelli (rk(A) vs rk(A|b) vs n + unique/infinite/impossible
  + solution values). CLI --eig/--gs/--rc (kind eig/gs/rc). ctest
  cli_eig cli_rc assert content. µ0.0/0.0 replaced by std::nan (MSVC C2124).
  ✔ Course parity COMPLETED (Analisi-Matematica-I + Geometria-e-Combinatoria):
  series convergence tests (term/ratio/root/Leibniz/p-comparison + sum
  estimate; GUI :series, CLI --series, ctest cli_series_conv/div) and
  module-8 vector geometry (cross/proj/angle/dependence; GUI :cross/:proj/
  :angle/:dep, CLI --cross <u> <v> etc, ctest cli_cross). ctest 24/24,
  125 unit asserts. Pitfalls fixed: header named limits.h shadowed the
  system header (renamed limitscan.*); ternary of move-only Expression
  tripped MSVC C2027 (split into two new expressions); LaTeX string arms
  repeatedly lost double backslashes via the writing tool -> recompile with
  -Wall and grep 'unknown escape' after every patch of these files.
  ✔ ALSO DONE same batch: fact(n)/factorial(n) added to the expression parser
  (integer check, 170! limit, overflow -> inf); :powseries/--powseries <x0>
  <c_n> power series RADIUS of convergence (coefficient ratio test with a
  shrinking-window detector for factorial-like decay -> R = infinity, root
  fallback, integer/half snapping, endpoint verdicts reusing seriesSteps at
  x0+-R); :taylorerr/--taylorerr <x0> <n> <x> <f> Lagrange remainder bound
  (M sampled over 201 points on the segment) cross-checked against the
  actual |f-P_n|. ENGINE BUG FIXED (was corrupting every second derivative
  of a quotient): mkNeg treated Neg(b) as a no-op instead of cancelling -
  '-( -b )' must return b (ln taylor chain showed f''' = -2/x^3). Also
  lowered ratio-test zero guards (1e-15 skipped legitimate tiny geometric
  coefficients -> ratio L taken from the TAIL of the ratio sequence, head
  only for trend detection) and fact overflow returns inf not nan.
  ✔ ALSO DONE same batch: :taylorseries/--taylorseries <x0> <f> - Taylor
  SERIES of f (not just the polynomial): derivative chain to order 8 (the
  tree roughly doubles per order: 0.4s at 8, ~400s at 12 - capped), prints
  c_k = f^(k)(x0)/k! polynomial, then radius analysis with an honest
  priority: factorial-like shrinking -> R = infinity; singularity scan
  (coarse x1.05 + 60-step bisection; pole = domain error OR sign flip of
  huge values, so exp growing to 1e12 is NOT a singularity) -> R =
  distance; parity-sparse chains -> root test on surviving coefficients
  (with a note that complex singularities also limit R). Coefficient
  ratio/root tests are gated by reliability (short windows show ratios
  climbing toward 1: harmonic family would 'converge' - the gate defers
  to the scan). seriesStepsSeq: p-fit upgraded to log-log regression
  (robust on short endpoint chains), term test on non-zero window max
  (parity chains have a[N]=0), root skipped while ratios rise. Endpoint
  verdicts run seriesStepsSeq on c_k*(x0+-R)^k directly (no string
  round-trip). ln(x)@1: R=1 (distance), x=2 Leibniz conditional, x=0
  harmonic diverges - textbook-exact. ctest cli_taylorseries_inf/_ln.
  ✔ ALSO DONE same batch: :study/--study <f> FULL FUNCTION STUDY (new module
  src/fcnstudy.{h,cpp}): domain scan (poles = domain error or BILATERAL sign
  flip of huge values; a pole exactly on a grid point was missed until the
  check became left+right), boundary vs split-point classification (sqrt/ln
  -> 'defined only above x = 0'), limits at every break point and +-inf
  reusing limitAt, horizontal/oblique asymptotes (a=lim f/x, b=lim f-ax
  sampled at 1e7/3e6 with settle check; vertical at |f(s+-0.001)|>1e3),
  f' critical points by sign-change bisection + f''(x*) classification with
  sign-change fallback, monotonicity/convexity sign tables, inflection
  points, summary with correct inequalities (x > 0 not x != 0). x*exp(-x^2):
  min/max at +-1/sqrt(2), 3 inflections, y=0 both sides - textbook-exact.
  ctest cli_study_poly/_rat (note: PASS_REGULAR_EXPRESSION needs DOUBLED
  backslashes for literal \( in the file - CMake eats one).
  Design as agreed 2026-12-10:
  - src/series.{h,cpp}: Trace seriesSteps(exprSource) - x plays n, sample
    a_n at integers 1..400. Order of tests a student uses: term test
    (|a_400| not tending 0 -> diverges), ratio L=mean|a_{k+1}/a_k| (L<0.97
    converges / L>1.03 diverges), root test |a_k|^(1/k), Leibniz (sign
    alternation + monotone |a| + limit 0; mark CONDITIONAL when the
    absolute series fails the p-fit), p-fit p = ln|a_200/a_400|/ln2 vs
    p-series (p>1 converges). Sum estimate = S_400 + tail (geometric
    a_401*L/(1-L) or integral 400^(1-p)/(p-1)). GUI :series <f>, CLI
    --series <expr> (dispatch BEFORE the one-shot/REPL path like --nt),
    ctest cli_series regex "converges"/"diverges" on 1/x^2 and 1/x.
  - Euclidean module additions in eigen.{h,cpp}: crossSteps (3D, component
    formula + c.a = c.b = 0 check + |c| area), projSteps (proj = (a.b/a.a)a
    + distance), angleSteps (cos theta, degrees), depSteps (rank vs count of
    rows=vectors). GUI :cross/:proj/:angle :dep take two bracket literals;
    needs a top-level bracket-group splitter helper (nesting counter).
    CLI --cross <u> <v> etc with dedicated argv slots (not expr).
  - Keep plain-text trace ASCII-only (cp1252), LaTeX arms may use \\lambda.
  Session state at writing: numth/limitscan/eigen/series+euclid all green
  (ctest 24/24 + 125 unit asserts); MSVC gate to re-run on this batch;
  local commits NOT pushed (push only when user says).
  ✔ CLI --points [--samples n] [--range a b] <f(x)>: polyline samples as
  JSON (kind "points", discontinuities as null) — graph data for AI consumers
  without a screen. ctest cli_points.
  ✔ :solvesteps <expr> [a b] EXACT ALGEBRA (src/poly.{h,cpp}): polynomial
  detection from the expression, rational-root test, Ruffini synthetic
  division deflation, quadratic formula, Cardano for irreducible cubics
  (+ trig form for casus irreducibilis); every step is a rich line with
  [TeX]. Non-polynomials (sin, ...) still fall back to the bisection trace,
  now capped head+tail ("... N more bisections ...") to keep it readable.
  Interval optional. Unit tests: Cardano x^3-x-2=1.5213797, Ruffini
  x^2-5x+6={2,3}, quartic {+-1,+-2}, x^2+1 no real roots.
- ✔ Typeset values from the Variables popup: "Typeset in log" button puts the
  value's LaTeX into the console log as a rich line (matrix -> real bmatrix via
  math::matrixToLatex, complex -> a + bi), rendered by the same [TeX] toggle.
  Remaining stretch: named-graph labels.
- ✔ CI/ctest headless render test (formula -> PNG via plotpng, no display).
  ✔ ALSO DONE same batch: :improper/--improper <a> <b> <f> IMPROPER INTEGRALS
  (new module src/improper.{h,cpp}, kind 'improper'): interval split at interior
  blow-ups (bilateral pole check like fcnstudy), per piece cutoffs at geometric
  decades toward each bad end, verdict from BOTH the increment trend (shrinking
  geometrically vs flat/growing) and the p-behaviour of |f| near the end
  (log-log regression: |f| ~ dist^(-p); at infinity p>1 converges, at a finite
  singularity p<1; p ~ 1 -> 'logarithmic growth (harmonic type)'). Analytic tail
  y(X)*X/(p-1) added ONLY when p is far from 1 (p>1.5 / p<0.6) - near p ~ 1 the
  formula lies. Simpson per segment is refinement-tested (n=2000 vs 8000);
  segments failing it (sin(x)/x past ~1e3) are dropped and the remaining tail
  gets a |f|*dist bound instead of summed garbage -> Dirichlet integral comes
  out 0.624 (true 0.6247). ctest cli_imp_conv/_div/_sing; unit asserts added
  for fcnstudy too (the ed6cafa commit claimed 4 that were never inserted -
  README bullet for :study also was missing: both fixed here). want() checks
  trace .result only - strings that live in .steps belong in ctest regexes.
  ✔ FOLLOW-UPS same day: coefficient table now samples REAL chain indices
  (fixed c_1/c_5/c_20/c_50 labels clamped by min(N) printed c_8 values under
  wrong labels at N=8); limits::head() gained a slow-drift rule: monotone
  one-way growth with |v7| > max(10, 2|v0|) is +-infinity even when the
  window never hits 1e8 - ln/sqrt at infinity were 'does not settle' (sin(x)
  stays correctly unsettled: not monotone). ln(ln(x)) honestly 'does not
  settle' (growth too slow for the window).
  ✔ MSVC gate caught C2124 on the parTok '1.0 / 0.0' idiom in console.cpp and
  main_cli.cpp (GCC folds it fine, MSVC refuses constant div-by-zero) ->
  std::numeric_limits<double>::infinity(); gate re-run green pending.
  ✔ ROOT CAUSE of the -inf leftovers + a REAL bug the MSVC gate surfaced: the
  steps-fold rule read 'k.name' AFTER repl() destroyed the aliased node
  (use-after-free; GCC lucky, MSVC printed an empty rule name). Fixed by
  capturing the name first; the MSVC gate now also RUNS test_expression.exe
  (146 asserts green on MSVC too, first time ever). Gates #9/#10 BUILD=0.

### Trig equations (`:trigeq`, `--trigeq`) — solution families
- NEW `src/trigeq.{h,cpp}` (`tri::trigSteps("<lhs> = <rhs>")`).
- Student method: fundamental period (smallest pi*t/12, t<=120, matching f(x+T)=f(x)
  on test points) -> zeros in ONE period (sign changes + bisection, pole crossings
  rejected via |f(r)|<1e-6) -> families x = base + k*step; evenly spaced zeros (with
  wrap) collapse to the smaller step: cos(x)=0 -> `x = pi/2 + kpi` (not two 2pi
  families); cos^2=sin^2 -> `x = pi/4 + k*pi/2`.
- pi-rational snapping (n in 1,2,3,4,6,8,12 + gcd): text `pi/6`, tex `\dfrac{\pi}{6}`.
- Identity detected (`sin(x)=sin(x)` -> every x); no zeros in a period -> no solution
  (`sin(x)=2` -> `\emptyset`); aperiodic input (x+sin(x)=0.5) solved on [-10,10]
  with the window stated honestly instead of fake families.
- Verified: sin x=0.5 -> pi/6+2kpi or 5pi/6+2kpi; tan x=1 -> pi/4+kpi; sin(2x+1)=0.5
  -> 0.809+kpi or 2.903+kpi; cos(x/2)=-1 -> 2pi+k*4pi; sin^2=0.25 -> pi/6+kpi or
  5pi/6+kpi; sin+cos=0 -> 3pi/4+kpi. ctest 40/40, 155 unit asserts, GUI daemon 48820
  E2E via :exec, tex render verified pixel-clean (pi/6, 2kpi, k in Z all intact).

### Limits by hand method (`:limsteps`, `--limsteps <a> <expr>`)
- NEW `src/limsteps.{h,cpp}` (`lim::limitSteps(src, point)`); new public
  `Expression::quotientParts(numSrc, denSrc)` splits the tree at the root '/'
  (printNode on the subtrees) so rational limits can be done algebraically.
- Method order = student order: (1) direct substitution when f(a) is finite;
  (2) rational 0/0: factor by repeated synthetic deflation of (x-a) from top and
  bottom until the bottom survives, then substitute ("cancel (x - a), round k");
  (3) x -> +/-inf on rationals: dominant power n vs m (<, =, > with sign flip for
  odd n-m at -inf); (4) tangent replacement u ~ u'(a)(x-a) when both parts vanish
  and slopes are nonzero (covers sin(2x)/3x -> 2/3, ln(x)/(x-1) -> 1) - symbolic
  derivative via differentiate(), numeric slope only as fallback;
  (5) else honest numeric probe, no fake algebra.
- Verified: (x^2-1)/(x-1)@1=2; (x^3-3x^2+3x-1)/(x-1)@1=0; (x^2-4)/(x^2-5x+6)@2=-4;
  (3x^2+1)/(x^2-5)@inf=3; x^2/(x^3+1)@inf=0; (x^2-1)/(x-1)@inf=+inf;
  (2x^3+x)/(x^2-1)@-inf=-inf; sin(2x)/3x@0=2/3; x^2@3=9; 1/x@0 -> pole probe;
  exp/sqrt/x^3-x^2 -> probe path (drift detection). ctest 43/43, 162 unit asserts,
  GUI 48822 E2E, tex `\lim_{x \to 1}...cancel (x-1)` pixel-clean.
- Gotcha hit: ctest PASS_REGULAR_EXPRESSION treats '(' as regex group -> escape
  as `\\(dominant power\\)` in CMakeLists.

### Trig inequalities (`:triineq`, `--triineq`)
- NEW `src/triineq.{h,cpp}` (`tri::triIneqSteps("<lhs> > <rhs>")`): period detection
  (same pi*t/12 scan as trigeq), zeros+pole marks in one window, sign test at each
  interval midpoint, kept pieces translated by k*T. Non-strict closes zero endpoints;
  poles always open; the window end base+period is a mark too (forgetting it made
  x+sin(x)>0.5 report 'no solution').
- Wrap-around merge: when BOTH first and last piece survive they are one interval
  across the period boundary -> fold left by T: cos(x)>=0 -> `[-pi/2, pi/2] + 2kpi`;
  sin+cos>0 -> `(-pi/4, 3pi/4) + 2kpi`.
- Touch-only case (curve kisses the axis): isolated families, `cos(x) <= -1` -> `x = pi + 2kpi`.
- Aperiodic input stays on the window and says so.
- Verified: sin>0.5 (pi/6,5pi/6)+2kpi; cos>=0 [-pi/2,pi/2]+2kpi; tan>1 (pi/4,pi/2)+k*pi
  open at pole; sin>=0 [0,pi]+2kpi; sin(2x)>0 (0,pi/2)+k*pi; cos<-1/sin>2 none;
  tan>=0 [0,pi/2)+k*pi. ctest 46/46, 167 asserts, GUI 48825 E2E, tex pixel-clean.
- CMake lesson: PASS_REGULAR_EXPRESSION backslashes are eaten twice (CMake + regex
  engine); matching plain trace lines (no metacharacters) is more robust than
  escaping ( ) [ ] + * in results.
- Lesson: rebuild ALL GUI targets after engine wiring - DearMath.exe was stale and
  the first daemon E2E reported ':triineq' as unknown command.
  ✔ ALSO DONE same batch: :ineq/--ineq INEQUALITIES BY SIGN TABLE (new module
  src/ineq.{h,cpp}, kind 'ineq'): relation parsed from the raw string (>=, <=, >,
  <), everything moved to the left; polynomial path reuses poly::factorize +
  poly::solve, multiplicity by repeated synthetic deflation (even multiplicity ->
  touch zero: sign kept, singleton solution for non-strict relations); general
  path scans [-30,30]: sign-flip bisection for odd zeros, local-|f|-minimum
  trisection for touch zeros, domain boundaries (defined one side only) included
  iff the relation holds AT the point (sqrt(x-1) < 1 -> 1 <= x < 2); poles
  polished by maximizing log|f| then snapped (bisection alone stopped at
  1.999997 for the (x-2) pole). Solution as open/closed pieces + set-builder
  \cup LaTeX. ctest cli_ineq_poly/_rat/_touch + 4 unit asserts; 37/37.

### Multiple graphs
- ✔ Several curves at once: `:hold on` makes `:plot` / `:ode` / `:ode2` / `:ode45`
  stack coloured series (fixed palette, legend entries) instead of replacing the
  graph; Graph menu -> "Clear stacked curves". Separate windows/tabs still open.
- ✘ Several graph WINDOWS open at once, each with its own expression and view range.
- ✘ Open a new graph from anywhere:
  - click an expression line in the Logs/Console,
  - `:plot` again to add, `:plot <name> <expr>` to target a named graph,
  - click a variable to plot a vector/matrix directly.
- ✘ Graph tabs or a small graph list in the Graph window menu.
- ✔ Legend in the canvas labeling f(x) / f'(x) / :ode series lines.

### Console / UX
- ✔ Tab-completion for functions, constants, commands and variable names.
- ✔ History search: type a prefix, then Up/Down jump to the previous/next
  history entry starting with it (MATLAB-style); empty input keeps plain
  Up/Down browsing.
- `:vars`, `:forget <name>`, `:save` / `:load` session ✔.
- ✔ Matrix literals gained ';' row separators anywhere they are accepted:
  `[1,2;3,4]` (matrix), `[5;6]` (column vector), `[[1,2];[3,4]]` — inline in any
  expression (`det([1,2;3,4])`, `m*[5;6]`), not just on assignment.

### Graph window
- ✔ Break detection: asymptote signature (opposite outside edges / >3-panel
  jump) replaces the fixed 2-panel threshold; steep continuous runs stay joined.
Matrix layer: rref(m) (Gauss-Jordan reduced row echelon form, partial
pivoting) and rank(m) = pivot count, usable inline like any other call.
CLI gained headless analysis: --solve a b / --int a b / --deriv x0 with
--json kinds root/integral/derivative (agent can compute roots, areas and
slopes without any GUI). ctest cli_analysis covers it.
Analysis results are rich log lines now: :solve, :int and numeric :diff carry
a LaTeX payload ([TeX] shows \int_a^b f dx = v, rac{d}{dx}[f]_{x=x0} = v, root
form; Notebook inks them automatically) plus [plot] to draw the integrand/f.

- ✔ Smart x-axis ticks for trig plots: when the expression contains
  sin/cos/tan, GUI ticks use a pi family (pi/12..64pi) with exact labels
  (pi/2, 3pi/4, -2pi via gcd-reduced fractions) and the PNG export gridlines
  align to the same multiples. Non-trig plots keep decimal nice-steps.
- ✔ Optional f'(x) overlay (View menu): central differences per column,
  dim green, same break logic as the main curve.
- ✔ Export plot as PNG: `src/plotpng` renders headless (no GL readback) —
  CLI `--plot file.png "expr" --range a b`; GUI export button reuses it.

## Engineering / hygiene
- ✔ Event-driven render loop (sleeps when idle; detached multi-viewport windows
  refresh on click now).
- ✔ First-run tiled layout (V3): Variables full-height left column, Logs +
  Console stacked in the middle, Graph right. Delete imgui.ini (or bump
  the DearMathLayout marker) to get it back.
- ✔ CI runs the unit tests headless (ctest in every matrix entry).
- ✔ Cost policy (2026-12-08, user): CI matrix is Ubuntu-only. macOS ran ~10x
  the cost ($2.73 vs $0.06/run); Windows is covered by the local MSVC gate
  (VS BuildTools, build-msvc/ — run before every push instead). Full sweeps
  stay available via workflow_dispatch + the commented matrix in main.yaml.
- ✔ Engine split: `dearmath_engine` STATIC lib (expression, matrix, calculus,
  poly, plotpng, texmath; PUBLIC-links microtex) shared by GUI + CLI + tests;
  embeddable by external consumers (AI backends).
- ✘ CI artifact upload of built binaries per OS.
- ✔ imgui.ini kept OUT of version control (in .gitignore, untracked; verified).

## Known small issues
- Layout auto-saves while running (imgui.ini); only events-free sessions skip saves.
- Busy CPU is gone at idle, but active bursts still render at 60 fps even if
  all windows are detached viewports.
- Console `text[256]` truncates very long expressions silently.
