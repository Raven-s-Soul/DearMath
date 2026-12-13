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
    // consistent one-way drift that is still growing at the finest h:
    // +inf/-inf even when the window never reached 1e8 magnitude
    // (sqrt, ln climb slowly but never settle - sin(x) is not monotone)
    bool monoUp = true, monoDown = true;
    for (int k = 0; k + 1 < 8; ++k)
    {
        if (v[k + 1] <= v[k])
            monoUp = false;
        if (v[k + 1] >= v[k])
            monoDown = false;
    }
    const double grow = std::max(10.0, 2.0 * std::fabs(v[0]));
    if (monoUp && v[7] > 0.0 && std::fabs(v[7]) > grow)
        return 1;
    if (monoDown && v[7] < 0.0 && std::fabs(v[7]) > grow)
        return -1;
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


Trace taylorErrAt(const math::Expression &e, double x0, int n, double xt)
{
    Trace T;
    if (n < 0 || n > 12)
    {
        T.error = "degree must be 0..12";
        return T;
    }
    if (xt == x0)
    {
        T.error = "x must differ from x0 (error is 0 there)";
        return T;
    }
    std::unique_ptr<math::Expression> cur;
    std::vector<double> coef;
    double fact = 1.0;
    for (int k = 0; k <= n + 1; ++k)
    {
        if (k > 0)
        {
            std::string err;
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
            fact *= k;  // fact = k! once k iterations done
            cur = std::move(nxt);
        }
        if (k <= n)
        {
            const math::Expression &cf = k == 0 ? e : *cur;
            bool ok = false;
            const double v = cf.evaluate(x0, ok);
            if (!ok || !std::isfinite(v))
            {
                T.error = "f^(" + std::to_string(k) + ")(x0) is undefined";
                return T;
            }
            coef.push_back(v / fact);
        }
    }
    // cur now holds f^(n+1), fact holds (n+1)!
    const int pts = 201;
    double mx = 0.0;
    bool any = false, sing = false;
    for (int i = 0; i < pts; ++i)
    {
        const double t = x0 + (xt - x0) * (double(i) / double(pts - 1));
        bool ok = false;
        const double v = cur->evaluate(t, ok);
        if (!ok || std::isnan(v))
        {
            sing = true;
            continue;
        }
        if (std::isinf(v))
        {
            sing = true;
            mx = std::numeric_limits<double>::infinity();
            continue;
        }
        any = true;
        if (std::fabs(v) > mx)
            mx = std::fabs(v);
    }
    if (!any)
    {
        T.error = "f^(n+1) is undefined on the whole interval between x0 and x";
        return T;
    }
    T.steps.push_back(
        { "f^(n+1)(t) sampled on the segment between x0 and x: max |f^(n+1)| = " +
              D(mx) + " (201 points)",
          "|f^{(" + std::to_string(n + 1) + ")}(t)| \\le M = " + D(mx) });
    if (sing)
        T.steps.push_back(
            { "warning: f^(n+1) undefined at some sampled points "
              "(singularity in the interval?) - bound uses finite samples only",
              "\\text{singularity inside the interval?}" });

    double P = 0.0, pw = 1.0;
    for (double cv : coef)
    {
        P += cv * pw;
        pw *= (xt - x0);
    }
    const double bound =
        mx * std::pow(std::fabs(xt - x0), double(n + 1)) / fact;
    T.steps.push_back(
        { "Lagrange bound: |R_n| <= M*|x-x0|^(n+1)/(n+1)! = " + D(bound),
          "|R_n| \\le M\\,\\dfrac{|x - x_0|^{" + std::to_string(n + 1) +
              "}}{" + std::to_string(n + 1) + "!} = " + D(bound) });
    bool okf = false;
    const double fxt = e.evaluate(xt, okf);
    std::string actualTex;
    if (okf && std::isfinite(fxt))
    {
        const double actual = std::fabs(fxt - P);
        T.steps.push_back(
            { "actual: |f(x) - P_n(x)| = |" + D(fxt) + " - " + D(P) +
                  "| = " + D(actual) +
                  (actual <= bound * 1.000001 ? "  (within the bound)"
                                              : "  (EXCEEDS bound: check)"),
              "|f(x) - P_n(x)| = " + D(actual) });
        actualTex = ", actual |R_n| = " + D(actual);
    }
    T.ok = true;
    T.result = "at x = " + D(xt) + ": Lagrange error bound |R_" +
               std::to_string(n) + "| <= " + D(bound) + actualTex;
    T.resultTex = "|R_{" + std::to_string(n) + "}(" + D(xt) + ")| \\le " + D(bound);
    return T;
}

} // namespace limits
