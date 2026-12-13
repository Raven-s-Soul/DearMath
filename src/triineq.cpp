// triineq.cpp - trigonometric INEQUALITIES by period + sign table:
//   sin(x) > 0.5  ->  pi/6 + 2kpi < x < 5pi/6 + 2kpi
// Same student pipeline as :ineq (zeros, test points) but restricted to
// one period and then translated by k * period.
#include "triineq.h"
#include "expression.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numeric>
#include <vector>

namespace tri
{
using limits::Trace;

static const double PI = 3.14159265358979323846;

// reuse the pi-snapping printers from trigeq via duplicated tiny helpers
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

static std::string numStr(double v) { return math::formatNumber(v); }

Trace triIneqSteps(const std::string &src)
{
    Trace T;
    // ---- split the relation
    std::string rel;
    size_t pos = std::string::npos;
    for (const char *cand : {">=", "<=", ">", "<"})
    {
        const size_t p = src.find(cand);
        if (p != std::string::npos && (pos == std::string::npos || p < pos))
        {
            pos = p;
            rel = cand;
        }
        else if (p != std::string::npos && p == pos && std::string(cand).size() > rel.size())
            rel = cand;
    }
    if (rel.empty())
    {
        T.error = "need a relation with >, <, >= or <= (e.g. sin(x) > 0.5)";
        return T;
    }
    const std::string lhs = src.substr(0, pos);
    const std::string rhs = src.substr(pos + rel.size());
    const bool nonStrict = rel.size() == 2;
    const bool wantPos = (rel[0] == '>');

    math::Expression f;
    std::string err;
    const std::string fsrc = "(" + lhs + ")-(" + rhs + ")";
    if (!f.compile(fsrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    T.steps.push_back({ "rewrite as f(x) " + rel + " 0 with f(x) = (" + lhs +
                            ") - (" + rhs + ")",
                        "f(x) = \\left(" + f.toLatex() + "\\right) " +
                            (nonStrict ? (wantPos ? "\\ge" : "\\le") : (wantPos ? ">" : "<")) +
                            " 0" });
    auto fn = [&](double x) -> double
    {
        bool ok = false;
        const double v = f.evaluate(x, ok);
        if (!ok || !std::isfinite(v))
            return std::numeric_limits<double>::quiet_NaN();
        return v;
    };

    // ---- fundamental period
    double period = 0.0;
    bool periodic = false;
    for (int t = 1; t <= 120 && !periodic; ++t)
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
            periodic = true;
        }
    }
    if (!periodic)
    {
        T.steps.push_back({ "f has no period found (up to 10pi): sign table on the "
                            "window -10 < x < 10 only",
                            "\\text{window } -10 < x < 10" });
        period = 20.0;
    }
    else
    {
        T.steps.push_back({ "period " + piPlain(period) +
                                ": solve one period, translate by k*" + piPlain(period),
                            "T = " + piTex(period) });
    }

    // ---- zeros (and domain edges) in one period window
    const double base = periodic ? 0.0 : -10.0;
    const int N = 4000;
    std::vector<double> marks = { base };
    double prev = fn(base);
    for (int i = 1; i <= N; ++i)
    {
        const double x = base + period * i / N;
        const double v = fn(x);
        if (std::isfinite(prev) && std::isfinite(v))
        {
            if (v == 0.0)
                marks.push_back(x);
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
                marks.push_back(0.5 * (a + b));
            }
        }
        else if ((std::isfinite(prev) != std::isfinite(v)))
        {
            marks.push_back(base + period * (i - 0.5) / N); // domain/pole edge
        }
        prev = v;
    }
    marks.push_back(base + period);  // close the last interval of the window
    std::sort(marks.begin(), marks.end());
    marks.erase(std::unique(marks.begin(), marks.end(),
                            [](double a, double b) { return std::fabs(a - b) < 1e-5; }),
                marks.end());

