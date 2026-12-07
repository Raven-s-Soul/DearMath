// Headless unit tests for the expression engine (no ImGui dependency).
// Run through ctest, or directly: ./test_expression

#include "../src/expression.h"
#include "../src/vars.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

namespace
{

int failures = 0;

bool closeTo(double got, double want)
{
    if (got == want) // handles inf == inf
        return true;
    return std::fabs(got - want) <= 1e-9 * std::fmax(1.0, std::fabs(want));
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

    // Domain results are IEEE: sqrt(-1) is nan, 1/0 is inf (no parse error).
    {
        math::Value v = math::evaluateExpression("sqrt(-1)");
        if (!v.ok || !std::isnan(v.number))
        {
            std::printf("FAIL  sqrt(-1) expected nan value, ok=%d\n", int(v.ok));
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

    // formatNumber basics.
    if (math::formatNumber(2.0) != "2" || math::formatNumber(0.5) != "0.5")
    {
        std::printf("FAIL  formatNumber: '%s' / '%s'\n",
                    math::formatNumber(2.0).c_str(), math::formatNumber(0.5).c_str());
        ++failures;
    }

    if (failures == 0)
    {
        std::printf("\nAll expression tests passed.\n");
        return 0;
    }
    std::printf("\n%d FAILURES\n", failures);
    return 1;
}
