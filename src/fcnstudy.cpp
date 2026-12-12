#include "fcnstudy.h"
#include "expression.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

namespace fcn
{
using limits::Trace;

// snap near-integers produced by bisection (mirrors radiusCore snapping)
static double snapNice(double v)
{
    if (v == 0.0)
        return 0.0;  // kill -0 for display
    if (std::fabs(v - std::round(v)) <= 1e-6)
        return std::round(v) + 0.0;
    if (std::fabs(v - std::round(v)) <= 0.0075 * std::max(1.0, std::fabs(v)))
        return std::round(v);
    if (std::fabs(v * 2.0 - std::round(v * 2.0)) <= 0.015 * std::max(1.0, std::fabs(v)))
        return std::round(v * 2.0) / 2.0;
    return v;
}

Trace studySteps(const std::string &fSrc)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(fSrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    std::unique_ptr<math::Expression> fpE(
        new math::Expression(f.differentiate(err)));
    if (!err.empty() || !fpE->isValid())
    {
        T.error = "f'(x): " + (err.empty() ? "invalid" : err);
        return T;
    }
    std::unique_ptr<math::Expression> fppE(
        new math::Expression(fpE->differentiate(err)));
    if (!err.empty() || !fppE->isValid())
    {
        T.error = "f''(x): " + (err.empty() ? "invalid" : err);
        return T;
    }
    auto D = [](double v) { return math::formatNumber(v); };
    auto ev = [](const math::Expression &e, double x) -> double
    {
        bool ok = false;
        const double v = e.evaluate(x, ok);
        if (!ok || std::isnan(v))
            return std::numeric_limits<double>::quiet_NaN();
        return v;
    };
    auto good = [&](const math::Expression &e, double x) -> bool
    {
        const double v = ev(e, x);
        return std::isfinite(v) && std::fabs(v) < 1e12;
    };
    // pole / undefined detection at a point (domain error, NaN, or a
    // sign flip of huge values = odd pole; growth alone is not a singularity)
    auto bad = [&](double x) -> bool
    {
        bool ok = false;
        const double v = f.evaluate(x, ok);
        if (!ok || std::isnan(v) || !std::isfinite(v))
            return true;
        if (std::fabs(v) < 1e6)
            return false;
        // huge but finite: a pole flips sign ACROSS the point (both sides);
        // growth alone (exp) is not a singularity
        bool ol = false, orr = false;
        const double vl = f.evaluate(x - 1e-4, ol);
        const double vr = f.evaluate(x + 1e-4, orr);
        if (!ol || !orr || std::isnan(vl) || std::isnan(vr))
            return true;
        if (std::fabs(vl) > 1e4 && std::fabs(vr) > 1e4)
            return (vl > 0.0) != (vr > 0.0);
        return (v > 0.0) != (vr > 0.0);
    };

    // 1) domain: scan for singularities and domain boundaries
    const double X0 = -20.0, X1 = 20.0;
    const int NG = 400;
    const double step = (X1 - X0) / double(NG);
    std::vector<double> edges;
    double prev = X0;
    bool prevBad = bad(prev);
    for (int i = 1; i <= NG; ++i)
    {
        const double x = X0 + step * double(i);
        const bool b = bad(x);
        bool flip = false;
        if (!b && !prevBad)
        {
            const double va = ev(f, prev), vb = ev(f, x);
            flip = std::isfinite(va) && std::isfinite(vb) &&
                   std::fabs(va) > 1e4 && std::fabs(vb) > 1e4 &&
                   (va > 0.0) != (vb > 0.0);
        }
        if (b != prevBad || flip)
        {
            // refine the boundary between prev (state A) and x (state B)
            double lo = prev, hi = x;
            if (flip)
            {
                const double va = ev(f, lo);
                for (int it = 0; it < 50; ++it)
                {
                    const double mid = 0.5 * (lo + hi);
                    if ((ev(f, mid) > 0.0) == (va > 0.0))
                        lo = mid;
                    else
                        hi = mid;
                }
            }
            else
            {
                for (int it = 0; it < 50; ++it)
                {
                    const double mid = 0.5 * (lo + hi);
                    if (bad(mid) == prevBad)
                        lo = mid;
                    else
                        hi = mid;
                }
            }
            edges.push_back(snapNice(0.5 * (lo + hi)));
        }
        prev = x;
        prevBad = b;
    }
    std::sort(edges.begin(), edges.end());
    std::vector<double> sing;
    for (double e : edges)
        if (sing.empty() || e - sing.back() > 0.05)
            sing.push_back(e);

    std::vector<double> breaks = sing;  // ordered split points
    std::string domText = "domain: all real numbers (scan window -20..20)";
    std::string domTex = "\\text{domain: all real } x";
    if (!sing.empty())
    {
        domText = "domain: ";
        std::string domTexList;
        for (size_t i = 0; i < sing.size(); ++i)
        {
            const double s = sing[i];
            const bool lg = good(f, s - 0.2), rg = good(f, s + 0.2);
            if (i)
                domText += "; ";
            if (lg && rg)
                domText += "f undefined at x = " + D(s) + " (split point)";
            else if (lg && !rg)
                domText += "f defined only below x = " + D(s);
            else if (!lg && rg)
                domText += "f defined only above x = " + D(s);
            else
                domText += "f undefined near x = " + D(s);
            if (i)
                domTexList += ",\\; ";
            domTexList += "x = " + D(s);
        }
        domTex = "\\text{break points: } " + domTexList;
    }
    T.steps.push_back({ domText, domTex });
    std::string domShort;
    if (sing.empty())
        domShort = "all real x";
    else
    {
        for (size_t i = 0; i < sing.size(); ++i)
        {
            const double s = sing[i];
            const bool lg = good(f, s - 0.2), rg = good(f, s + 0.2);
            std::string piece;
            if (lg && rg)
                piece = "x != " + D(s);
            else if (!lg && rg)
                piece = "x > " + D(s);
            else if (lg && !rg)
                piece = "x < " + D(s);
            else
                piece = "undefined near " + D(s);
            domShort += (domShort.empty() ? "" : " and ") + piece;
        }
    }

    // 2) limits and asymptotes
    for (double s : sing)
    {
        limits::Trace lt = limits::limitAt(f, s, false);
        if (lt.ok)
            T.steps.push_back({ lt.result,
                                "\\lim_{x \\to " + D(s) + "} f(x)" });
        const bool leftAsym = std::fabs(ev(f, s - 0.001)) > 1e3;
        const bool rightAsym = std::fabs(ev(f, s + 0.001)) > 1e3;
        if (leftAsym || rightAsym)
            T.steps.push_back(
                { "vertical asymptote x = " + D(s), "x = " + D(s) });
    }
    std::string asyText;
    std::string asyTex;
    for (double dir : { 1.0, -1.0 })
    {
        const std::string wh = dir > 0 ? "+infinity" : "-infinity";
        limits::Trace lt = limits::limitAt(f, dir, true);
        if (lt.ok && !lt.result.empty())
            T.steps.push_back({ lt.result,
                                std::string("\\lim_{x \\to ") +
                                    (dir > 0 ? "+\\infty" : "-\\infty") + std::string("} f(x)") });
        else
            T.steps.push_back({ "f is undefined as x -> " + wh,
                                std::string("\\lim_{x \\to ") +
                                    (dir > 0 ? "+\\infty" : "-\\infty") + std::string("} f \\text{ undefined}") });
        // horizontal?
        const double far = ev(f, dir * 1e7);
        const double far2 = ev(f, dir * 3e6);
        if (good(f, dir * 1e7) && good(f, dir * 3e6) &&
            std::fabs(far - far2) < 1e-3 * std::max(1.0, std::fabs(far)))
        {
            const double L = snapNice(far);
            if (!asyText.empty())
            asyText += "; ";
            asyText +=
                       "horizontal asymptote y = " + D(L) + " as x -> " + wh;
            if (!asyTex.empty())
                asyTex += ",\\; ";
            asyTex += "y = " + D(L);
            continue;
        }
        // oblique: a = lim f/x, b = lim (f - a x)
        math::Expression fe;
        if (fe.compile("(" + fSrc + ")/x", true, err) && !err.empty())
            err.clear();
        if (fe.isValid())
        {
            const double a = ev(fe, dir * 1e7);
            if (good(fe, dir * 1e7) && std::isfinite(a) && std::fabs(a) > 1e-9)
            {
                math::Expression be;
                be.compile("((" + fSrc + ")-(" + D(a) + "*x))", true, err);
                err.clear();
                if (be.isValid())
                {
                    const double b1 = ev(be, dir * 1e7);
                    const double b2 = ev(be, dir * 3e6);
                    if (std::isfinite(b1) && std::isfinite(b2) &&
                        std::fabs(b1 - b2) < 1e-3 * std::max(1.0, std::fabs(b1)))
                    {
                        const double bs = snapNice(b1);
                        const std::string line =
                            "y = " + (std::fabs(a - 1) < 1e-9 ? "" : D(a)) +
                            "x" + (bs == 0.0 ? "" : (bs > 0 ? " + " : " - ") +
                                                      D(std::fabs(bs)));
                        if (!asyText.empty())
                        asyText += "; ";
                        asyText +=
                                   "oblique asymptote " + line + " as x -> " + wh;
                        if (!asyTex.empty())
                asyTex += ",\\; ";
            asyTex += line;
                        continue;
                    }
                }
            }
        }
        if (!asyText.empty())
                asyText += "; ";
            asyText += "no horizontal/oblique asymptote as x -> " + wh;
    }
    if (!asyText.empty())
        T.steps.push_back({ asyText, asyTex.empty() ? "\\text{no asymptotes}" : asyTex });

    // 3) f' critical points and monotonicity
    struct CP
    {
        double x, y;
        std::string kind;
    };
    std::vector<CP> cps;
    {
        std::vector<double> marks = sing;
        if (marks.empty())
            marks = { X0, X1 };
        else
        {
            marks.insert(marks.begin(), X0);
            marks.push_back(X1);
        }
        for (size_t seg = 0; seg + 1 < marks.size(); ++seg)
        {
            const double a = marks[seg], b = marks[seg + 1];
            const double s = (b - a) / 200.0;
            double x = a + s * 0.5;
            double prevFp = std::numeric_limits<double>::quiet_NaN();
            double prevX = x;
            for (; x <= b - s * 0.25; x += s)
            {
                if (bad(x) || !good(*fpE, x))
                    continue;
                const double v = ev(*fpE, x);
                if (std::isfinite(prevFp) && prevFp * v < 0.0)
                {
                    double lo = prevX, hi = x;
                    for (int it = 0; it < 50; ++it)
                    {
                        const double mid = 0.5 * (lo + hi);
                        if (std::isnan(ev(*fpE, mid)))
                            break;
                        if ((ev(*fpE, mid) > 0.0) == (prevFp > 0.0))
                            lo = mid;
                        else
                            hi = mid;
                    }
                    const double xc = snapNice(0.5 * (lo + hi));
                    if (!bad(xc) && good(f, xc))
                    {
                        bool dup = false;
                        for (const CP &c : cps)
                            if (std::fabs(c.x - xc) < 1e-3)
                                dup = true;
                        if (!dup && (int)cps.size() < 24)
                        {
                            CP c{ xc, ev(f, xc), "" };
                            const double v2 = ev(*fppE, xc);
                            if (std::isfinite(v2) && v2 > 1e-7)
                                c.kind = "local min";
                            else if (std::isfinite(v2) && v2 < -1e-7)
                                c.kind = "local max";
                            else
                            {
                                const double l = ev(*fpE, xc - 0.01);
                                const double r = ev(*fpE, xc + 0.01);
                                if (l > 0.0 && r < 0.0)
                                    c.kind = "local max";
                                else if (l < 0.0 && r > 0.0)
                                    c.kind = "local min";
                                else
                                    c.kind = "stationary";
                            }
                            cps.push_back(c);
                        }
                    }
                }
                prevFp = v;
                prevX = x;
            }
        }
    }
    std::sort(cps.begin(), cps.end(),
              [](const CP &a, const CP &b) { return a.x < b.x; });
    for (const CP &c : cps)
        T.steps.push_back(
            { "f' = 0 at x = " + D(c.x) + ": " + c.kind +
                  " at (" + D(c.x) + ", " + D(c.y) + ")",
              "f'(" + D(c.x) + ") = 0,\\; " + c.kind + " (x = " + D(c.x) + ")" });

    // monotonicity sign table on intervals split by singular + critical points
    {
        std::vector<double> marks = sing;
        for (const CP &c : cps)
            if (c.kind != "stationary")
                marks.push_back(c.x);
        std::sort(marks.begin(), marks.end());
        std::vector<double> cuts = marks;
        cuts.insert(cuts.begin(), X0);
        cuts.push_back(X1);
        std::string mono;
        for (size_t i = 0; i + 1 < cuts.size(); ++i)
        {
            const double m = 0.5 * (cuts[i] + cuts[i + 1]);
            if (bad(m) || !good(*fpE, m))
                continue;
            const bool inc = ev(*fpE, m) > 0.0;
            if (!mono.empty())
            mono += "; ";
            mono +=
                    (inc ? std::string("increasing") : std::string("decreasing")) + " around x = " + D(m);
        }
        if (!mono.empty())
            T.steps.push_back({ mono,
                                "f' > 0 \\Rightarrow \\text{increasing},\\; f' < 0 \\Rightarrow \\text{decreasing}" });
    }

    // 4) f'' inflection points and convexity
    std::vector<double> infl;
    {
        std::vector<double> marks = sing;
        if (marks.empty())
            marks = { X0, X1 };
        else
        {
            marks.insert(marks.begin(), X0);
            marks.push_back(X1);
        }
        for (size_t seg = 0; seg + 1 < marks.size(); ++seg)
        {
            const double a = marks[seg], b = marks[seg + 1];
            const double s = (b - a) / 200.0;
            double prevFpp = std::numeric_limits<double>::quiet_NaN();
            double prevX = a + s * 0.5;
            for (double x = a + s * 0.5; x <= b - s * 0.25; x += s)
            {
                if (bad(x) || !good(*fppE, x))
                    continue;
                const double v = ev(*fppE, x);
                if (std::isfinite(prevFpp) && prevFpp * v < 0.0)
                {
                    double lo = prevX, hi = x;
                    for (int it = 0; it < 50; ++it)
                    {
                        const double mid = 0.5 * (lo + hi);
                        if (std::isnan(ev(*fppE, mid)))
                            break;
                        if ((ev(*fppE, mid) > 0.0) == (prevFpp > 0.0))
                            lo = mid;
                        else
                            hi = mid;
                    }
                    const double xi = snapNice(0.5 * (lo + hi));
                    if (!bad(xi) && good(f, xi))
                    {
                        bool dup = false;
                        for (double c : infl)
                            if (std::fabs(c - xi) < 1e-3)
                                dup = true;
                        if (!dup && (int)infl.size() < 24)
                        {
                            infl.push_back(xi);
                            T.steps.push_back(
                                { "f'' changes sign at x = " + D(xi) +
                                      ": inflection point (" + D(xi) + ", " +
                                      D(ev(f, xi)) + ")",
                                  "f''(" + D(xi) + ") = 0" });
                        }
                    }
                }
                prevFpp = v;
                prevX = x;
            }
        }
    }
    {
        std::vector<double> marks = sing;
        for (double c : infl)
            marks.push_back(c);
        std::sort(marks.begin(), marks.end());
        std::vector<double> cuts = marks;
        cuts.insert(cuts.begin(), X0);
        cuts.push_back(X1);
        std::string conv;
        for (size_t i = 0; i + 1 < cuts.size(); ++i)
        {
            const double m = 0.5 * (cuts[i] + cuts[i + 1]);
            if (bad(m) || !good(*fppE, m))
                continue;
            const bool up = ev(*fppE, m) > 0.0;
            if (!conv.empty())
            conv += "; ";
            conv +=
                    (up ? std::string("convex (f'' > 0)") : std::string("concave (f'' < 0)")) +
                    " around x = " + D(m);
        }
        if (!conv.empty())
            T.steps.push_back({ conv, "f'' > 0 \\Rightarrow \\text{convex}" });
    }

    // 5) summary
    T.ok = true;
    std::string sum = "domain: " + domShort;
    bool first = true;
    for (const CP &c : cps)
    {
        if (c.kind == "stationary")
            continue;
        sum += "; " + c.kind + " (" + D(c.x) + ", " + D(c.y) + ")";
        first = false;
    }
    if (first)
        sum += "; no local extrema found";
    if (!infl.empty())
        sum += "; " + std::to_string((int)infl.size()) + " inflection point(s)";
    if (!asyText.empty())
        sum += "; asymptotes: see steps";
    T.result = sum;
    T.resultTex = "\\text{function study complete}";
    return T;
}

}  // namespace fcn
