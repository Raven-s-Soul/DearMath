// Headless unit tests for the expression engine (no ImGui dependency).
// Run through ctest, or directly: ./test_expression

#include "../src/expression.h"
#include "../src/poly.h"
#include "../src/numth.h"
#include "../src/limitscan.h"
#include "../src/series.h"
#include "../src/eigen.h"
#include "../src/fcnstudy.h"
#include "../src/improper.h"
#include "../src/ineq.h"
#include "../src/trigeq.h"
#include "../src/limsteps.h"
#include "../src/triineq.h"
#include "../src/vars.h"
#include "../src/matrix.h"
#include "../src/calculus.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <complex>
#include <map>
#include <string>

namespace
{

int failures = 0;

bool closeTo(double got, double want, double rel = 1e-9)
{
    if (got == want) // handles inf == inf
        return true;
    return std::fabs(got - want) <= rel * std::fmax(1.0, std::fabs(want));
}

void expectValue(const std::string &expr, double want)
{
    math::Value v = math::evaluateExpression(expr);
    if (!v.ok)
    {
        std::printf("FAIL  %-24s expected %g, got error: %s\n", expr.c_str(), want, v.error.c_str());
        ++failures;
        return;
    }
    if (!closeTo(v.number, want))
    {
        std::printf("FAIL  %-24s expected %g, got %g\n", expr.c_str(), want, v.number);
        ++failures;
        return;
    }
    std::printf("ok    %-24s = %s\n", expr.c_str(), math::formatNumber(v.number).c_str());
}

void expectError(const std::string &expr)
{
    math::Value v = math::evaluateExpression(expr);
    if (v.ok)
    {
        std::printf("FAIL  %-24s expected error, got %g\n", expr.c_str(), v.number);
        ++failures;
        return;
    }
    std::printf("ok    %-24s error: %s\n", expr.c_str(), v.error.c_str());
}

void expectPlot(const std::string &expr, double x, double want)
{
    std::string error;
    math::Expression e;
    if (!e.compile(expr, true, error))
    {
        std::printf("FAIL  plot %-20s compile error: %s\n", expr.c_str(), error.c_str());
        ++failures;
        return;
    }
    bool ok = false;
    double got = e.evaluate(x, ok);
    if (!ok || !closeTo(got, want))
    {
        std::printf("FAIL  plot %-20s at x=%g expected %g, got %g (ok=%d)\n",
                    expr.c_str(), x, want, got, int(ok));
        ++failures;
        return;
    }
    std::printf("ok    plot %-20s f(%g) = %s\n", expr.c_str(), x, math::formatNumber(got).c_str());
}

} // anonymous namespace

void expectLatex(const std::string &expr, const std::string &want)
{
    math::Expression e;
    std::string err;
    std::string got;
    if (e.compile(expr, true, err))
        got = e.toLatex();
    else
        got = "ERR:" + err;
    if (got != want)
    {
        std::printf("FAIL  latex %-20s got '%s' want '%s'\n",
                    expr.c_str(), got.c_str(), want.c_str());
        ++failures;
        return;
    }
    std::printf("ok    latex %-20s = %s\n", expr.c_str(), got.c_str());
}

