// limsteps.cpp - limits by the methods students actually use, traced.
// Direct substitution -> factor & cancel (0/0 rational) -> dominant
// power at infinity -> notable sin/tan limits -> honest numeric probe.
#include "limsteps.h"
#include "expression.h"
#include "poly.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace lim
{
using limits::Trace;

static double evalSrc(const std::string &s, double x, bool &ok)
{
    math::Expression e;
    std::string err;
    if (!e.compile(s, true, err))
    {
        ok = false;
        return 0.0;
    }
    return e.evaluate(x, ok);
}

// ascending coeffs -> value at x (Horner)
static double polyAt(const std::vector<double> &c, double x)
{
    double v = 0.0;
    for (size_t i = c.size(); i-- > 0;)
        v = v * x + c[i];
    return v;
}

// synthetic division by (x - r); returns quotient coeffs
static std::vector<double> deflate(const std::vector<double> &c, double r)
{
    const size_t n = c.size();
    std::vector<double> q(n - 1, 0.0);
    q[n - 2] = c[n - 1];
    for (size_t i = n - 2; i-- > 0;)
        q[i] = c[i + 1] + r * q[i + 1];
    return q;
}

static std::string numStr(double v) { return math::formatNumber(v); }

Trace limitSteps(const std::string &src, double point)
{
    Trace T;
    const bool atInf = std::isinf(point);
    const std::string at = atInf ? (point > 0 ? "+infinity" : "-infinity")
                                 : numStr(point);
    math::Expression e;
    std::string err;
    if (!e.compile(src, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    T.steps.push_back({ "limit of f(x) as x -> " + at,
                        "\\lim_{x \\to " + std::string(atInf ? (point > 0 ? "+\\infty" : "-\\infty")
                                                             : numStr(point)) +
                            "} " + e.toLatex() });

    // ---- 1) direct substitution (continuous at the point)
    if (!atInf)
    {
        bool ok = false;
        const double v = e.evaluate(point, ok);
        if (ok && std::isfinite(v))
        {
            T.ok = true;
            T.steps.push_back({ "f is defined at x = " + at +
                                    ": direct substitution",
                                "\\text{substitute } x = " + numStr(point) });
            T.result = "limit = " + numStr(v) + " (substitution)";
            T.resultTex = "L = " + numStr(v);
            return T;
        }
    }

    // ---- 2) quotient handling
    std::string numSrc, denSrc;
    if (e.quotientParts(numSrc, denSrc))
    {
        std::vector<double> nc, dc;
        int nd = 0, dd = 0;
        std::string perr;
        const bool np = poly::coefficients(numSrc, nc, nd, perr);
        const bool dp = poly::coefficients(denSrc, dc, dd, perr);
        if (np && dp)
        {
            if (atInf)
            {
                // dominant power: divide top and bottom by x^max
                const int n = nd, m = dd;
                const double ln = nc[nd], ld = dc[dd];
                T.steps.push_back({ "x -> " + at + ": keep the dominant power",
                                    "\\text{deg num} = " + std::to_string(n) +
                                        ",\\; \\text{deg den} = " + std::to_string(m) });
                if (n < m)
                {
                    T.ok = true;
                    T.steps.push_back({ "denominator grows faster (x^" + std::to_string(m) +
                                            " over x^" + std::to_string(n) + ")",
                                        "\\dfrac{a_n x^{" + std::to_string(n) +
                                            "}}{b_m x^{" + std::to_string(m) + "}} \\to 0" });
                    T.result = "limit = 0 (dominant power)";
                    T.resultTex = "L = 0";
                    return T;
                }
                if (n == m)
                {
                    const double L = ln / ld;
                    T.steps.push_back({ "same degree: ratio of leading coefficients " +
                                            numStr(ln) + " / " + numStr(ld),
                                        "L = \\dfrac{" + numStr(ln) + "}{" + numStr(ld) + "}" });
                    T.ok = true;
                    T.result = "limit = " + numStr(L) + " (dominant power)";
                    T.resultTex = "L = " + numStr(L);
                    return T;
                }
                // n > m: infinity with a sign
                double sign = ln / ld;
                if (point < 0.0 && (n - m) % 2)
                    sign = -sign;
                T.steps.push_back({ "numerator dominates: |f| -> infinity; sign from " +
                                        numStr(sign) + " x^" + std::to_string(n - m),
                                    "\\text{sign } " + numStr(sign) });
                T.ok = true;
                T.result = std::string("limit = ") +
                           (sign > 0 ? "+infinity" : "-infinity") +
                           " (dominant power)";
                T.resultTex = "L = " + std::string(sign > 0 ? "+\\infty" : "-\\infty");
                return T;
            }

            // finite point: 0/0 -> factor and cancel (x - a)
            double na = polyAt(nc, point), da = polyAt(dc, point);
            if (std::fabs(na) < 1e-9 && std::fabs(da) < 1e-9)
            {
                T.steps.push_back({ "0/0 form: both top and bottom vanish at x = " + at,
                                    "\\dfrac{0}{0} \\text{ form}" });
                int k = 0;
                while (std::fabs(polyAt(nc, point)) < 1e-9 &&
                       std::fabs(polyAt(dc, point)) < 1e-9 && nc.size() > 1 && dc.size() > 1)
                {
                    nc = deflate(nc, point);
                    dc = deflate(dc, point);
                    ++k;
                    T.steps.push_back({ "cancel (x - " + at + "), round " + std::to_string(k) +
                                            ": new bottom at x = " + at + " is " +
                                            numStr(polyAt(dc, point)),
                                        "\\dfrac{p_k(x)}{q_k(x)} = \\dfrac{p_{k-1}(x)}{q_{k-1}(x)} "
                                        "\\div (x - " + numStr(point) + ")" });
                }
                const double da2 = polyAt(dc, point);
                if (std::fabs(da2) >= 1e-12)
                {
                    const double L = polyAt(nc, point) / da2;
                    T.ok = true;
                    T.steps.push_back({ "denominator is no longer zero: substitute",
                                        "L = \\dfrac{" + numStr(polyAt(nc, point)) + "}{" +
                                            numStr(da2) + "}" });
                    T.result = "limit = " + numStr(L) + " (cancel " + std::to_string(k) +
                               " common factor" + (k > 1 ? "s" : "") + ")";
                    T.resultTex = "L = " + numStr(L);
                    return T;
                }
                T.steps.push_back({ "after cancelling common factors the bottom is still 0:"
                                    " the quotient blows up",
                                    "\\dfrac{p(x)}{0}" });
                // numeric probe decides +/-inf or DNE
                const limits::Trace N = limits::limitAt(e, point, false);
                T.ok = N.ok;
                T.result = N.result;
                T.resultTex = N.resultTex;
                for (const auto &s : N.steps)
                    T.steps.push_back(s);
                return T;
            }
            // 0/const or const/0: substitution handled; pole case:
            if (std::fabs(da) < 1e-9)
            {
                const limits::Trace N = limits::limitAt(e, point, false);
                T.ok = N.ok;
                T.steps.push_back({ "denominator is 0 at x = " + at + ": pole, check sides",
                                    "\\text{pole at } x = " + numStr(point) });
                for (const auto &s : N.steps)
                    T.steps.push_back(s);
                T.result = N.result;
                T.resultTex = N.resultTex;
                return T;
            }
        }

        // ---- notable limits: sin(u)/d and tan(u)/d with u(a) = 0, d(a) = 0
        if (!atInf)
        {
            math::Expression nu;
            std::string e2;
            if (nu.compile(numSrc, true, e2))
            {
                bool oku = false;
                const double u0 = evalSrc(numSrc, point, oku);
                bool okd = false;
                const double d0 = evalSrc(denSrc, point, okd);
                if (oku && okd && std::fabs(u0) < 1e-9 && std::fabs(d0) < 1e-9)
                {
                    // u and d both linear near a? probe slopes numerically:
                    const double h = 1e-5;
                    bool o1 = false, o2 = false, o3 = false, o4 = false;
                    const double up = (evalSrc(numSrc, point + h, o1) -
                                       evalSrc(numSrc, point - h, o2)) /
                                      (2 * h);
                    const double dp = (evalSrc(denSrc, point + h, o3) -
                                       evalSrc(denSrc, point - h, o4)) /
                                      (2 * h);
                    if ((o1 && o2 && o3 && o4) && std::fabs(dp) > 1e-9 &&
                        std::fabs(up) < 1e6)
                    {
                        math::Expression dn;
                        if (dn.compile(numSrc, true, e2))
                        {
                            math::Expression d2 = dn.differentiate(e2);
                            const std::string du = d2.isValid() ? d2.sourceText() : "";
                            bool okdu = false;
                            const double duv = du.empty()
                                                   ? up
                                                   : evalSrc(du, point, okdu);
                            const double useVal = (!du.empty() && okdu) ? duv : up;
                            const double L = useVal / dp;
                            T.ok = true;
                            T.steps.push_back({ "u -> 0 with nonzero slope: replace u by its "
                                                    "tangent u ~ u'(a)(x-a) (notable sin/tan shape)",
                                                "u \\sim u'(a)(x-a)" });
                            T.steps.push_back({ "u'(a) = " + numStr(useVal) + ", bottom slope = " +
                                                    numStr(dp),
                                                "L = \\dfrac{" + numStr(useVal) + "}{" +
                                                    numStr(dp) + "}" });
                            T.result = "limit = " + numStr(L) +
                                       " (tangent replacement u ~ u'(a)(x-a))";
                            T.resultTex = "L = " + numStr(L);
                            return T;
                        }
                    }
                }
            }
        }
    }

    // ---- 3) honest fallback: numeric probe, no fake algebra
    const limits::Trace N = limits::limitAt(e, point, atInf);
    T.steps.push_back({ "no hand-form pattern matched (factor/cancel, dominant power, "
                        "notable limit): numeric probe only",
                        "\\text{numeric probe}" });
    for (const auto &s : N.steps)
        T.steps.push_back(s);
    T.ok = N.ok;
    T.result = N.result;
    T.resultTex = N.resultTex;
    return T;
}

}  // namespace lim
