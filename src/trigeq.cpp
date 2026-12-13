#include "trigeq.h"
#include "expression.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <vector>

namespace tri
{
using limits::Trace;

static const double PI = 3.14159265358979323846;

// plain "pi/6", "-5pi/6", "2pi" for console text
static std::string piPlain(double r)
{
    if (std::fabs(r) < 1e-9)
        return "0";
    const double q = r / PI;
    for (int n : {1, 2, 3, 4, 6, 8, 12})
    {
        const double k = q * n;
        const double kr = std::nearbyint(k);
        if (kr != 0.0 && std::fabs(k - kr) < 1e-7)
        {
            long long num = (long long)kr, den = n;
            long long g = std::gcd(std::llabs(num), (long long)den);
            num /= g;
            den /= g;
            const std::string sgn = num < 0 ? "-" : "";
            const long long a = std::llabs(num);
            const std::string top = a == 1 ? "pi" : std::to_string(a) + "pi";
            return den == 1 ? sgn + top : sgn + top + "/" + std::to_string(den);
        }
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.9g", r);
    return buf;
}

// LaTeX: 2pi -> 2\pi ; pi/6 -> \dfrac{\pi}{6} ; -5pi/6 -> -\dfrac{5\pi}{6}
static std::string piTex(double r)
{
    if (std::fabs(r) < 1e-9)
        return "0";
    const double q = r / PI;
    for (int n : {1, 2, 3, 4, 6, 8, 12})
    {
        const double k = q * n;
        const double kr = std::nearbyint(k);
        if (kr != 0.0 && std::fabs(k - kr) < 1e-7)
        {
            long long num = (long long)kr, den = n;
            long long g = std::gcd(std::llabs(num), (long long)den);
            num /= g;
            den /= g;
            const std::string sgn = num < 0 ? "-" : "";
            const long long a = std::llabs(num);
            const std::string top = a == 1 ? "\\pi" : std::to_string(a) + "\\pi";
            if (den == 1)
                return sgn + top;
            return sgn + "\\dfrac{" + top + "}{" + std::to_string(den) + "}";
        }
    }
    return math::formatNumber(r);
}

Trace trigSteps(const std::string &src)
{
    Trace T;
    const size_t p = src.find('=');
    if (p == std::string::npos)
    {
        T.error = "need an equation with = (e.g. sin(2*x+1) = 0.5)";
        return T;
    }
    math::Expression f;
    std::string err;
    const std::string fsrc = "(" + src.substr(0, p) + ")-(" + src.substr(p + 1) + ")";
    if (!f.compile(fsrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    T.steps.push_back(
        { "zeros of f(x) = (" + src.substr(0, p) + ") - (" + src.substr(p + 1) +
              ") solve the equation",
          "f(x) = \\left(" + f.toLatex() + "\\right) = 0" });
    auto fn = [&](double x) -> double
    {
        bool ok = false;
        const double v = f.evaluate(x, ok);
        if (!ok || !std::isfinite(v))
            return std::numeric_limits<double>::quiet_NaN();
        return v;
    };

    // identity / never-zero constant quick checks on samples
    {
        bool allZero = true, allSame = true;
        double v0 = fn(-5.0);
        for (int i = 0; i < 20; ++i)
        {
            const double v = fn(-5.0 + 10.0 * i / 19.0);
            if (!std::isfinite(v) || std::fabs(v) > 1e-9)
                allZero = false;
            if (!std::isfinite(v) || !std::isfinite(v0) || std::fabs(v - v0) > 1e-9)
                allSame = false;
        }
        if (allZero)
        {
            T.ok = true;
            T.result = "every x (both sides are the same function)";
            T.resultTex = "x \\in \\mathbb{R}";
            return T;
        }
        (void)allSame;
    }

    // ---- fundamental period: smallest pi*t/12, t = 1..120, matching on tests
    double period = 0.0;
    int tPeriod = 0;
    for (int t = 1; t <= 120 && period == 0.0; ++t)
    {
        const double cand = PI * t / 12.0;
        bool ok = true;
        double scale = 0.0;
        for (int i = 0; i < 40; ++i)
        {
            const double x = -5.0 + 10.0 * i / 39.0;
            const double a = fn(x), b = fn(x + cand);
            if (!std::isfinite(a) || !std::isfinite(b))
                continue;
            scale = std::max(scale, std::fabs(a));
            if (std::fabs(a - b) > 1e-7 * std::max(1.0, scale))
            {
                ok = false;
                break;
            }
        }
        if (ok && scale > 1e-9)
        {
            period = cand;
            tPeriod = t;
        }
    }
    if (period == 0.0)
    {
        // aperiodic: solve on a window and be honest about the range
        period = 20.0;
        T.steps.push_back(
            { "f has no period found in pi/12 steps up to 10pi: solving only on "
              "-10 < x < 10",
              "\\text{window } -10 < x < 10" });
    }
    else
    {
        T.steps.push_back({ "period: f(x + " + piPlain(period) +
                                ") = f(x) for all test points",
                            "T = " + piTex(period) });
    }

    // ---- zeros of one period window [base, base+period)
    const double base = period == 20.0 ? -10.0 : 0.0;
    const int N = 4000;
    std::vector<double> roots;
    double prev = fn(base);
    for (int i = 1; i <= N; ++i)
    {
        const double x = base + period * i / N;
        const double v = fn(x);
        if (std::isfinite(prev) && std::isfinite(v))
        {
            if (v == 0.0)
                roots.push_back(x);
            if ((prev > 0) != (v > 0) && v != 0.0)
            {
                double a = base + period * (i - 1) / N, b = x;
                const double s0 = prev;
                for (int it = 0; it < 60; ++it)
                {
                    const double m = 0.5 * (a + b);
                    const double vm = fn(m);
                    if (!std::isfinite(vm))
                        break;
                    if ((vm > 0) == (s0 > 0))
                        a = m;
                    else
                        b = m;
                }
                const double r = 0.5 * (a + b);
                // reject pole crossings: sign flip through huge values
                if (std::fabs(fn(r)) < 1e-6)
                    roots.push_back(r);
            }
        }
        prev = v;
    }
    std::vector<double> uniq;
    for (double r : roots)
    {
        bool dup = false;
        for (double u : uniq)
            if (std::fabs(r - u) < 1e-5 ||
                std::fabs(std::fabs(r - u) - period) < 1e-5)
                dup = true;
        if (!dup)
            uniq.push_back(r);
    }
    std::sort(uniq.begin(), uniq.end());

    if (uniq.empty())
    {
        T.ok = true;
        const std::string why =
            tPeriod ? "0 zeros inside one period" : "0 zeros in the window";
        T.result = "no solution (" + why + ")";
        T.resultTex = "\\emptyset";
        return T;
    }
    {
        std::string s = tPeriod ? "zeros in one period: " : "zeros in the window: ";
        std::string sx;
        for (size_t i = 0; i < uniq.size(); ++i)
        {
            if (i)
            {
                s += ", ";
                sx += ",\\; ";
            }
            s += "x = " + piPlain(uniq[i]);
            sx += "x = " + piTex(uniq[i]);
        }
        T.steps.push_back({ s, sx });
    }

    // ---- families: evenly spaced zeros (with wrap) collapse to step d
    double step = period;
    if (tPeriod && uniq.size() >= 2)
    {
        bool even = true;
        const double d0 = uniq[1] - uniq[0];
        for (size_t i = 1; i < uniq.size(); ++i)
            if (std::fabs((uniq[i] - uniq[i - 1]) - d0) > 1e-6)
                even = false;
        if (std::fabs((uniq[0] + period - uniq.back()) - d0) > 1e-6)
            even = false;
        if (even && d0 > 1e-9)
            step = d0;
    }
    std::vector<double> bases;
    if (tPeriod && step < period - 1e-9)
        bases = { uniq[0] };
    else
        bases = uniq;
    if (step != period)
        T.steps.push_back(
            { "zeros are evenly spaced by " + piPlain(step) +
                  ": one family with step " + piPlain(step),
              "\\text{spacing } " + piTex(step) });

    std::string ans, ansTex;
    for (size_t i = 0; i < bases.size(); ++i)
    {
        const double b = bases[i];
        if (i)
        {
            ans += " or ";
            ansTex += " \\text{ or } ";
        }
        if (!tPeriod)
        {
            ans += "x = " + piPlain(b);
            ansTex += "x = " + piTex(b);
            continue;
        }
        std::string kb, kbTex;
        if (std::fabs(step - 2 * PI) < 1e-9)
        {
            kb = "2kpi";
            kbTex = "2k\\pi";
        }
        else if (std::fabs(step - PI) < 1e-9)
        {
            kb = "kpi";
            kbTex = "k\\pi";
        }
        else
        {
            kb = "k*" + piPlain(step);
            kbTex = "k \\cdot " + piTex(step);
        }
        ans += "x = " + piPlain(b) + " + " + kb;
        ansTex += "x = " + piTex(b) + " + " + kbTex;
    }
    T.ok = true;
    if (tPeriod)
    {
        T.result = ans + ", k any integer";
        T.resultTex = ansTex + ", \\; k \\in \\mathbb{Z}";
    }
    else
    {
        T.result = ans + " (only the window -10 < x < 10 was checked)";
        T.resultTex = ansTex;
    }
    return T;
}

}  // namespace tri