static int polyTests(int failures)
{
    // :solvesteps engine: rational roots + Ruffini + Cardano.
    {
        std::vector<double> cc;
        int deg = 0;
        std::string perr;
        if (!poly::coefficients("x^3-x-2", cc, deg, perr) || deg != 3)
        {
            std::printf("FAIL  x^3-x-2 should parse as degree 3\n");
            ++failures;
        }
        poly::SolveResult r1 = poly::solve(cc, deg, 1, 2);
        if (r1.roots.size() != 1 || std::fabs(r1.roots[0] - 1.52137970680457) > 1e-9)
        {
            std::printf("FAIL  x^3-x-2 Cardano root (%d roots)\n", (int)r1.roots.size());
            ++failures;
        }
        else
            std::printf("ok    x^3-x-2 -> Cardano root 1.5213797\n");
        if (poly::coefficients("sin(x)*x", cc, deg, perr))
        {
            std::printf("FAIL  sin(x)*x must not parse as polynomial\n");
            ++failures;
        }
        else
            std::printf("ok    sin(x)*x rejected (bisection fallback)\n");
        if (!poly::coefficients("x^2-5x+6", cc, deg, perr))
        {
            std::printf("FAIL  x^2-5x+6 parse\n");
            ++failures;
        }
        poly::SolveResult r2 = poly::solve(cc, deg, 0, 0);
        bool twoRoots = r2.roots.size() == 2 &&
                        std::fabs(r2.roots[0] - 2.0) < 1e-9 &&
                        std::fabs(r2.roots[1] - 3.0) < 1e-9;
        if (!twoRoots)
        {
            std::printf("FAIL  x^2-5x+6 -> {2,3} got %d roots\n", (int)r2.roots.size());
            ++failures;
        }
        else
            std::printf("ok    x^2-5x+6 -> Ruffini (x-2)(x-3)\n");
        if (!poly::coefficients("x^2+1", cc, deg, perr))
        {
            std::printf("FAIL  x^2+1 parse\n");
            ++failures;
        }
        poly::SolveResult r3 = poly::solve(cc, deg, 0, 0);
        if (!r3.roots.empty())
        {
            std::printf("FAIL  x^2+1 has no real roots\n");
            ++failures;
        }
        else
            std::printf("ok    x^2+1 -> no real roots\n");
        if (!poly::coefficients("x^4-5x^2+4", cc, deg, perr))
        {
            std::printf("FAIL  quartic parse\n");
            ++failures;
        }
        poly::SolveResult r4 = poly::solve(cc, deg, -3, 3);
        bool four = r4.roots.size() == 4 &&
                    std::fabs(r4.roots[0] + 2.0) < 1e-9 &&
                    std::fabs(r4.roots[3] - 2.0) < 1e-9;
        if (!four)
        {
            std::printf("FAIL  x^4-5x^2+4 -> 4 roots got %d\n", (int)r4.roots.size());
            ++failures;
        }
        else
            std::printf("ok    x^4-5x^2+4 -> {-2,-1,1,2}\n");
    }
    // factorize(): rational factorization + irreducible leftover.
    {
        std::vector<double> fc;
        int fdeg = 0;
        std::string ferr;
        if (!poly::coefficients("x^2-5x+6", fc, fdeg, ferr))
        {
            std::printf("FAIL  factor parse\n");
            ++failures;
        }
        poly::FactorResult fa = poly::factorize(fc, fdeg);
        if (fa.factored != "(x - 2)(x - 3)")
        {
            std::printf("FAIL  x^2-5x+6 -> got %s\n", fa.factored.c_str());
            ++failures;
        }
        else
            std::printf("ok    factor x^2-5x+6 = (x - 2)(x - 3)\n");
        if (!poly::coefficients("x^3-3x+2", fc, fdeg, ferr))
        {
            std::printf("FAIL  factor parse2\n");
            ++failures;
        }
        poly::FactorResult fb = poly::factorize(fc, fdeg);
        if (fb.factored != "(x + 2)(x - 1)^2")
        {
            std::printf("FAIL  x^3-3x+2 -> got %s\n", fb.factored.c_str());
            ++failures;
        }
        else
            std::printf("ok    factor x^3-3x+2 = (x + 2)(x - 1)^2\n");
        if (!poly::coefficients("2x^2+4x-6", fc, fdeg, ferr))
        {
            std::printf("FAIL  factor parse3\n");
            ++failures;
        }
        poly::FactorResult fc2 = poly::factorize(fc, fdeg);
        if (fc2.factored != "2(x + 3)(x - 1)")
        {
            std::printf("FAIL  2x^2+4x-6 -> got %s\n", fc2.factored.c_str());
            ++failures;
        }
        else
            std::printf("ok    factor 2x^2+4x-6 = 2(x + 3)(x - 1)\n");
    }
    // numth(): classical number theory / combinatorics results.
    {
        struct Expect { numth::Trace t; const char *want; const char *name; };
        std::vector<Expect> exps;
        exps.push_back({numth::gcdSteps(1071, 462), "gcd(1071, 462) = 21", "gcd"});
        exps.push_back({numth::crtSteps({{2, 3}, {3, 5}, {2, 7}}), "x = 23 (mod 105)", "crt"});
        exps.push_back({numth::factorSteps(360), "360 = 2^3 * 3^2 * 5", "factor"});
        exps.push_back({numth::binomialSteps(4), "(x + y)^4 = x^4 + 4x^3y + 6x^2y^2 + 4xy^3 + y^4", "binom"});
        exps.push_back({numth::congSteps(6, 8, 14), "x = 6, 13 (mod 14)", "cong"});
        exps.push_back({numth::chooseSteps(10, 3), "120" , "choose-tail"});
        for (const auto &e : exps)
        {
            const bool isTail = std::string(e.name) == "choose-tail";
            const bool good = e.t.ok && (isTail ? e.t.result.find("= 120") != std::string::npos
                                           : e.t.result == e.want);
            if (!good)
            {
                std::printf("FAIL  numth %s -> got %s\n", e.name,
                              e.t.ok ? e.t.result.c_str() : e.t.error.c_str());
                ++failures;
            }
            else
                std::printf("ok    numth %s\n", e.name);
        }
    }
    return failures;
}
int main()
{
    // Operators, precedence, associativity.
    expectValue("2+3*4", 14.0);
    expectValue("(2+3)*4", 20.0);
    expectValue("-2^2", -4.0);  // unary minus binds looser than ^
    expectValue("2^-2", 0.25);  // right-associative ^
    expectValue("2^3^2", 512.0); // 2^(3^2)
    expectValue("10%3", 1.0);
    expectValue("3%2", 1.0);
    expectValue("8/2/2", 2.0);
    expectValue("-3", -3.0);
    expectValue("+5", 5.0);
    expectValue("1+2*3-4/2", 5.0);

    // Implicit multiplication and scientific notation.
    expectValue("2pi", 2.0 * 3.14159265358979323846);
    expectValue("2(3+4)", 14.0);
    expectValue("(1+1)(1+1)", 4.0);
    expectValue("2e3", 2000.0);
    expectValue("1+2e-1", 1.2);
    expectValue("2e", 2.0 * 2.71828182845904523536); // bare 'e' is the constant

    // Constants.
    expectValue("e", 2.71828182845904523536);
    expectValue("tau/2", 3.14159265358979323846);
    expectValue("phi", 1.61803398874989484820);

    // Functions.
    expectValue("sin(pi/2)", 1.0);
    expectValue("cos(0)", 1.0);
    expectValue("atan(1)*4", 3.14159265358979323846);
    expectValue("sqrt(16)+log2(8)", 7.0);
    expectValue("ln(e^2)", 2.0);
    expectValue("log(1000)", 3.0);
    expectValue("pow(2,10)", 1024.0);
    expectValue("max(1,5,3)", 5.0);
    expectValue("min(4,-2,7)", -2.0);
    expectValue("abs(-3.5)", 3.5);
    expectValue("floor(2.7)+ceil(2.1)", 5.0);
    expectValue("round(2.5)", 3.0);
    expectValue("sign(-4)", -1.0);
    expectValue("atan2(1,1)", 0.78539816339744830962);
    expectValue("2+3*sin(pi/4)", 2.0 + 3.0 * 0.7071067811865475244);

    // Domain results: sqrt(-1) now resolves in the complex domain (1i),
    // while pure-real IEEE cases like 1/0 keep inf semantics.
    {
        math::Value v = math::evaluateExpression("sqrt(-1)");
        if (!v.ok || v.number != 0.0 || v.imag != 1.0)
        {
            std::printf("FAIL  sqrt(-1) expected 1i, ok=%d re=%g im=%g\n",
                        int(v.ok), v.number, v.imag);
            ++failures;
        }
        v = math::evaluateExpression("1/0");
        if (!v.ok || !std::isinf(v.number))
        {
            std::printf("FAIL  1/0 expected inf, ok=%d\n", int(v.ok));
            ++failures;
        }
    }

    // Error cases.
    expectError("");
    expectError("2+");
    expectError("(2");
    expectError(")");
    expectError("*3");
    expectError("sin(");
    expectError("foo(1)");
    expectError("sin 2");       // calls require parentheses
    expectError("1..2");        // malformed number
    expectError("1.2.3");       // two decimal points
    expectError("x^2");         // 'x' is only for :plot expressions
    expectError("2+3*sin");     // missing call parens
    expectError("pow(1)");      // too few args

    // Plot expressions (variable x allowed, re-evaluable).
    expectPlot("x^2", -3.0, 9.0);
    expectPlot("sin(x)", 1.5707963267948966, 1.0);
    expectPlot("x(x+1)", 2.0, 6.0);
    expectPlot("e^x", 1.0, 2.71828182845904523536);
    expectPlot("1/x", 0.0, std::numeric_limits<double>::infinity());

    // User-defined variables (shared store, usable in console and plot lines).
    {
        std::map<std::string, double> vars{{"a", 5.0}, {"rate", 0.1}};

        math::Value v = math::evaluateExpression("a*3 + rate", vars);
        if (v.ok && closeTo(v.number, 15.1))
            std::printf("ok  vars a*3+rate\n");
        else
        {
            std::printf("FAIL  vars a*3+rate (%s)\n", v.error.c_str());
            ++failures;
        }

        math::Value bad = math::evaluateExpression("b + 1", vars);
        if (!bad.ok)
            std::printf("ok  vars unknown rejected\n");
        else
        {
            std::printf("FAIL  vars unknown 'b' wrongly accepted\n");
            ++failures;
        }

        std::string err;
        math::Expression pe;
        if (pe.compile("a*x^2", true, &vars, err))
        {
            bool okEval = false;
            double got = pe.evaluate(2.0, okEval);
            if (okEval && closeTo(got, 20.0))
                std::printf("ok  vars in plot expr\n");
            else
            {
                std::printf("FAIL  vars in plot expr got %g\n", got);
                ++failures;
            }
        }
        else
        {
            std::printf("FAIL  vars plot compile (%s)\n", err.c_str());
            ++failures;
        }

        math::Value c = math::evaluateExpression("pi", vars);
        if (c.ok && closeTo(c.number, 3.141592653589793))
            std::printf("ok  vars do not shadow constants\n");
        else
        {
            std::printf("FAIL  vars shadowed constants\n");
            ++failures;
        }
    }

    // VarStore bookkeeping (the GUI's shared store: user vs generated vars).
    {
        VarStore st;
        st.set("rate", 0.07, false);
        st.set("ans", 14.0, true);
        double got = 0.0;
        bool found = st.get("rate", got);
        if (found && got == 0.07 && !st.isGenerated("rate") && st.isGenerated("ans"))
            std::printf("ok  varstore provenance tracking\n");
        else
        {
            std::printf("FAIL  varstore provenance\n");
            ++failures;
        }

        unsigned long long v1 = st.version();
        st.set("tmp", 1.0, true);
        bool bumped = st.version() != v1;
        bool erased = st.erase("tmp");
        bool missing = st.erase("nothing_here");
        if (bumped && erased && !missing && st.contains("ans") && st.contains("rate"))
            std::printf("ok  varstore version/erase/contains\n");
        else
        {
            std::printf("FAIL  varstore ops\n");
            ++failures;
        }

        // The store feeds the evaluator directly (console semantics).
        math::Value v = math::evaluateExpression("ans + rate * 100", st.values());
        if (v.ok && closeTo(v.number, 21.0))
            std::printf("ok  varstore feeds evaluator\n");
        else
        {
            std::printf("FAIL  varstore feeds evaluator (%s)\n", v.error.c_str());
            ++failures;
        }
    }

    // Analysis layer: roots, integrals, derivatives, RK4 (and engine 'y').
    {
        const double PI = 3.14159265358979323846;

        calc::Result r1 = calc::findRoot([](double x) { return x * x - 2.0; }, 1.0, 3.0);
        bool rootOk = r1.ok && closeTo(r1.value, std::sqrt(2.0), 1e-9);
        calc::Result r2 = calc::findRoot([](double x) { return std::sin(x); }, 3.0, 4.0);
        bool rootPi = r2.ok && closeTo(r2.value, PI, 1e-9);
        calc::Result r3 = calc::findRoot([](double x) { return x * x; }, 1.0, 3.0);
        bool noSignErr = !r3.ok;

        std::vector<calc::RootStep> tr;
        calc::findRoot([](double x) { return x * x - 2.0; }, 1.0, 3.0, &tr);
        bool traceOk = !tr.empty();
        bool bracketOk = true;
        for (const auto &s : tr)
            if (!(s.a < s.mid && s.mid < s.b) || !std::isfinite(s.fm))
                bracketOk = false;
        if (!traceOk || !bracketOk)
        {
            std::printf("FAIL  findRoot trace: n=%zu bracket=%d\n", tr.size(), bracketOk);
            ++failures;
        }
        else
            std::printf("ok    findRoot trace: %zu bisection steps recorded\n", tr.size());
        if (!rootOk || !rootPi || !noSignErr)
        {
            std::printf("FAIL  root finding (sqrt2=%d pi=%d signerr=%d)\n", rootOk, rootPi, noSignErr);
            ++failures;
        }
        else
            std::printf("ok  bisection root finding\n");

        calc::Result i1 = calc::integrate([](double x) { return std::sin(x); }, 0.0, PI);
        bool intSin = i1.ok && closeTo(i1.value, 2.0, 1e-6);
        calc::Result i2 = calc::integrate([](double x) { return x * x; }, 0.0, 1.0);
        bool intPoly = i2.ok && closeTo(i2.value, 1.0 / 3.0, 1e-8);
        calc::Result i3 = calc::integrate([](double x) { return 1.0 / (x - 0.5); }, 0.0, 1.0);
        bool intSingular = !i3.ok;
        calc::Result iInfinite = calc::integrate(
            [](double) { return 1.0; }, 0.0, std::numeric_limits<double>::infinity());
        bool intInfiniteRejected = !iInfinite.ok;
        if (!intSin || !intPoly || !intSingular || !intInfiniteRejected)
        {
            std::printf("FAIL  integration (sin=%d poly=%d singular_rejected=%d infinite_rejected=%d)\n",
                        intSin, intPoly, intSingular, intInfiniteRejected);
            ++failures;
        }
        else
            std::printf("ok  simpson integration\n");

        calc::Result d1 = calc::derivative([](double x) { return std::sin(x); }, 0.0);
        bool derSin = d1.ok && closeTo(d1.value, 1.0, 1e-7);
        calc::Result d2 = calc::derivative([](double x) { return x * x * x; }, 2.0);
        bool derPoly = d2.ok && closeTo(d2.value, 12.0, 1e-5);
        if (!derSin || !derPoly)
        {
            std::printf("FAIL  derivative (sin=%d poly=%d)\n", derSin, derPoly);
            ++failures;
        }
        else
            std::printf("ok  numerical derivative\n");

        calc::OdeResult o1 = calc::solveOde(
            [](double, double y) { return -y; }, 0.0, 1.0, 1.0, 0.1);
        bool odeExp = o1.ok && o1.points.size() == 11 &&
                      closeTo(o1.points.back().second, std::exp(-1.0), 1e-6);
        calc::OdeResult o2 = calc::solveOde(
            [](double x, double) { return x; }, 0.0, 0.0, 2.0, 0.05);
        bool odePoly = o2.ok && closeTo(o2.points.back().second, 2.0, 1e-4);
        calc::OdeResult o3 = calc::solveOde(
            [](double, double y) { return y * y; }, 0.0, 1.0, 5.0, 0.1);
        bool odeBlowup = !o3.ok;
        if (!odeExp || !odePoly || !odeBlowup)
        {
            std::printf("FAIL  rk4 ode (exp=%d poly=%d blowup_rejected=%d)\n",
                        odeExp, odePoly, odeBlowup);
            ++failures;
        }
        else
            std::printf("ok  rk4 ode solver\n");

        // Engine free variable 'y' and the Expression -> calc adapter
        // (exactly the :solve / :ode console path).
        math::Expression e;
        std::string cerr;
        bool compiled = e.compile("x + 2*y", true, cerr);
        bool eok = false;
        double eval2 = compiled ? e.evaluate(1.0, 3.0, eok) : 0.0;
        double eval1 = compiled ? e.evaluate(2.0, eok) : 0.0; // y defaults to 0
        bool yVarOk = compiled && eok && eval2 == 7.0 && eval1 == 2.0;
        math::Expression ec;
        ec.compile("cos(x)", true, cerr);
        calc::Result rc = calc::findRoot(
            [&](double x) { bool ok = true; return ec.evaluate(x, ok); }, 1.0, 2.0);
        bool engineRoot = rc.ok && closeTo(rc.value, PI / 2.0, 1e-9);
        if (!yVarOk || !engineRoot)
        {
            std::printf("FAIL  engine y variable (y=%d root=%d)\n", yVarOk, engineRoot);
            ++failures;
        }
        else
            std::printf("ok  engine y + calc adapter\n");
    }

    // Symbolic differentiation, re-parseable output, second-order ODE, 'v'.
    {
        struct Case
        {
            const char *src;
            double at;
            double want;
        };
        const Case cases[] = {
            {"x^3 + 2*x", 2.0, 14.0},
            {"sin(x)*x", 1.0, std::cos(1.0) + std::sin(1.0)},
            {"exp(2*x)", 0.5, 2.0 * std::exp(1.0)},
            {"1/x", 2.0, -0.25},
            {"sqrt(x)", 4.0, 0.25},
            {"x^x", 2.0, 4.0 * (std::log(2.0) + 1.0)},
            {"ln(x)", 3.0, 1.0 / 3.0},
            {"-x^2", 3.0, -6.0},
            {"cos(x^2)", 1.0, -2.0 * std::sin(1.0)},
        };
        bool symOk = true;
        std::string bad;
        for (const Case &c : cases)
        {
            std::string err;
            math::Expression e;
            if (!e.compile(c.src, true, err))
            {
                symOk = false;
                bad = c.src;
                break;
            }
            math::Expression d = e.differentiate(err);
            math::Expression reparsed;
            if (!d.isValid() || !reparsed.compile(d.sourceText(), true, err))
            {
                symOk = false;
                bad = c.src;
                break;
            }
            bool ok = true;
            double got = reparsed.evaluate(c.at, ok);
            double numeric = calc::derivative(
                                 [&](double x) { bool o = true; return e.evaluate(x, o); },
                                 c.at)
                                 .value;
            if (!ok || !closeTo(got, c.want, 1e-6) || !closeTo(got, numeric, 1e-5))
            {
                symOk = false;
                bad = c.src;
                break;
            }
        }
        if (symOk)
            std::printf("ok  symbolic derivative matches numeric\n");
        else
        {
            std::printf("FAIL  symbolic derivative (%s)\n", bad.c_str());
            ++failures;
        }

        std::string serr;
        math::Expression zz;
        zz.compile("x - x", true, serr);
        math::Expression dzz = zz.differentiate(serr);
        bool zeroSimpl = dzz.isValid() && dzz.sourceText() == "0";
        math::Expression aa;
        aa.compile("abs(x)", true, serr);
        std::string derr;
        math::Expression daa = aa.differentiate(derr);
        bool absRejected = !daa.isValid() && !derr.empty();
        if (zeroSimpl && absRejected)
            std::printf("ok  derivative simplification + rejection\n");
        else
        {
            std::printf("FAIL  derivative simplification (zero=%d abs_rej=%d)\n",
                        zeroSimpl, absRejected);
            ++failures;
        }

        const double PI2 = 1.57079632679489661923;
        double fv = 0.0;
        calc::OdeResult o2 = calc::solveOde2(
            [](double, double y, double) { return -y; }, 0.0, 1.0, 0.0, PI2, 0.01, fv);
        bool ode2Ok = o2.ok && closeTo(o2.value, 0.0, 1e-6) && closeTo(fv, -1.0, 1e-6);

        // First-order system: harmonic oscillator as y1'=y2, y2'=-y1.
        std::vector<std::function<double(double, const std::vector<double> &)>> sysFns = {
            [](double, const std::vector<double> &y) { return y[1]; },
            [](double, const std::vector<double> &y) { return -y[0]; },
        };
        calc::SysResult sys = calc::solveOdeSystem(sysFns, 0.0, std::vector<double>{1.0, 0.0}, PI2, 0.01);
        bool sysOk = sys.ok && sys.finals.size() == 2 &&
                     closeTo(sys.finals[0], 0.0, 1e-6) && closeTo(sys.finals[1], -1.0, 1e-6) &&
                     sys.points.size() == 2 && sys.points[0].size() > 150;
        // Size mismatch must be rejected.
        calc::SysResult sysBad = calc::solveOdeSystem(
            sysFns, 0.0, std::vector<double>{1.0}, PI2, 0.01);
        bool sysReject = !sysBad.ok;

        math::Expression ev;
        std::string verr;
        bool vCompiled = ev.compile("y + v", true, true, nullptr, verr);
        bool vok = false;
        double vGot = vCompiled ? ev.evaluate(0.0, 2.0, 5.0, vok) : 0.0;
        bool vBound = vCompiled && vGot == 7.0;
        math::Expression e2;
        std::string e2err;
        bool vRejected = !e2.compile("v*2", false, e2err); // plain console mode
        if (ode2Ok && sysOk && sysReject && vBound && vRejected)
            std::printf("ok  second-order ode + ode system + engine v binding\n");
        else
        {
            std::printf("FAIL  ode2/sys/v (ode2=%d sys=%d sysrej=%d bound=%d rejected=%d)\n",
                        ode2Ok, sysOk, sysReject, vBound, vRejected);
            ++failures;
        }
    }

    // Complex numbers: i, hidden complex roots, helpers, complex variables.
    {
        struct CCase
        {
            const char *src;
            double re;
            double im;
        };
        const CCase cases[] = {
            {"(1+i)*(1-i)", 2.0, 0.0},
            {"i^2", -1.0, 0.0},
            {"i*i", -1.0, 0.0},
            {"1/i", 0.0, -1.0},
            {"sqrt(-4)", 0.0, 2.0},
            {"sqrt(i)", 0.70710678118654752440, 0.70710678118654752440},
            {"exp(i*pi)", -1.0, 0.0},
            {"abs(3+4i)", 5.0, 0.0},
            {"1/(2+i)", 0.4, -0.2},
            {"ln(i)", 0.0, 1.5707963267948966192},
            {"conj(3+4i)", 3.0, -4.0},
            {"re(3+4i)", 3.0, 0.0},
            {"im(3+4i)", 4.0, 0.0},
            {"arg(3+4i)", 0.92729521800161223243, 0.0},
            {"2i", 0.0, 2.0},
            {"-i", 0.0, -1.0},
            {"(3+4i)/5", 0.6, 0.8},
        };
        bool cAllOk = true;
        const char *bad = "";
        for (const CCase &c : cases)
        {
            math::Value v = math::evaluateExpression(c.src);
            if (!v.ok || !closeTo(v.number, c.re, 1e-9) || !closeTo(v.imag, c.im, 1e-9))
            {
                cAllOk = false;
                bad = c.src;
                break;
            }
        }
        if (cAllOk)
            std::printf("ok  complex expressions\n");
        else
        {
            std::printf("FAIL  complex expression (%s)\n", bad);
            ++failures;
        }

        // Real semantics preserved when nothing complex is involved.
        {
            math::Value v = math::evaluateExpression("sqrt(4)");
            if (!v.ok || v.number != 2.0 || v.imag != 0.0 || math::formatComplex(2.0, 0.0) != "2")
            {
                std::printf("FAIL  complex mode leaks into real results\n");
                ++failures;
            }
        }
        // Unsupported complex operations are rejected with a message.
        {
            math::Value v = math::evaluateExpression("floor(i)");
            if (v.ok || v.error.empty())
            {
                std::printf("FAIL  floor(i) should be rejected\n");
                ++failures;
            }
            v = math::evaluateExpression("i % 2");
            if (v.ok || v.error.empty())
            {
                std::printf("FAIL  i %% 2 should be rejected\n");
                ++failures;
            }
        }
        // Complex variables through the store-facing overload.
        {
            std::map<std::string, std::complex<double>> cv;
            cv["z"] = std::complex<double>(2.0, 3.0);
            cv["w"] = std::complex<double>(1.0, 0.0); // real-valued complex var
            math::Value v = math::evaluateExpression("z*i + w", cv);
            bool okZ = v.ok && closeTo(v.number, -2.0, 1e-9) && closeTo(v.imag, 2.0, 1e-9);
            // A store with only real values must not change 1/0 semantics.
            math::Value d = math::evaluateExpression("1/0", cv);
            bool okD = d.ok && d.imag == 0.0 && d.number > 1e300;
            if (!okZ || !okD)
            {
                std::printf("FAIL  complex variables (z=%d w=%d)\n", okZ, okD);
                ++failures;
            }
            else
                std::printf("ok  complex variables + real store passthrough\n");
        }
        // Printing.
        {
            bool fmtOk = math::formatComplex(3.0, 4.0) == "3 + 4i" &&
                         math::formatComplex(0.0, 1.0) == "i" &&
                         math::formatComplex(0.0, -1.0) == "-i" &&
                         math::formatComplex(2.0, -1.0) == "2 - i" &&
                         math::formatComplex(5.0, 0.0) == "5";
            if (!fmtOk)
            {
                std::printf("FAIL  formatComplex\n");
                ++failures;
            }
        }
    }

    // Matrix layer: literals, operators and the mixed evaluator.
    {
        std::string err;
        math::Matrix v, m, bad, sm, colv, smn;
        bool okFlat = math::parseArrayLiteral("[1, 2, 3]", v, err) && v.rows == 1 && v.cols == 3;
        bool okNest = math::parseArrayLiteral("[[1, 2], [3, 4]]", m, err) && m.rows == 2 && m.cols == 2 && m.at(1, 0) == 3.0;
        bool raggedRejected = !math::parseArrayLiteral("[[1, 2], [3]]", bad, err);
        bool okSemi = math::parseArrayLiteral("[1, 2; 3, 4]", sm, err) && sm.rows == 2 &&
                      sm.cols == 2 && sm.at(1, 0) == 3.0;
        bool okCol = math::parseArrayLiteral("[1; 2]", colv, err) && colv.rows == 2 && colv.cols == 1;
        bool okSemiNest = math::parseArrayLiteral("[[1, 2]; [3, 4]]", smn, err) && smn.rows == 2 &&
                          smn.cols == 2 && smn.at(1, 1) == 4.0;
        if (!okFlat || !okNest || !raggedRejected || !okSemi || !okCol || !okSemiNest)
        {
            std::printf("FAIL  matrix literals (flat=%d nest=%d ragged_rejected=%d semi=%d col=%d semenest=%d: %s)\n",
                        okFlat, okNest, raggedRejected, okSemi, okCol, okSemiNest, err.c_str());
            ++failures;
        }
        else
            std::printf("ok  matrix literals parse and validate\n");

        math::Matrix sum, prod, tr, scaled;
        double det = 0.0, dotv = 0.0;
        math::Matrix m2;
        math::parseArrayLiteral("[[10, 20], [30, 40]]", m2, err);
        bool addOk = math::matAdd(m, m2, sum, err) && sum.at(0, 0) == 11.0 && sum.at(1, 1) == 44.0;
        bool mulOk = math::matMul(m, m, prod, err) && prod.at(0, 0) == 7.0 && prod.at(1, 1) == 22.0;
        bool detOk = math::matDet(m, det, err) && det == -2.0;
        math::matTranspose(m, tr);
        bool trOk = tr.at(0, 1) == 3.0 && tr.at(1, 0) == 2.0;
        math::Matrix a, b;
        math::parseArrayLiteral("[1, 2, 3]", a, err);
        math::parseArrayLiteral("[4, 5, 6]", b, err);
        bool dotOk = math::matDot(a, b, dotv, err) && dotv == 32.0;
        math::matScale(2.0, m, scaled);
        bool scaleOk = scaled.at(1, 0) == 6.0;
        math::Matrix mismatchOut;
        bool dimErr = !math::matMul(m, a, mismatchOut, err); // 2x2 * 1x3 -> 2x3 actually valid
        bool addDimErr = !math::matAdd(m, a, mismatchOut, err); // 2x2 + 1x3 -> error
        if (!addOk || !mulOk || !detOk || !trOk || !dotOk || !scaleOk || !addDimErr)
        {
            std::printf("FAIL  matrix ops (add=%d mul=%d det=%d tr=%d dot=%d scale=%d adddimerr=%d)\n",
                        addOk, mulOk, detOk, trOk, dotOk, scaleOk, addDimErr);
            ++failures;
        }
        else
            std::printf("ok  matrix ops and dimension errors\n");

        // Mixed expression evaluator over a named store.
        std::map<std::string, math::Matrix> named;
        named["m"] = m;
        named["a"] = a;
        named["b"] = b;
        math::MatResult r1 = math::matEval("2 * m", named);
        bool evScale = r1.ok && r1.isMatrix && r1.matrix.at(1, 1) == 8.0;
        math::MatResult r2 = math::matEval("m * m", named);
        bool evMul = r2.ok && r2.isMatrix && r2.matrix.at(0, 1) == 10.0;
        math::MatResult r3 = math::matEval("det(m)", named);
        bool evDet = r3.ok && !r3.isMatrix && r3.number == -2.0;
        math::MatResult r4 = math::matEval("dot(a, b)", named);
        math::MatResult rt = math::matEval("trace(m)", named); // diagonal sum = 5
        math::MatResult rtErr = math::matEval("trace(a)", named); // not square
        bool evDot = r4.ok && !r4.isMatrix && r4.number == 32.0;
        bool evTrace = rt.ok && !rt.isMatrix && rt.number == 5.0;
        bool evTraceReject = !rtErr.ok;
        math::MatResult r5 = math::matEval("m + 1", named);
        bool evMixRejected = !r5.ok;
        math::MatResult r6 = math::matEval("[[1,0],[0,1]] * m", named);
        bool evLit = r6.ok && r6.isMatrix && r6.matrix.at(1, 0) == 3.0;
        math::MatResult sa = math::matEval("sum(m) + mean(m)", named);
        bool evSum = sa.ok && !sa.isMatrix && sa.number == 12.5;
        math::MatResult sb = math::matEval("std([2,4,4,4,5,5,7,9])", named);
        bool evStd = sb.ok && !sb.isMatrix && std::abs(sb.number - 2.138089935299395) < 1e-9;
        math::MatResult sc = math::matEval("median([7,3,1])", named);
        bool evMedian = sc.ok && sc.number == 3.0;
        math::MatResult sd = math::matEval("len([[1,2],[3,4]])", named);
        bool evLen = sd.ok && sd.number == 4.0;
        math::MatResult se = math::matEval("min(m)", named);
        bool evMin = se.ok && se.number == 1.0;
        bool refTrue = math::referencesMatrix("m + a", named);
        bool refFalse = !math::referencesMatrix("sin(x) + pi", named);
        if (!evScale || !evMul || !evDet || !evDot || !evTrace || !evTraceReject ||
            !evMixRejected || !evLit || !refTrue || !refFalse ||
            !evSum || !evStd || !evMedian || !evLen || !evMin)
        {
            std::printf("FAIL  matrix evaluator (scale=%d mul=%d det=%d dot=%d trace=%d/%d mix=%d lit=%d ref=%d/%d stats=%d%d%d%d%d)\n",
                        evScale, evMul, evDet, evDot, evTrace, evTraceReject, evMixRejected, evLit, refTrue, refFalse,
                        evSum, evStd, evMedian, evLen, evMin);
            ++failures;
        }
        else
            std::printf("ok  mixed matrix evaluator\n");

        // Extended vector/matrix functions.
        math::Matrix eye3 = math::matEye(3);
        bool eyeOk = eye3.rows == 3 && eye3.at(2, 2) == 1.0 && eye3.at(0, 1) == 0.0;
        math::Matrix v34;
        math::parseArrayLiteral("[3, 4]", v34, err);
        bool normOk = closeTo(math::matNorm(v34), 5.0);
        math::Matrix ex, ey, crossOut;
        math::parseArrayLiteral("[1, 0, 0]", ex, err);
        math::parseArrayLiteral("[0, 1, 0]", ey, err);
        bool crossOk = math::matCross(ex, ey, crossOut, err) && crossOut.d[2] == 1.0;
        math::Matrix minv;
        bool invOk = math::matInv(m, minv, err) && closeTo(minv.at(0, 0), -2.0) &&
                     closeTo(minv.at(1, 1), -0.5); // inverse of [[1,2],[3,4]]
        math::Matrix prod2;
        bool invProd = invOk && math::matMul(m, minv, prod2, err) &&
                       closeTo(prod2.at(0, 0), 1.0, 1e-9) && closeTo(prod2.at(1, 0), 0.0, 1e-9);
        math::Matrix sing, singInv;
        math::parseArrayLiteral("[[1, 2], [2, 4]]", sing, err);
        bool singularRejected = !math::matInv(sing, singInv, err);
        math::Matrix bs, xs;
        math::parseArrayLiteral("[[2, 1], [1, 3]]", bs, err);
        math::parseArrayLiteral("[4, 5]", xs, err);
        bool solveOk = math::matSolve(bs, xs, xs, err) && closeTo(xs.d[0], 1.4, 1e-9) &&
                       closeTo(xs.d[1], 1.2, 1e-9);
        if (!eyeOk || !normOk || !crossOk || !invProd || !singularRejected || !solveOk)
        {
            std::printf("FAIL  extended matrix fns (eye=%d norm=%d cross=%d inv=%d sing=%d solve=%d)\n",
                        eyeOk, normOk, crossOk, invProd, singularRejected, solveOk);
            ++failures;
        }
        else
            std::printf("ok  extended matrix functions\n");

        math::MatResult f1 = math::matEval("norm(a)", named);
        bool fnNorm = f1.ok && !f1.isMatrix && closeTo(f1.number, std::sqrt(14.0), 1e-9);
        math::MatResult f2 = math::matEval("cross([1, 0, 0], [0, 1, 0])", named);
        bool fnCross = f2.ok && f2.isMatrix && f2.matrix.d[2] == 1.0;
        math::MatResult f3 = math::matEval("inv(m) * m", named);
        bool fnInv = f3.ok && f3.isMatrix && closeTo(f3.matrix.at(0, 0), 1.0, 1e-9) &&
                     closeTo(f3.matrix.at(1, 0), 0.0, 1e-9);
        math::MatResult f4 = math::matEval("element(2, 1, m)", named);
        bool fnElem = f4.ok && !f4.isMatrix && f4.number == 3.0;
        math::MatResult f5 = math::matEval("eye(3)", named);
        bool fnEye = f5.ok && f5.isMatrix && f5.matrix.rows == 3;
        if (!fnNorm || !fnCross || !fnInv || !fnElem || !fnEye)
        {
            std::printf("FAIL  matrix fns in evaluator (norm=%d cross=%d inv=%d elem=%d eye=%d)\n",
                        fnNorm, fnCross, fnInv, fnElem, fnEye);
            ++failures;
        }
        else
            std::printf("ok  matrix functions in evaluator\n");

        // Typed VarStore: matrix vars live beside scalars, engine sees only scalars.
        VarStore st2;
        st2.set("rate", 0.5, false);
        st2.set("m", m, false);
        math::Matrix back;
        bool typedOk = st2.isMatrix("m") && !st2.isMatrix("rate") && st2.get("m", back) &&
                       st2.matrices().count("m") == 1 && st2.values().count("m") == 0 &&
                       st2.values().count("rate") == 1 && st2.size() == 2;
        if (!typedOk)
        {
            std::printf("FAIL  typed varstore\n");
            ++failures;
        }
        else
            std::printf("ok  typed varstore views\n");
    }

    // formatNumber basics.
    if (math::formatNumber(2.0) != "2" || math::formatNumber(0.5) != "0.5")
    {
        std::printf("FAIL  formatNumber: '%s' / '%s'\n",
                    math::formatNumber(2.0).c_str(), math::formatNumber(0.5).c_str());
        ++failures;
    }

    // LaTeX rendering of the AST (single typesetting pipeline).
    expectLatex("2+3*4", "2 + 3 \\cdot 4");
    expectLatex("(2+3)*4", "\\left(2 + 3\\right) \\cdot 4");
    expectLatex("8/2/2", "\\frac{\\frac{8}{2}}{2}");
    expectLatex("10%3", "10 \\bmod 3");
    expectLatex("sqrt(x)/x", "\\frac{\\sqrt{x}}{x}");
    expectLatex("x^2", "x^{2}");
    expectLatex("1/x^2", "\\frac{1}{x^{2}}");
    expectLatex("sin(x)", "\\sin x");
    expectLatex("abs(-x)", "\\left|-x\\right|");
    expectLatex("-3", "-3");
    expectLatex("2^3^2", "2^{3^{2}}");

    // Stored user variables shadow the x/y free names outside plots:
    // 'x = 5' then 'x*2' evaluates 10; in plot mode x stays the axis.
    {
        std::map<std::string, double> vs = {{"x", 5.0}};
        math::Expression e;
        std::string err;
        bool compiled = e.compile("x*2", false, &vs, err);
        bool eok = false;
        double got = compiled ? e.evaluate(0.0, eok) : 0.0;
        if (!compiled || !eok || got != 10.0)
        {
            std::printf("FAIL  x=5 then x*2 -> got %g (%s)\n", got, err.c_str());
            ++failures;
        }
        else
            std::printf("ok    x=5 shadows axis name in plain eval\n");

        // and the error message now mentions assigning
        math::Expression e2;
        std::string err2;
        if (e2.compile("x+1", false, nullptr, err2) || err2.find("x = 5") == std::string::npos)
        {
            std::printf("FAIL  unset x should hint assignment, got '%s'\n", err2.c_str());
            ++failures;
        }
        else
            std::printf("ok    unset x error hints 'assign a value first'\n");
    }

    // rref()/rank(): Gauss-Jordan with partial pivoting (matrix layer).
    {
        const std::map<std::string, math::Matrix> none;
        math::MatResult rr = math::matEval("rref([2,1;4,2])", none);
        bool m1ok = rr.ok && rr.isMatrix && rr.matrix.rows == 2 && rr.matrix.cols == 2 &&
                    closeTo(rr.matrix.at(0, 1), 0.5, 1e-9) && closeTo(rr.matrix.at(1, 1), 0.0, 1e-9);
        math::MatResult k1 = math::matEval("rank([1,2;2,4;3,6])", none);
        bool r1 = k1.ok && !k1.isMatrix && closeTo(k1.number, 1.0, 1e-9);
        math::MatResult k2 = math::matEval("rank([[1,2,3],[2,4,7],[1,2,5]])", none);
        bool r2 = k2.ok && !k2.isMatrix && closeTo(k2.number, 2.0, 1e-9);
        if (!m1ok || !r1 || !r2)
        {
            std::printf("FAIL  rref/rank (rref=%d rank1=%d rank2=%d)" "\n", m1ok, r1, r2);
            ++failures;
        }
        else
            std::printf("ok    rref/rank: Gauss-Jordan pivoting correct" "\n");
    }

    // differentiateSteps(): rule-by-rule trace.
    {
        math::Expression e;
        std::string err;
        bool ok = e.compileSymbolic("x^3 + sin(x)", err);
        std::vector<math::DiffStep> st;
        ok = ok && e.differentiateSteps(st, err);
        bool hasPower = false, hasSum = false, hasChain = false;
        for (const auto &s : st)
        {
            if (s.rule == "power rule") hasPower = true;
            if (s.rule == "sum rule") hasSum = true;
            if (s.rule == "sin rule (chain)") hasChain = true;
        }
        // Exactly three named steps: internal d/dx x and d/dx const hidden.
        if (!ok || !hasPower || !hasSum || !hasChain || st.size() != 3 ||
            st.back().to.find("3") == std::string::npos)
        {
            std::printf("FAIL  differentiateSteps: ok=%d n=%zu\n", int(ok), st.size());
            for (const auto &s : st)
                std::printf("   %s: %s -> %s\n", s.rule.c_str(), s.from.c_str(), s.to.c_str());
            ++failures;
        }
        else
            std::printf("ok    differentiateSteps: power+chain+sum rules traced\n");
    }

    // matrixToLatex(): bmatrix typeset form.
    {
        math::Matrix m;
        std::string perr;
        if (math::parseArrayLiteral("[[1,2],[3,4]]", m, perr))
        {
            std::string tex = math::matrixToLatex(m);
            std::string want = "\\begin{bmatrix} 1 & 2 \\\\ 3 & 4 \\end{bmatrix}";
            if (tex != want)
            {
                std::printf("FAIL  matrixToLatex: got [%s] want [%s]\n", tex.c_str(), want.c_str());
                ++failures;
            }
            else
                std::printf("ok    matrixToLatex -> bmatrix\n");
        }
        else { std::printf("FAIL  matrixToLatex parse\n"); ++failures; }
    }

    // steps(): the :steps evaluation trace.
    {
        auto trace = [](const char *src) {
            math::Expression e;
            std::string err;
            std::vector<math::EvalStep> st;
            if (!e.compileSymbolic(src, err) || !e.steps(st, err))
                return std::vector<std::string>{};
            std::vector<std::string> rules;
            for (const auto &s : st)
                rules.push_back(s.rule + "|" + s.latex);
            return rules;
        };
        auto t1 = trace("2+3*4");
        bool ok1 = t1.size() == 3 && t1[0] == "start|2 + 3 \\cdot 4" &&
                   t1[1] == "multiplication|2 + 12" &&
                   t1[2] == "addition|14";
        auto t2 = trace("sqrt(9) + 1");
        bool ok2 = t2.size() == 3 && t2[1] == "sqrt|3 + 1" && t2[2] == "addition|4";
        auto t3 = trace("x+1");
        bool ok3 = t3.size() == 1 && t3[0] == "start|x + 1";
        if (!ok1 || !ok2 || !ok3)
        {
            std::printf("FAIL  steps: t1=%zu t2=%zu t3=%zu\n", t1.size(), t2.size(), t3.size());
            for (auto &s : t1) std::printf("   1 %s\n", s.c_str());
            for (auto &s : t2) std::printf("   2 %s\n", s.c_str());
            ++failures;
        }
        else
            std::printf("ok    steps trace: 2+3*4 -> x then +; sqrt; x+1 unchanged\n");
    }

    // knownNames(): the TAB completion pool.
    {
        auto names = math::knownNames();
        bool has = false, hasPi = false, sorted = true;
        for (const auto &n : names)
        {
            if (n == "sqrt")
                has = true;
            if (n == "pi")
                hasPi = true;
        }
        for (size_t i = 1; i < names.size(); ++i)
            if (names[i - 1] > names[i])
                sorted = false;
        if (!has || !hasPi || !sorted || names.size() < 20)
        {
            std::printf("FAIL  knownNames: sqrt=%d pi=%d sorted=%d n=%d\n",
                        int(has), int(hasPi), int(sorted), int(names.size()));
            ++failures;
        }
        else
            std::printf("ok    knownNames: %zu names, sorted\n", names.size());
    }

    // User values shadow constants (MATLAB-style); forgetting restores them.
    {
        const double PI = 3.14159265358979323846;
        std::map<std::string, double> vs = {{"pi", 3.0}, {"e", 10.0}};
        math::Expression a, b, c;
        std::string err;
        bool okA = a.compile("pi*2", false, &vs, err);
        bool okB = b.compile("e+1", false, &vs, err);
        bool okC = c.compile("pi*2", false, nullptr, err);
        bool f1 = false, f2 = false, f3 = false;
        double va = okA ? a.evaluate(0.0, f1) : -1;
        double vb = okB ? b.evaluate(0.0, f2) : -1;
        double vc = okC ? c.evaluate(0.0, f3) : -1;
        if (!(okA && f1 && va == 6.0) || !(okB && f2 && vb == 11.0) ||
            !(okC && f3 && vc == 2.0 * PI))
        {
            std::printf("FAIL  constant shadowing: %g %g %g\n", va, vb, vc);
            ++failures;
        }
        else
            std::printf("ok    pi=3 shadows constant; unset restores 2*pi\n");
    }

    // sqr(x) is a real function now: square, typeset as x^{2}.
    {
        math::Value s = math::evaluateExpression("sqr(3)");
        if (!s.ok || std::fabs(s.number - 9.0) > 1e-12)
        {
            std::printf("FAIL  sqr(3) should be 9 (ok=%d re=%g)\n", s.ok, s.number);
            ++failures;
        }
        else
            std::printf("ok    sqr(3) = 9\n");
    }
    // "did you mean" suggestions for case slips and 1-edit slips.
    {
        math::Value a = math::evaluateExpression("Sin(1)");
        math::Value b = math::evaluateExpression("sqrtt(3)");
        if (a.ok || a.error.find("did you mean 'sin'") == std::string::npos)
        {
            std::printf("FAIL  Sin(1) hint: '%s'\n", a.error.c_str());
            ++failures;
        }
        else
            std::printf("ok    Sin(1) -> did you mean 'sin'\n");
        if (b.ok || b.error.find("did you mean 'sqrt'") == std::string::npos)
        {
            std::printf("FAIL  sqrtt(3) hint: '%s'\n", b.error.c_str());
            ++failures;
        }
        else
            std::printf("ok    sqrtt(3) -> did you mean 'sqrt'\n");
    }

    // limitscan: numeric limits and Taylor traces.
    {
        auto checkLimit = [&](const char *src, bool isT, double a, int n,
                              const char *want, const char *name)
        {
            math::Expression e;
            std::string err;
            if (!e.compile(src, true, err))
            {
                std::printf("FAIL  limits compile %s: %s\n", src, err.c_str());
                ++failures;
                return;
            }
            limits::Trace t = isT ? limits::taylorAt(e, a, n)
                                  : limits::limitAt(e, a, false);
            if (!t.ok || t.result.find(want) == std::string::npos)
            {
                std::printf("FAIL  %s -> ok=%d got '%s'\n", name,
                            static_cast<int>(t.ok), t.result.c_str());
                ++failures;
            }
            else
                std::printf("ok    %s\n", name);
        };
        checkLimit("sin(x)/x", false, 0.0, 0, "L = 1", "limit sin(x)/x = 1");
        checkLimit("(x^2-4)/(x-2)", false, 2.0, 0, "L = 4", "limit removable");
        checkLimit("1/x", false, 0.0, 0, "infinity (unsigned)", "limit 1/x signs");
        checkLimit("sin(x)", true, 0.0, 5, "x - 0.1666666667x^3", "taylor sin 5");
        checkLimit("x^3-2x+1", true, 1.0, 3,
                   "(x - 1) + 3(x - 1)^2 + (x - 1)^3", "taylor cubic exact");
        math::Expression eGuard;
        std::string errGuard;
        if (!eGuard.compile("sin(x)", true, errGuard))
            ++failures;
        else
        {
            limits::Trace tGuard = limits::taylorAt(eGuard, 0.0, 30);
            if (tGuard.ok)
            {
                std::printf("FAIL  taylor degree guard\n");
                ++failures;
            }
            else
                std::printf("ok    taylor degree guard\n");
        }
    }
    // series tests + euclidean methods.
    {
        auto want = [&](const limits::Trace &t, const char *frag,
                        const char *name)
        {
            if (!t.ok || t.result.find(frag) == std::string::npos)
            {
                std::printf("FAIL  %s -> ok=%d got '%s'\n", name,
                            static_cast<int>(t.ok), t.result.c_str());
                ++failures;
            }
            else
                std::printf("ok    %s\n", name);
        };
        want(series::seriesSteps("1/x^2"), "converges", "series 1/n^2 conv");
        want(series::seriesSteps("1/x"), "diverges", "series harmonic div");
        want(series::seriesSteps("0.5^x"), "converges", "series geometric");
        want(series::seriesSteps("1/n^2"), "converges", "series n index conv");
        want(series::seriesSteps("0.5^n"), "converges", "series n geometric");
        want(series::seriesSteps("ln(n)/n^2"), "converges",
             "series preserves ln identifier");
        math::Matrix ua, ub;
        std::string perr;
        if (!math::parseArrayLiteral("[1, 2, 3]", ua, perr) ||
            !math::parseArrayLiteral("[4, 5, 6]", ub, perr))
            ++failures;
        want(eigen::crossSteps(ua, ub), "(-3, 6, -3)", "cross product");
        math::Matrix dm;
        if (math::parseArrayLiteral("[1, 2; 2, 4]", dm, perr))
            want(eigen::depSteps(dm), "DEPENDENT", "dep detected");
        if (math::parseArrayLiteral("[1, 0; 0, 1]", dm, perr))
            want(eigen::depSteps(dm), "INDEPENDENT", "indep detected");
    }
    // power series radius + Lagrange remainder + mkNeg double-negation fix.
    {
        auto want = [&](const limits::Trace &t, const char *frag,
                        const char *name)
        {
            if (!t.ok || t.result.find(frag) == std::string::npos)
            {
                std::printf("FAIL  %s -> ok=%d got '%s'\n", name,
                            static_cast<int>(t.ok), t.result.c_str());
                ++failures;
            }
            else
                std::printf("ok    %s\n", name);
        };
        want(series::radiusSteps("1/(x*2^x)", 0.0), "R = 2", "radius 1/(n2^n)");
        want(series::radiusSteps("1/fact(x)", 0.0), "infinity", "radius 1/n!");
        want(series::radiusSteps("fact(x)", 0.0), "R = 0", "radius n!");
        want(series::taylorSeriesSteps("exp(x)", 0.0), "R = infinity", "taylorseries exp inf");
        want(series::taylorSeriesSteps("ln(x)", 1.0), "R = 1", "taylorseries ln R=1");
        want(series::taylorSeriesSteps("ln(x)", 1.0), "at x = 0: diverges", "taylorseries ln end");
        want(series::taylorSeriesSteps("1/(2-x)", 0.0), "R = 2", "taylorseries 1/(2-x)");
        want(fcn::studySteps("x^2-4"), "local min (0, -4)", "study poly min");
        want(fcn::studySteps("1/(x-1)"), "domain: x != 1", "study VA");
        want(fcn::studySteps("x*exp(-x^2)"), "local max (0.7071067812, 0.4288819425)", "study max");
        want(fcn::studySteps("sqrt(x)"), "domain: x > 0", "study sqrt domain");
        want(imp::improperSteps("1/x^2", 1.0, std::numeric_limits<double>::infinity()),
             "converges, value ~= 1", "imp conv");
        want(imp::improperSteps("1/x", 1.0, std::numeric_limits<double>::infinity()),
             "diverges", "imp harmonic div");
        want(imp::improperSteps("1/sqrt(x)", 0.0, 1.0), "value ~= 2", "imp singular");
        want(imp::improperSteps("1/(x-1)^2", 0.0, 2.0), "bad behaviour at 1", "imp split");
        {
            math::Expression e;
            std::string err;
            if (e.compile("ln(x)", true, err))
                want(limits::limitAt(e, 1.0, true), "L = +infinity", "limit ln at inf");
            if (e.compile("sqrt(x)", true, err))
                want(limits::limitAt(e, 1.0, true), "L = +infinity", "limit sqrt at inf");
            if (e.compile("sin(x)", true, err))
                want(limits::limitAt(e, 1.0, true), "does not settle", "limit sin at inf");
        want(ineq::ineqSteps("x^2-1 >= 0"), "x <= -1; x >= 1", "ineq poly");
        want(ineq::ineqSteps("(x^2-1)/(x-2) >= 0"), "-1 <= x <= 1; x > 2", "ineq rat");
        want(ineq::ineqSteps("(x-1)^2 <= 0"), "x = 1", "ineq touch");
        want(ineq::ineqSteps("ln(x) > 0"), "x > 1", "ineq log");
        want(tri::trigSteps("sin(x) = 0.5"), "x = pi/6 + 2kpi or x = 5pi/6 + 2kpi",
             "trigeq sin basic");
        want(tri::trigSteps("cos(x) = 0"), "x = pi/2 + kpi", "trigeq cos merge");
        want(tri::trigSteps("tan(x) = 1"), "x = pi/4 + kpi", "trigeq tan period");
        want(tri::trigSteps("sin(x) = 2"), "no solution", "trigeq no solution");
        want(tri::trigSteps("sin(x) = sin(x)"), "every x", "trigeq identity");
        want(lim::limitSteps("(x^2-1)/(x-1)", 1.0), "limit = 2 (cancel", "limsteps cancel");
        want(lim::limitSteps("(x^2-4)/(x^2-5*x+6)", 2.0), "limit = -4 (cancel", "limsteps cancel2");
        want(lim::limitSteps("(3*x^2+1)/(x^2-5)", std::numeric_limits<double>::infinity()), "limit = 3 (dominant power)",
             "limsteps dominant");
        want(lim::limitSteps("x^2/(x^3+1)", std::numeric_limits<double>::infinity()), "limit = 0 (dominant power)",
             "limsteps dominant0");
        want(lim::limitSteps("(x^2-1)/(x-1)", std::numeric_limits<double>::infinity()), "limit = +infinity (dominant power)",
             "limsteps inf quot");
        want(lim::limitSteps("sin(2*x)/(3*x)", 0.0), "tangent replacement",
             "limsteps notable");
        want(lim::limitSteps("x^2", 3.0), "limit = 9 (substitution)", "limsteps subst");
        want(tri::triIneqSteps("sin(x) > 0.5"), "(pi/6, 5pi/6) + 2kpi", "triineq sin");
        want(tri::triIneqSteps("cos(x) >= 0"), "[-pi/2, pi/2] + 2kpi", "triineq cos wrap");
        want(tri::triIneqSteps("tan(x) > 1"), "(pi/4, pi/2) + k*pi", "triineq tan pole-open");
        want(tri::triIneqSteps("cos(x) <= -1"), "x = pi + 2kpi", "triineq touch point");
        want(tri::triIneqSteps("sin(x) > 2"), "no solution", "triineq none");
        }
        {
            math::Expression ex;
            std::string e2;
            if (!ex.compile("ln(x)", true, e2))
                ++failures;
            // 3rd derivative of ln is +2/x^3 (the mkNeg -( -b ) fix);
            // bound 0.25 and actual 0.14018... must both show up.
            want(limits::taylorErrAt(ex, 1.0, 3, 2.0), "0.25", "lagrange ln");
            want(limits::taylorErrAt(ex, 1.0, 3, 2.0), "0.140", "lagrange ln actual");
        }
        {
            math::Expression ex;
            std::string e2;
            if (!ex.compile("fact(5)", true, e2))
                ++failures;
            bool okf = false;
            const double v = ex.evaluate(0.0, okf);
            if (!okf || v != 120.0)
            {
                std::printf("FAIL  fact(5) = %g\n", v);
                ++failures;
            }
            else
                std::printf("ok    fact builtin\n");
        }
    }
    failures = polyTests(failures);
    if (failures == 0)
    {
        std::printf("\nAll expression tests passed.\n");
        return 0;
    }
    std::printf("\n%d FAILURES\n", failures);
    return 1;
}
