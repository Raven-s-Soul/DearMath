// limitscan.cpp - implementation.
#include "limitscan.h"

#include <cmath>
#include <memory>

namespace limits {

namespace {

const char *POW10[] = { "10^{-2}", "10^{-3}", "10^{-4}", "10^{-5}",
                        "10^{-6}", "10^{-7}", "10^{-8}", "10^{-9}" };

std::string D(double v) { return math::formatNumber(v); }

// Classify where f heads: 0 finite, 1 +inf, -1 -inf, 2 oscillating/none.
int head(const double v[8], bool nanAny)
{
    if (nanAny)
        return 2;
    double last = v[7], prev = v[6];
    if (std::fabs(last) > 1e8 && (last > 0) == (prev > 0))
        return last > 0 ? 1 : -1;
    if (std::fabs(last - prev) >
        1e-4 * std::max(1.0, std::fabs(last)))
        return 2;
    return 0;
}

} // namespace

Trace limitAt(const math::Expression &e, double a, bool atInfinity)
{
    Trace T;
    const double sgn = atInfinity && a < 0 ? -1.0 : 1.0;
    double fr[8], fl[8];
    bool bad = false;
    for (int k = 0; k < 8; ++k)
    {
        const double h = std::pow(10.0, -(k + 2));
        const double xr = atInfinity ? sgn / h : a + h;
        const double xl = atInfinity ? xr : a - h;
        bool ok1 = false, ok2 = false;
        fr[k] = e.evaluate(xr, ok1);
        fl[k] = e.evaluate(xl, ok2);
        if (!ok1 || !ok2 || !std::isfinite(fr[k]) || !std::isfinite(fl[k]))
        {
            // infinite value is meaningful; NaN is not
            if (!ok1 || !ok2 || std::isnan(fr[k]) || std::isnan(fl[k]))
            {
                fr[k] = fl[k] = std::nan("");
                bad = true;
                break;
            }
            fr[k] = fr[k] > 0 ? 1e300 : -1e300;
            fl[k] = fl[k] > 0 ? 1e300 : -1e300;
        }
    }
    if (bad)
    {
        T.error = "function undefined near the point";
        return T;
    }
    const std::string where = atInfinity
        ? (sgn > 0 ? "x -> +infinity" : "x -> -infinity")
        : "x -> " + D(a);
    const std::string whereTex = atInfinity
        ? (sgn > 0 ? "x \\to +\\infty" : "x \\to -\\infty")
        : "x \\to " + D(a);
    for (int k = 0; k < 8; ++k)
    {
        T.steps.push_back(
            { "h = 1e-" + std::to_string(k + 2) + ":  f(left) = " +
                  D(fl[k]) + ",  f(right) = " + D(fr[k]),
              "h = " + std::string(POW10[k]) + ":\\; f^- = " + D(fl[k]) +
                  ",\\; f^+ = " + D(fr[k]) });
    }
    const int hr = head(fr, false), hl = head(fl, false);
    auto word = [](int h) -> std::string {
        return h == 1 ? "+infinity" : h == -1 ? "-infinity"
                                              : "does not settle";
    };
    if (hr == 0 && hl == 0 &&
        std::fabs(fr[7] - fl[7]) <
            1e-5 * std::max(1.0, std::fabs(fr[7])))
    {
        double L = (fr[7] + fl[7]) / 2.0;
        if (std::fabs(L) < 1e-8)
            L = 0.0; // anything this small is zero at display precision
        T.ok = true;
        T.result = where + ":  L = " + D(L);
        T.resultTex = "\\lim_{" + whereTex + "} " + e.toLatex() + " = " + D(L);
        T.steps.push_back(
            { "both sides agree -> the limit exists",
              "f^- \\approx f^+ \\Rightarrow \\text{the limit exists}" });
        return T;
    }
    if (hr != 2 && hl != 2 && hr == hl)
    {
        T.ok = true;
        T.result = where + ":  L = " + word(hr);
        T.resultTex = "\\lim_{" + whereTex + "} " + e.toLatex() + " = " +
                      (hr == 1 ? "+\\infty" : "-\\infty");
        return T;
    }
    T.ok = true; // a negative answer is still an answer
    T.result = where + ":  right " + word(hr) + ", left " + word(hl) +
               (hr == 1 && hl == -1 ? " -> limit = infinity (unsigned)"
                                    : " -> two-sided limit does NOT exist");
    if (hr == 1 && hl == -1)
    {
        T.resultTex = "\\lim_{" + whereTex + "} " + e.toLatex() + " = \\infty";
        T.steps.push_back({ "sides diverge with opposite signs: +inf / -inf",
                            "f^+ \\to +\\infty,\\; f^- \\to -\\infty" });
        return T;
    }
    T.resultTex = "\\lim_{" + whereTex + "} " + e.toLatex() +
                      " \\text{ does not exist}";
    T.steps.push_back(
        { "one-sided limits differ: right = " + word(hr) +
              ", left = " + word(hl),
          "f^+ \\to " + std::string(hr == 1 ? "+\\infty" : hr == -1 ? "-\\infty" : "?") +
              ",\\; f^- \\to " +
              std::string(hl == 1 ? "+\\infty" : hl == -1 ? "-\\infty" : "?") });
    return T;
}

Trace taylorAt(const math::Expression &e, double x0, int n)
{
    Trace T;
    if (n < 0 || n > 12)
    {
        T.error = "degree must be 0..12";
        return T;
    }
    std::unique_ptr<math::Expression> cur;
    double fact = 1.0;
    std::vector<double> coef;
    std::string poly, polyTex;
    for (int k = 0; k <= n; ++k)
    {
        if (k > 0)
        {
            std::string err;
            // Two branches, no ternary: MSVC would otherwise move the
            // move-only Expression and demand the incomplete Node type.
            // 'new + prvalue' keeps C++17 guaranteed elision.
            std::unique_ptr<math::Expression> nxt(
                k == 1 ? new math::Expression(e.differentiate(err))
                       : new math::Expression(cur->differentiate(err)));
            if (!err.empty() || !nxt->isValid())
            {
                T.error = "differentiation failed at order " +
                          std::to_string(k) +
                          (err.empty() ? "" : ": " + err);
                return T;
            }
            fact *= k;
            cur = std::move(nxt);
        }
        const math::Expression &cf = k == 0 ? e : *cur;
        bool ok = false;
        const double v = cf.evaluate(x0, ok);
        if (!ok || !std::isfinite(v))
        {
            T.error = "f^(" + std::to_string(k) + ")(x0) is undefined";
            return T;
        }
        const double c = v / fact;
        coef.push_back(c);
        T.steps.push_back(
            { "f^(" + std::to_string(k) + ")(x) = " + cf.toLatex() +
                  "   ->   at x0: " + D(v) + ", / " + D(fact) +
                  "  ->  c" + std::to_string(k) + " = " + D(c),
              "f^{" + std::to_string(k) + "}(x_0) = " + D(v) +
                  ",\\; c_{" + std::to_string(k) + "} = \\dfrac{" + D(v) +
                  "}{" + D(fact) + "} = " + D(c) });
        if (std::fabs(c) < 1e-14)
            continue;
        const std::string cs = std::fabs(c - 1) < 1e-14 && k > 0
            ? ""
            : (std::fabs(c + 1) < 1e-14 && k > 0 ? "-" : D(c));
        const std::string base =
            x0 == 0.0 ? "x" : "(x - " + D(x0) + ")";
        const std::string xp =
            k == 0 ? "" : (k == 1 ? base : base + "^" + std::to_string(k));
        if (!poly.empty())
            poly += c < 0 ? " - " : " + ";
        poly += (c < 0 && !poly.empty()) ? D(std::fabs(c)) : cs;
        poly += xp;
        if (!polyTex.empty())
            polyTex += c < 0 ? " - " : " + ";
        polyTex += (c < 0 && !polyTex.empty())
            ? D(std::fabs(c))
            : (cs.empty() ? "" : cs);
        polyTex += xp;
    }
    if (poly.empty())
        poly = "0";
    if (polyTex.empty())
        polyTex = "0";
    T.ok = true;
    T.steps.push_back(
        { "collect c_k (x - x0)^k up to order " + std::to_string(n) +
              " (Peano remainder o((x-x0)^" + std::to_string(n) + "))",
          "f(x) = " + polyTex +
              " + o(" + (x0 == 0.0
                      ? "x^{" + std::to_string(n) + "}"
                      : "(x - " + D(x0) + ")^{" + std::to_string(n) + "}") + ")" });
    T.result = "P" + std::to_string(n) + "(x) = " + poly;
    T.resultTex = "P_{" + std::to_string(n) + "}(x) = " + polyTex;
    return T;
}

} // namespace limits