    // ---- test each interval, keep the ones matching the relation
    struct Piece { double lo, hi; bool loZero, hiZero; };
    std::vector<Piece> keep;
    for (size_t i = 0; i + 1 < marks.size(); ++i)
    {
        const double lo = marks[i], hi = marks[i + 1];
        if (hi - lo < 1e-9)
            continue;
        const double mid = 0.5 * (lo + hi);
        const double vm = fn(mid);
        const bool defined = std::isfinite(vm);
        const bool good = defined && ((wantPos && vm > 0) || (!wantPos && vm < 0));
        // also keep the zero endpoints if the relation is non-strict
        const bool loZ = std::isfinite(fn(lo)) && std::fabs(fn(lo)) < 1e-7;
        const bool hiZ = std::isfinite(fn(hi)) && std::fabs(fn(hi)) < 1e-7;
        if (good)
            keep.push_back({ lo, hi, loZ && nonStrict, hiZ && nonStrict });
        else if (nonStrict && loZ && hiZ && hi - lo < 1e-6)
            keep.push_back({ lo, hi, true, true }); // isolated zero point
    }
    // zeros alone where the relation only touches (sin(x) >= 0 style tangency)
    if (keep.empty())
    {
        std::vector<double> touch;
        for (size_t i = 1; i + 1 < marks.size(); ++i)
        {
            const double z = marks[i];
            if (!std::isfinite(fn(z)) || std::fabs(fn(z)) > 1e-7)
                continue;
            const double vl = fn(z - 1e-4), vr = fn(z + 1e-4);
            if (nonStrict && std::isfinite(vl) && std::isfinite(vr) &&
                ((wantPos && vl >= -1e-7 && vr >= -1e-7) ||
                 (!wantPos && vl <= 1e-7 && vr <= 1e-7)))
                touch.push_back(z);
        }
        if (!touch.empty())
        {
            std::string ans;
            for (double z : touch)
                ans += (ans.empty() ? "" : " or ") + std::string("x = ") +
                       (periodic ? piPlain(z) + " + " + (period == 2 * PI ? "2kpi"
                                                       : "k*" + piPlain(period))
                                 : piPlain(z));
            T.ok = true;
            T.result = ans + (periodic ? ", k any integer" :
                              " (window -10 < x < 10 only)");
            std::string ansTex;
            for (double z : touch)
                ansTex += (ansTex.empty() ? std::string("") : std::string(" \\text{ or } ")) +
                          "x = " +
                          (periodic ? piTex(z) + " + " + (period == 2 * PI ? "2k\\pi"
                                                          : "k \\cdot " + piTex(period))
                                    : piTex(z));
            T.resultTex = ansTex + (periodic ? ", \\; k \\in \\mathbb{Z}" : "");
            T.steps.push_back({ "the curve only touches the axis there: isolated points",
                                "\\text{touch points only}" });
            return T;
        }
    }

    if (keep.empty())
    {
        T.ok = true;
        T.result = "no solution (f never has the required sign)";
        T.resultTex = "\\emptyset";
        return T;
    }

    // ---- merge touching kept pieces (should mostly already be maximal)
    std::vector<Piece> merged;
    for (const auto &p : keep)
    {
        if (!merged.empty() && std::fabs(p.lo - merged.back().hi) < 1e-9 &&
            (merged.back().hiZero || p.loZero))
        {
            merged.back().hi = p.hi;
            merged.back().hiZero = p.hiZero;
            continue;
        }
        merged.push_back(p);
    }

    // if BOTH the first and last interval are kept, they are really one
    // interval crossing the period boundary: fold the last one left by T.
    // cos(x) >= 0 on [0,2pi): (0,pi/2] + [3pi/2,2pi) -> [-pi/2, pi/2].
    if (periodic && merged.size() >= 2)
    {
        const Piece &fr = merged.front();
        const Piece &bk = merged.back();
        if (std::fabs(fr.lo - base) < 1e-9 && std::fabs(bk.hi - (base + period)) < 1e-9)
        {
            Piece m2;
            m2.lo = bk.lo - period;
            m2.hi = fr.hi;
            m2.loZero = bk.loZero;
            m2.hiZero = fr.hiZero;
            std::vector<Piece> nm;
            nm.push_back(m2);
            nm.insert(nm.end(), merged.begin() + 1, merged.end() - 1);
            merged = nm;
            T.steps.push_back({ "the two pieces at the window edges join across "
                                    "the period boundary: one family",
                                "\text{wrap-around merge}" });
        }
    }

    // trace rows
    for (const auto &p : merged)
    {
        const double mid = 0.5 * (p.lo + p.hi);
        const double vm = fn(mid);
        T.steps.push_back({ "where " + piPlain(p.lo) + " < x < " + piPlain(p.hi) +
                                ": f(" + numStr(mid) + ") = " + numStr(vm) + " matches",
                            "\\text{on } (" + piTex(p.lo) + ",\\, " + piTex(p.hi) +
                                "):\\; f(" + numStr(mid) + ") = " + numStr(vm) });
    }

    std::string ans, ansTex;
    for (const auto &p : merged)
    {
        if (!ans.empty())
        {
            ans += " or ";
            ansTex += " \\text{ or } ";
        }
        const std::string shift = periodic
            ? (period == 2 * PI ? " + 2kpi" : " + k*" + piPlain(period))
            : "";
        const std::string shiftTex = periodic
            ? (std::fabs(period - 2 * PI) < 1e-9 ? " + 2k\\pi"
                                                 : " + k \\cdot " + piTex(period))
            : "";
        ans += (p.loZero ? "[" : "(") + piPlain(p.lo) + ", " + piPlain(p.hi) +
               (p.hiZero ? "]" : ")") + shift;
        ansTex += (p.loZero ? "[" : "(") + piTex(p.lo) + ",\\, " + piTex(p.hi) +
                  (p.hiZero ? "]" : ")") + shiftTex;
    }
    T.ok = true;
    T.result = ans + (periodic ? "  (k any integer)" :
                                "  (only the window -10 < x < 10 was checked)");
    T.resultTex = ansTex + (periodic ? ", \\; k \\in \\mathbb{Z}" : "");
    return T;
}

}  // namespace tri
