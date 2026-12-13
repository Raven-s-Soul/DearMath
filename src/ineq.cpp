#include "ineq.h"
#include "expression.h"
#include "poly.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace ineq
{
using limits::Trace;

// snap 0.9999999 -> 1, 2.0000001 -> 2 etc. for display and set building
static double snapNice(double v)
{
    if (std::fabs(v) < 5e-10)
        return 0.0;
    const double r = std::nearbyint(v);
    if (std::fabs(v - r) < 1e-6 * std::max(1.0, std::fabs(v)))
        return r;
    const double h = std::nearbyint(2.0 * v);
    if (std::fabs(v - h / 2.0) < 1e-7)
        return h / 2.0;
    return v;
}

struct Piece
{
    double lo = -std::numeric_limits<double>::infinity();
    double hi = std::numeric_limits<double>::infinity();
    bool loClosed = false, hiClosed = false;
    bool single = false;   // a lone point x = c
    double c = 0.0;
};

Trace ineqSteps(const std::string &src)
{
    Trace T;
    // ---- split the relation
    std::string rel;
    size_t pos = std::string::npos;
    for (const char *cand : {">=", "<=", ">", "<"})
    {
        const size_t p = src.find(cand);
        if (p != std::string::npos && p > 0 && (pos == std::string::npos || p < pos))
        {
            pos = p;
            rel = cand;
        }
    }
    if (pos == std::string::npos)
    {
        T.error = "need a relation with >, <, >= or <= (right side 0 recommended)";
        return T;
    }
    const std::string lhs = src.substr(0, pos);
    const std::string rhsStr = src.substr(pos + rel.size());
    const bool nonStrict = rel.size() == 2;
    const bool wantPos = (rel[0] == '>');

    math::Expression f;
    std::string err;
    const std::string fSrc = "(" + lhs + ")-(" + rhsStr + ")";
    if (!f.compile(fSrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    auto D = [](double v) { return math::formatNumber(v); };
    const std::string relTex = nonStrict ? (rel[0] == '>' ? "\\ge" : "\\le")
                                         : (rel[0] == '>' ? ">" : "<");
    T.steps.push_back(
        { "rewrite as f(x) " + rel + " 0 with f(x) = " + lhs +
              (rhsStr.find_first_not_of(" \t0") == std::string::npos &&
                       rhsStr.find('0') != std::string::npos
                   ? ""
                   : " - (" + rhsStr + ")"),
          "f(x) " + relTex + " 0" });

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

    enum CPKind
    {
        kZero,    // f = 0, sign changes (odd multiplicity)
        kTouch,   // f = 0, sign kept (even multiplicity)
        kPole,    // blows up, undefined
        kBound    // domain edge: defined on exactly one side
    };
    struct CP
    {
        double x = 0.0;
        CPKind k = kZero;
        bool defAt = false;   // f defined AT the point (boundaries may be)
    };
    std::vector<CP> cps;

    // ---- polynomial fast path: exact factorisation + roots + multiplicity
    std::vector<double> c;
    int deg = 0;
    std::string perr;
    bool isPoly = poly::coefficients(fSrc, c, deg, perr) && deg >= 1;
    if (isPoly)
    {
        poly::FactorResult fr = poly::factorize(c, deg);
        if (fr.ok && !fr.factored.empty() && fr.factored != "x")
            T.steps.push_back({ "factor: f(x) = (" + fr.factored + ")",
                                "f(x) = " + fr.factoredTex });
        poly::SolveResult sr = poly::solve(c, deg, -1e12, 1e12);
        for (double r : sr.roots)
        {
            r = snapNice(r);
            // multiplicity by repeated deflation
            std::vector<double> defl = c;
            int mult = 0;
            while (!defl.empty())
            {
                // synthetic division by (x - r); remainder = last value
                std::vector<double> q(defl.size() - 1, 0.0);
                double carry = defl.back();
                double rem = 0.0;
                for (int i = (int)defl.size() - 2; i >= 0; --i)
                {
                    q[i] = carry;
                    carry = defl[i] + carry * r;
                }
                rem = carry;
                if (std::fabs(rem) > 1e-6 * std::max(1.0, std::fabs(c.back())))
                    break;
                ++mult;
                defl = q;
                // trim leading zeros
                while (defl.size() > 1 && std::fabs(defl.back()) < 1e-12)
                    defl.pop_back();
                if (defl.size() == 1)
                    break;
            }
            CP p;
            p.x = r;
            p.k = (mult % 2 == 0) ? kTouch : kZero;
            p.defAt = true;
            cps.push_back(p);
        }
        std::sort(cps.begin(), cps.end(),
                  [](const CP &a, const CP &b) { return a.x < b.x; });
        T.steps.push_back(
            { cps.empty()
                  ? "f is a polynomial with no real zeros: sign never changes"
                  : "zeros of f: " + [&] {
                        std::string s;
                        for (size_t i = 0; i < cps.size(); ++i)
                        {
                            if (i)
                                s += ", ";
                            s += "x = " + D(cps[i].x);
                        }
                        return s;
                    }() +
                        (cps.empty() ? "" : " (f is defined everywhere)"),
            cps.empty() ? "f \\ne 0 \\;\\forall x" : "f(x) = 0 \\Rightarrow x = " +
                                                         [&] {
                                                             std::string s;
                                                             for (size_t i = 0;
                                                                  i < cps.size();
                                                                  ++i)
                                                             {
                                                                 if (i)
                                                                     s += ",\\; ";
                                                                 s += D(cps[i].x);
                                                             }
                                                             return s;
                                                         }() });
    }
    else
    {
        // ---- general path: scan for zeros, poles and domain boundaries
        const double LO = -30.0, HI = 30.0;
        const int NG = 600;
        const double st = (HI - LO) / double(NG);
        double prev = LO;
        bool prevBad = badAt(prev);
        // local-|f|-minimum candidates for touch zeros
        std::vector<double> gridv(NG + 1, std::nan(""));
        for (int i = 0; i <= NG; ++i)
            gridv[i] = fn(LO + st * double(i));
        for (int i = 1; i < NG; ++i)
        {
            const double x = LO + st * double(i);
            const double v = gridv[i];
            if (std::isfinite(v) && std::fabs(v) < 1e-3 && std::isfinite(gridv[i - 1]) &&
                std::isfinite(gridv[i + 1]) && std::fabs(v) <= std::fabs(gridv[i - 1]) &&
                std::fabs(v) <= std::fabs(gridv[i + 1]))
            {
                // refine |f| by trisection
                double a = x - st, b = x + st;
                for (int it = 0; it < 80; ++it)
                {
                    const double m1 = a + (b - a) / 3.0, m2 = b - (b - a) / 3.0;
                    const double f1 = fn(m1), f2 = fn(m2);
                    if (!std::isfinite(f1) || !std::isfinite(f2))
                        break;
                    if (std::fabs(f1) < std::fabs(f2))
                        b = m2;
                    else
                        a = m1;
                }
                const double xr = snapNice(0.5 * (a + b));
                const double vr = fn(xr);
                if (std::isfinite(vr) && std::fabs(vr) < 1e-9)
                {
                    CP p;
                    p.x = xr;
                    p.k = kTouch;
                    p.defAt = true;
                    cps.push_back(p);
                }
            }
        }
        for (int i = 1; i <= NG; ++i)
        {
            const double x = LO + st * double(i);
            const bool bb = badAt(x);
            if (bb != prevBad)
            {
                // refine the transition edge:
                double a = prev, b = x;
                for (int it = 0; it < 60; ++it)
                {
                    const double m = 0.5 * (a + b);
                    if (badAt(m) == prevBad)
                        a = m;
                    else
                        b = m;
                }
                const double s2 = snapNice(0.5 * (a + b));
                // classify
                const double fl = fn(s2 - 1e-6), fr2 = fn(s2 + 1e-6),
                             fs = fn(s2);
                CP p;
                p.x = s2;
                const bool lBad = !std::isfinite(fl), rBad = !std::isfinite(fr2);
                if (lBad && rBad)
                    p.k = kPole;
                else if (lBad || rBad)
                {
                    p.k = kBound;
                    p.defAt = std::isfinite(fs);
                }
                else if (std::fabs(fs) < 1e-9)
                    p.k = kZero;
                else
                    p.k = (std::fabs(fl) > 1e4 || std::fabs(fr2) > 1e4) ? kPole
                                                                        : kZero;
                bool dup = false;
                for (const CP &q : cps)
                    if (std::fabs(q.x - p.x) < 0.01)
                        dup = true;
                if (!dup)
                    cps.push_back(p);
            }
            else if (!bb && !prevBad)
            {
                // sign flip between two finite samples -> odd zero
                const double v = fn(x);
                const double vp = fn(prev);
                if (std::isfinite(v) && std::isfinite(vp) &&
                    std::fabs(v) < 1e6 && std::fabs(vp) < 1e6 &&
                    (v > 0.0) != (vp > 0.0) && v != 0.0 && vp != 0.0)
                {
                    double a = prev, b = x;
                    for (int it = 0; it < 60; ++it)
                    {
                        const double m = 0.5 * (a + b);
                        const double vm = fn(m);
                        if (!std::isfinite(vm))
                            break;
                        if ((vm > 0.0) == (vp > 0.0))
                            a = m;
                        else
                            b = m;
                    }
                    CP p;
                    p.x = snapNice(0.5 * (a + b));
                    p.k = kZero;
                    p.defAt = true;
                    bool dup = false;
                    for (const CP &q : cps)
                        if (std::fabs(q.x - p.x) < 0.01)
                            dup = true;
                    if (!dup)
                        cps.push_back(p);
                }
            }
            prev = x;
            prevBad = bb;
        }
        // poles: bisection stops wherever the magnitude threshold flips,
        // polish by maximizing log|f| locally and snapping
        for (CP &q : cps)
        {
            if (q.k != kPole)
                continue;
            double a = q.x - 0.05, b = q.x + 0.05;
            auto h = [&](double x) -> double
            {
                const double v = fn(x);
                if (std::isnan(v))
                    return 1e9;
                if (!std::isfinite(v))
                    return 1e9;
                return std::log(std::fabs(v) + 1e-300);
            };
            for (int it = 0; it < 80; ++it)
            {
                const double m1 = a + (b - a) / 3.0, m2 = b - (b - a) / 3.0;
                if (h(m1) < h(m2))
                    a = m1;
                else
                    b = m2;
            }
            const double s2 = snapNice(0.5 * (a + b));
            if (std::fabs(s2 - q.x) < 0.05)
                q.x = s2;
        }
        std::sort(cps.begin(), cps.end(),
                  [](const CP &a, const CP &b) { return a.x < b.x; });
        // merge very close points, worse kind wins (pole beats zero etc.)
        std::vector<CP> m;
        for (const CP &p : cps)
        {
            if (!m.empty() && p.x - m.back().x < 0.005)
                continue;
            m.push_back(p);
        }
        cps = m;
        std::string zs, ps, bs;
        for (const CP &p : cps)
        {
            std::string &t = p.k == kPole ? ps : (p.k == kBound ? bs : zs);
            if (!t.empty())
                t += ", ";
            t += "x = " + D(p.x);
        }
        std::string msg = "critical points: ";
        if (!zs.empty())
            msg += "zeros " + zs + "; ";
        if (!ps.empty())
            msg += "poles (f undefined) " + ps + "; ";
        if (!bs.empty())
            msg += "domain boundaries " + bs + "; ";
        if (cps.empty())
            msg += "none found in [-30, 30]";
        T.steps.push_back({ msg, "\\text{critical points: } " +
                                    [&] {
                                        std::string s;
                                        for (size_t i = 0; i < cps.size(); ++i)
                                        {
                                            if (i)
                                                s += ",\\; ";
                                            s += "x = " + D(cps[i].x);
                                        }
                                        return s.empty() ? "\\text{none}" : s;
                                    }() });
    }

    // ---- sign table: sample every interval between critical points
    auto signSat = [&](double sgn) -> bool
    {
        if (wantPos)
            return nonStrict ? sgn >= 0.0 : sgn > 0.0;
        return nonStrict ? sgn <= 0.0 : sgn < 0.0;
    };
    std::vector<double> marks;
    for (const CP &p : cps)
        marks.push_back(p.x);
    std::vector<Piece> sols;
    {
        // intervals: (-inf,m0), (m0,m1), ..., (mk,+inf)
        const int n = (int)marks.size();
        for (int i = 0; i <= n; ++i)
        {
            const double lo = i == 0 ? -std::numeric_limits<double>::infinity()
                                     : marks[size_t(i - 1)];
            const double hi = i == n ? std::numeric_limits<double>::infinity()
                                     : marks[size_t(i)];
            double mid;
            if (std::isinf(lo) && std::isinf(hi))
                mid = 0.0;
            else if (std::isinf(lo))
                mid = hi - std::max(1.0, std::fabs(hi)) * 2.0;
            else if (std::isinf(hi))
                mid = lo + std::max(1.0, std::fabs(lo)) * 2.0;
            else if (hi - lo < 1e-9)
                continue;
            else
                mid = 0.5 * (lo + hi);
            // for domain-boundary sides pick a strictly valid sample
            double sm = mid;
            if (!std::isfinite(fn(sm)))
            {
                // nudge toward the interior of the interval
                const double a = std::isinf(lo) ? lo : lo;
                (void)a;
                bool found = false;
                for (int k = 1; k <= 40 && !found; ++k)
                {
                    const double t = std::isinf(hi)
                                         ? lo + double(k) * 0.1
                                         : (std::isinf(lo)
                                                ? hi - double(k) * 0.1
                                                : lo + (hi - lo) * double(k) / 41.0);
                    if (std::isfinite(fn(t)))
                    {
                        sm = t;
                        found = true;
                    }
                }
                if (!found)
                    continue;  // whole interval outside the domain
            }
            const double v = fn(sm);
            const bool sat = signSat(v);
            std::string ivT, ivX;
            if (std::isinf(lo) && std::isinf(hi))
            {
                ivT = "all real x";
                ivX = "x \\in \\mathbb{R}";
            }
            else if (std::isinf(lo))
            {
                ivT = "x < " + D(hi);
                ivX = "x < " + D(hi);
            }
            else if (std::isinf(hi))
            {
                ivT = "x > " + D(lo);
                ivX = "x > " + D(lo);
            }
            else
            {
                ivT = D(lo) + " < x < " + D(hi);
                ivX = D(lo) + " < x < " + D(hi);
            }
            T.steps.push_back(
                { "sign of f where " + ivT + ": test x = " + D(sm) + " -> f = " +
                      D(v) + (sat ? "  OK for this relation" : "  excluded"),
                  "\text{where } " + ivX + ":\\; f(" + D(sm) + ") = " + D(v) +
                      (sat ? "\\;\text{OK}" : "\\;\text{no}") });
            if (!sat)
                continue;
            Piece p;
            p.lo = lo;
            p.hi = hi;
            sols.push_back(p);
        }
    }

    // ---- assemble the answer
    auto closedAt = [&](double x) -> bool
    {
        // a point may be included if f is defined there AND the relation
        // holds at the point itself (covers domain edges like sqrt(0))
        for (const CP &q : cps)
        {
            if (std::fabs(q.x - x) > 1e-6)
                continue;
            if (q.k == kPole)
                return false;
            if (q.k == kBound)
            {
                if (!q.defAt)
                    return false;
                const double v = fn(x);
                return std::isfinite(v) && (wantPos ? (nonStrict ? v >= -1e-12 : v > 1e-12)
                                                    : (nonStrict ? v <= 1e-12 : v < -1e-12));
            }
            return nonStrict;  // zeros only join non-strict relations
        }
        return false;
    };
    for (Piece &p : sols)
    {
        if (!std::isinf(p.lo))
            p.loClosed = closedAt(p.lo);
        if (!std::isinf(p.hi))
            p.hiClosed = closedAt(p.hi);
    }
    // touch zeros are solutions on their own when the relation is
    // non-strict (e.g. (x-1)^2 <= 0 has the single point x = 1)
    if (nonStrict)
    {
        for (const CP &q : cps)
        {
            if (q.k != kTouch)
                continue;
            bool covered = false;
            for (const Piece &p : sols)
                if (std::isfinite(p.lo) && std::isfinite(p.hi) &&
                    p.lo <= q.x && q.x <= p.hi)
                    covered = true;
            if (!covered)
            {
                Piece sp;
                sp.single = true;
                sp.c = q.x;
                sols.push_back(sp);
            }
        }
    }
    std::sort(sols.begin(), sols.end(),
              [](const Piece &a, const Piece &b) {
                  const double ka = a.single ? a.c : a.lo;
                  const double kb = b.single ? b.c : b.lo;
                  return ka < kb;
              });
    std::string ans, ansTex;
    for (const Piece &p : sols)
    {
        std::string t, tx;
        if (p.single)
        {
            t = "x = " + D(p.c);
            tx = "x = " + D(p.c);
        }
        else if (std::isinf(p.lo) && std::isinf(p.hi))
        {
            t = "all real x";
            tx = "x \\in \\mathbb{R}";
        }
        else if (std::isinf(p.lo))
        {
            t = "x " + std::string(p.hiClosed ? "<= " : "< ") + D(p.hi);
            tx = "x " + std::string(p.hiClosed ? "\\le " : "< ") + D(p.hi);
        }
        else if (std::isinf(p.hi))
        {
            t = "x " + std::string(p.loClosed ? ">= " : "> ") + D(p.lo);
            tx = "x " + std::string(p.loClosed ? "\\ge " : "> ") + D(p.lo);
        }
        else
        {
            t = D(p.lo) + (p.loClosed ? " <= x " : " < x ") +
                (p.hiClosed ? "<= " : "< ") + D(p.hi);
            tx = D(p.lo) + (p.loClosed ? "\\le x " : "< x ") +
                 (p.hiClosed ? "\\le " : "< ") + D(p.hi);
        }
        if (!ans.empty())
        {
            ans += "; ";
            ansTex += " \\cup ";
        }
        ans += t;
        ansTex += tx;
    }
    if (sols.empty())
    {
        ans = "no solution";
        ansTex = "\\emptyset";
    }
    T.ok = true;
    T.result = ans;
    T.resultTex = "\\{\\, x : f(x) " + relTex + " 0 \\,\\} = " + ansTex;
    return T;
}

}  // namespace ineq
