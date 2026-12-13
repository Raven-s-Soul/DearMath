#include "improper.h"
#include "calculus.h"
#include "expression.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace imp
{
using limits::Trace;

// regression ln|f| = C + q ln(distance): returns q (NaN if too thin)
static double logLogSlope(const std::vector<double> &xs,
                         const std::vector<double> &ys)
{
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
    int n = 0;
    for (size_t i = 0; i < xs.size(); ++i)
    {
        sx += xs[i];
        sy += ys[i];
        sxx += xs[i] * xs[i];
        sxy += xs[i] * ys[i];
        ++n;
    }
    if (n < 4)
        return std::numeric_limits<double>::quiet_NaN();
    const double den = double(n) * sxx - sx * sx;
    if (std::fabs(den) < 1e-12)
        return std::numeric_limits<double>::quiet_NaN();
    return (double(n) * sxy - sx * sy) / den;
}

struct Seg
{
    double lo = 0.0, hi = 0.0, val = 0.0;
    bool real = false;   // sampled (not a bad-endpoint stub)
    bool stable = true;  // refinement 2000 vs 8000 agrees
};

Trace improperSteps(const std::string &fSrc, double a, double b)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(fSrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    auto fn = [&](double x) -> double
    {
        bool ok = false;
        const double v = f.evaluate(x, ok);
        if (!ok || std::isnan(v) || !std::isfinite(v))
            return std::numeric_limits<double>::quiet_NaN();
        return v;
    };
    auto badAt = [&](double x) -> bool
    {
        if (std::isinf(x))
            return true;
        bool ok = false;
        const double v = f.evaluate(x, ok);
        if (!ok || std::isnan(v) || !std::isfinite(v))
            return true;
        if (std::fabs(v) < 1e6)
            return false;
        bool ol = false, orr = false;
        const double vl = f.evaluate(x - 1e-4, ol);
        const double vr = f.evaluate(x + 1e-4, orr);
        if (!ol || !orr || std::isnan(vl) || std::isnan(vr))
            return true;
        if (std::fabs(vl) > 1e4 && std::fabs(vr) > 1e4)
            return (vl > 0.0) != (vr > 0.0);
        return (v > 0.0) != (vr > 0.0);
    };
    auto D = [](double v) { return math::formatNumber(v); };
    auto endName = [](double x) -> std::string
    {
        if (std::isinf(x))
            return x > 0 ? "+infinity" : "-infinity";
        return math::formatNumber(x);
    };
    auto texEnd = [](double x) -> std::string
    {
        if (std::isinf(x))
            return x > 0 ? "+\\infty" : "-\\infty";
        return math::formatNumber(x);
    };
    if (!(a < b))
    {
        T.error = "need a < b";
        return T;
    }

    // 1) split the interval at interior break points (scan window +-30)
    const double SLO = std::max(a, -30.0), SHI = std::min(b, 30.0);
    std::vector<double> cuts;
    if (SHI > SLO)
    {
        const int NG = 300;
        const double st = (SHI - SLO) / double(NG);
        double prev = SLO;
        bool prevBad = badAt(prev);
        for (int i = 1; i <= NG; ++i)
        {
            const double x = SLO + st * double(i);
            const bool bb = badAt(x);
            if (bb != prevBad)
            {
                double lo = prev, hi = x;
                for (int it = 0; it < 50; ++it)
                {
                    const double mid = 0.5 * (lo + hi);
                    if (badAt(mid) == prevBad)
                        lo = mid;
                    else
                        hi = mid;
                }
                const double s = 0.5 * (lo + hi);
                if (s > a + 1e-9 && s < b - 1e-9)
                    cuts.push_back(s);
            }
            prev = x;
            prevBad = bb;
        }
    }
    std::sort(cuts.begin(), cuts.end());
    std::vector<double> pts = { a };
    for (double s : cuts)
        if (s - pts.back() > 0.05)
            pts.push_back(s);
    if (b - pts.back() > 1e-9)
        pts.push_back(b);
    if (pts.size() > 2)
    {
        std::string s = "f blows up inside the interval: split at x = ";
        std::string stex;
        for (size_t i = 1; i + 1 < pts.size(); ++i)
        {
            if (i > 1)
                s += ", ";
            s += D(pts[i]);
            if (i > 1)
                stex += ",\\; ";
            stex += "x = " + D(pts[i]);
        }
        T.steps.push_back({ s, "\\text{split at } " + stex });
    }

    // 2) analyse every piece
    double sum = 0.0;
    bool allConv = true;
    std::string divWhere;
    for (size_t pc = 0; pc + 1 < pts.size(); ++pc)
    {
        const double u = pts[pc], v = pts[pc + 1];
        const bool lb = badAt(u), rb = badAt(v);
        if (!lb && !rb)
        {
            calc::Result r = calc::integrate(fn, u, v, 2000);
            if (!r.ok)
            {
                T.error = "integration failed on [" + D(u) + ", " + D(v) + "]";
                return T;
            }
            sum += r.value;
            T.steps.push_back({ "ordinary piece [" + D(u) + ", " + D(v) +
                                    "]: value ~ " + D(r.value),
                                "\\int_{" + D(u) + "}^{" + D(v) + "} f\\,dx \\approx " +
                                    D(r.value) });
            continue;
        }
        // node sequence: denser near the improper ends
        std::vector<double> nodes;
        if (lb)
        {
            if (std::isinf(u))
                for (int k = 7; k >= 1; --k)
                    nodes.push_back(-std::pow(10.0, double(k)));
            else
                for (int k = 7; k >= 1; --k)
                    nodes.push_back(u + 0.1 * std::pow(10.0, -double(k - 1)));
        }
        if (rb)
        {
            if (std::isinf(v))
                for (int k = 1; k <= 7; ++k)
                    nodes.push_back(std::pow(10.0, double(k)));
            else
                for (int k = 1; k <= 7; ++k)
                    nodes.push_back(v - 0.1 * std::pow(10.0, -double(k - 1)));
        }
        {
            const double lo = nodes.empty() ? u : nodes.front();
            const double hi = nodes.empty() ? v : nodes.back();
            for (int i = 0; i <= 8; ++i)
                nodes.push_back(lo + (hi - lo) * double(i) / 8.0);
        }
        std::vector<double> nn;
        for (double x : nodes)
            if (x > u - 1e-12 && x < v + 1e-12)
                nn.push_back(x);
        nn.push_back(u);
        nn.push_back(v);
        std::sort(nn.begin(), nn.end());
        std::vector<double> uniq;
        for (double x : nn)
            if (uniq.empty() || x - uniq.back() > 1e-9)
                uniq.push_back(x);
        std::vector<Seg> segs;
        for (size_t i = 0; i + 1 < uniq.size(); ++i)
        {
            Seg s;
            s.lo = uniq[i];
            s.hi = uniq[i + 1];
            if (badAt(uniq[i]) || badAt(uniq[i + 1]))
            {
                segs.push_back(s);
                continue;
            }
            s.real = true;
            const double dA = calc::integrate(fn, s.lo, s.hi, 2000).value;
            const double dB = calc::integrate(fn, s.lo, s.hi, 8000).value;
            s.val = dB;
            s.stable = std::fabs(dB - dA) <= 0.1 * (std::fabs(dB) + 1e-9);
            segs.push_back(s);
        }
        // segments that fail the refinement test oscillate faster than
        // the grid: drop everything outside the first such segment per
        // side and bound the dropped tail instead of summing garbage
        int firstBadL = -1, lastBadR = -1;
        for (size_t i = 0; i < segs.size(); ++i)
            if (segs[i].real && !segs[i].stable)
            {
                if (firstBadL < 0)
                    firstBadL = int(i);
                lastBadR = int(i);
            }
        std::vector<char> keep(segs.size(), 1);
        bool cutRight = false, cutLeft = false;
        double cutAtR = 0.0, cutAtL = 0.0;
        // cuts only matter on the side that is actually improper
        if (firstBadL >= 0 && rb)
        {
            for (int i = firstBadL; i < int(segs.size()); ++i)
                keep[size_t(i)] = 0;
            cutRight = true;
            cutAtR = segs[size_t(firstBadL)].lo;
        }
        if (lastBadR >= 0 && lb)
        {
            for (int i = 0; i <= lastBadR; ++i)
                keep[size_t(i)] = 0;
            cutLeft = true;
            cutAtL = segs[size_t(lastBadR)].hi;
        }
        if (cutRight && cutLeft && cutAtL >= cutAtR)
        {
            // the two cuts would cross: keep only the one dropping fewer
            int dropR = 0, dropL = 0;
            for (size_t i = 0; i < segs.size(); ++i)
            {
                if (int(i) >= firstBadL)
                    ++dropR;
                if (int(i) <= lastBadR)
                    ++dropL;
            }
            std::fill(keep.begin(), keep.end(), 1);
            if (dropR <= dropL)
            {
                for (int i = firstBadL; i < int(segs.size()); ++i)
                    keep[size_t(i)] = 0;
                cutLeft = false;
            }
            else
            {
                for (int i = 0; i <= lastBadR; ++i)
                    keep[size_t(i)] = 0;
                cutRight = false;
            }
        }
        // per-end convergence: trend of the near-end increments + p-fit
        struct EndVerdict
        {
            bool conv = false;
            bool decided = false;
            double p = std::numeric_limits<double>::quiet_NaN();
            std::string why;
            double bound = 0.0;
            bool cut = false;
            double cutAt = 0.0;
        };
        auto analyzeEnd = [&](bool left) -> EndVerdict
        {
            EndVerdict r;
            const double e = left ? u : v;
            // trend: the three increments closest to the end
            std::vector<double> near;
            if (left)
            {
                for (size_t i = 0; i < segs.size() && near.size() < 3; ++i)
                    if (segs[i].real && keep[i])
                        near.push_back(std::fabs(segs[i].val));
            }
            else
            {
                for (size_t i = segs.size(); i > 0 && near.size() < 3; --i)
                    if (segs[i - 1].real && keep[i - 1])
                        near.push_back(std::fabs(segs[i - 1].val));
                std::reverse(near.begin(), near.end());
            }
            bool trendConv = false, trendDiv = false;
            if (near.size() == 3 && near[0] > 1e-15)
            {
                const double r1 = near[1] / near[0];
                const double r2 = near[2] / std::max(near[1], 1e-300);
                if (r1 < 0.7 && r2 < 0.7)
                    trendConv = true;
                else if (r1 > 0.9 || r2 > 0.9)
                    trendDiv = true;
            }
            // p-behaviour
            std::vector<double> xs, ys;
            if (std::isinf(e))
            {
                const double sgn = e > 0 ? 1.0 : -1.0;
                for (int k = 1; k <= 6; ++k)
                {
                    const double x = sgn * std::pow(10.0, double(k));
                    const double y = fn(x);
                    if (std::isfinite(y) && std::fabs(y) > 1e-15)
                    {
                        xs.push_back(std::log(std::fabs(x)));
                        ys.push_back(std::log(std::fabs(y)));
                    }
                }
            }
            else
            {
                const double sgn = left ? 1.0 : -1.0;
                for (int k = 1; k <= 6; ++k)
                {
                    const double h = 0.1 * std::pow(10.0, -double(k - 1));
                    const double y = fn(e + sgn * h);
                    if (std::isfinite(y) && std::fabs(y) > 1e-15)
                    {
                        xs.push_back(std::log(h));
                        ys.push_back(std::log(std::fabs(y)));
                    }
                }
            }
            const double q = logLogSlope(xs, ys);
            const bool atInf = std::isinf(e);
            if (!std::isnan(q))
            {
                const double p = -q;  // |f| ~ distance^(-p)
                r.p = p;
                if (atInf ? p > 1.05 : p < 0.95)
                {
                    r.conv = true;
                    r.decided = true;
                    r.why = "p = " + D(p) + (atInf ? " > 1" : " < 1") +
                            ": the tail has finite area";
                }
                else if (atInf ? p < 0.95 : p > 1.05)
                {
                    r.conv = false;
                    r.decided = true;
                    r.why = "p = " + D(p) + " gives infinite area";
                }
                else
                {
                    r.conv = false;
                    r.decided = true;
                    r.why = "p ~ 1: logarithmic growth (harmonic type)";
                }
            }
            if (!r.decided && near.size() == 3 &&
                near[0] < 1e-6 && near[1] < 1e-6 && near[2] < 1e-6)
            {
                r.conv = true;
                r.decided = true;
                r.why = "pieces beyond the last decades are < 1e-6: tail negligible (faster than any power, like exp decay)";
                trendConv = true;
            }
            if (!r.decided && (trendConv || trendDiv))
            {
                r.conv = trendConv;
                r.decided = true;
                r.why = trendConv ? "pieces shrink geometrically toward the end"
                                  : "pieces do not shrink toward the end";
            }
            if (left && cutLeft)
            {
                r.cut = true;
                r.cutAt = cutAtL;
            }
            if (!left && cutRight)
            {
                r.cut = true;
                r.cutAt = cutAtR;
            }
            if (r.cut)
            {
                const double yv = fn(r.cutAt);
                if (std::isfinite(yv))
                    r.bound = 2.0 * std::fabs(yv) * std::fabs(r.cutAt);
            }
            return r;
        };
        std::string defTex = "\\int_{" + texEnd(u) + "}^{" + texEnd(v) + "} f\\,dx = \\lim_";
        if (rb && !lb)
            defTex += "{t \\to " + texEnd(v) + "} \\int_{" + texEnd(u) + "}^{{t}} f\\,dx";
        else if (lb && !rb)
            defTex += "{t \\to " + texEnd(u) + "} \\int_{{t}}^{" + texEnd(v) + "} f\\,dx";
        else
            defTex += "{s \\to " + texEnd(u) + ",\\; t \\to " + texEnd(v) + "} \\int_{{s}}^{{t}} f\\,dx";
        T.steps.push_back(
            { "piece (" + endName(u) + ", " + endName(v) +
                  "): 7 cutoffs (geometric decades) toward the bad end",
              defTex });
        const EndVerdict le = lb ? analyzeEnd(true) : EndVerdict{};
        const EndVerdict re = rb ? analyzeEnd(false) : EndVerdict{};
        if (lb)
            T.steps.push_back(
                { "near x = " + endName(u) + ": " +
                      (le.decided ? le.why : "inconclusive") +
                      (std::isnan(le.p) ? "" : " (|f| ~ dist^(-p))"),
                  "\\text{near } x = " + texEnd(u) });
        if (rb)
            T.steps.push_back(
                { "near x = " + endName(v) + ": " +
                      (re.decided ? re.why : "inconclusive") +
                      (std::isnan(re.p) ? "" : " (|f| ~ dist^(-p))"),
                  "\\text{near } x = " + texEnd(v) });
        if (cutRight)
            T.steps.push_back(
                { "past x = " + D(cutAtR) +
                      " the integrand oscillates faster than the grid: pieces beyond are dropped, remaining tail bounded by ~ " +
                      D(std::max(re.bound, le.bound)),
                  "\\text{tail beyond } x = " + D(cutAtR) + "\\text{ is bounded}" });
        if (cutLeft)
            T.steps.push_back(
                { "left of x = " + D(cutAtL) +
                      " the integrand oscillates faster than the grid: remaining tail bounded by ~ " +
                      D(std::max(le.bound, re.bound)),
                  "\\text{tail beyond } x = " + D(cutAtL) + "\\text{ is bounded}" });
        const bool pieceConv = (!lb || le.conv) && (!rb || re.conv) &&
                               (!lb || le.decided) && (!rb || re.decided);
        if (!pieceConv)
        {
            allConv = false;
            const std::string w =
                lb && (!le.conv || !le.decided) ? endName(u) : endName(v);
            if (divWhere.find(w) == std::string::npos)
                divWhere += (divWhere.empty() ? "" : " and ") + w;
            continue;
        }
        double piece = 0.0;
        for (size_t i = 0; i < segs.size(); ++i)
            if (segs[i].real && keep[i])
                piece += segs[i].val;
        // analytic tail only when the p-fit is clearly convergent
        // (the p-formula blows up near p ~ 1)
        // replace the outermost decade increments by their analytic tails
        if (lb && !std::isnan(le.p))
        {
            // analytic tail from the innermost cutoff to the bad end
            if (le.cut)
            {
                // numeric cut: no analytic tail formula on this side
            }
            else if (std::isinf(u))
            {
                const double X = std::pow(10.0, 7.0);
                const double y1 = fn(-X);
                if (std::isfinite(y1) && le.p > 1.5)
                    piece += -y1 * X / (le.p - 1.0);
            }
            else
            {
                const double h = 1e-7;
                const double y1 = fn(u + h);
                if (std::isfinite(y1) && le.p < 0.6)
                    piece += y1 * h / (1.0 - le.p);
            }
        }
        if (rb && !std::isnan(re.p))
        {
            if (re.cut)
            {
                // numeric cut: no analytic tail formula on this side
            }
            else if (std::isinf(v))
            {
                const double X = std::pow(10.0, 7.0);
                const double y1 = fn(X);
                if (std::isfinite(y1) && re.p > 1.5)
                    piece += y1 * X / (re.p - 1.0);
            }
            else
            {
                const double h = 1e-7;
                const double y1 = fn(v - h);
                if (std::isfinite(y1) && re.p < 0.6)
                    piece += y1 * h / (1.0 - re.p);
            }
        }
        sum += piece;
        T.steps.push_back({ "piece (" + endName(u) + ", " + endName(v) +
                                ") converges: contribution ~ " + D(piece),
                            "\\text{piece } (" + texEnd(u) + ", " + texEnd(v) +
                                ") = " + D(piece) });
    }

    if (!allConv)
    {
        T.ok = true;
        T.result = "diverges (bad behaviour at " + divWhere + ")";
        T.resultTex = "\\int_{" + texEnd(a) + "}^{" + texEnd(b) +
                      "} f\\,dx \\text{ diverges}";
        return T;
    }
    T.ok = true;
    T.result = "converges, value ~= " + D(sum);
    T.resultTex = "\\int_{" + texEnd(a) + "}^{" + texEnd(b) +
                  "} f\\,dx \\approx " + D(sum);
    return T;
}

}  // namespace imp
