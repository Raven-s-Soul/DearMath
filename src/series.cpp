// series.cpp - implementation with hand-method traces (ASCII text, LaTeX
// arms, cp1252-safe like every other engine trace).
#include "series.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <memory>
#include <limits>
#include <sstream>
#include <vector>

#include "expression.h"

namespace series {

// Least-squares fit of ln|a_k| = C - p ln k over the tail window: robust
// power-law estimate even for short chains (a[N/2]/a[N] doubling fit is
// heavily biased when N is small). NaN when the window is too thin.
static double pFit(const std::vector<double> &a, int N)
{
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
    int n = 0;
    for (int k = std::max(2, N / 4); k <= N; ++k)
    {
        const double v = std::fabs(a[size_t(k)]);
        if (v < 1e-15)
            continue;
        const double x = std::log(double(k)), y = std::log(v);
        sx += x; sy += y; sxx += x * x; sxy += x * y;
        ++n;
    }
    if (n < 4)
        return std::numeric_limits<double>::quiet_NaN();
    const double den = double(n) * sxx - sx * sx;
    if (std::fabs(den) < 1e-12)
        return std::numeric_limits<double>::quiet_NaN();
    return -(double(n) * sxy - sx * sy) / den;
}

Trace seriesStepsSeq(std::vector<double> a)
{
    Trace T;
    if (a.size() < 4)
        a.resize(4, 0.0);
    const int N = (int)a.size() - 2;
    const int look = std::max(1, std::min(10, N - 1));
    const int leibStart = std::max(2, N / 8);
    for (int n = 1; n <= N + 1; ++n)
    {
        if (std::isnan(a[size_t(n)]))
        {
            // Super-exponential decay (e.g. 1/n!): past the 170! guard the
            // values are nan, but the trend is unambiguous -> treat the tail
            // as zero and let the standard tests run on what we sampled.
            if (n > 5 && std::isfinite(a[size_t(n) - 1]) &&
                std::fabs(a[size_t(n) - 1]) < 1e-15)
            {
                for (int k = n; k <= N; ++k)
                    a[size_t(k)] = 0.0;
                break;
            }
            T.error = "a(n) undefined at n = " + std::to_string(n);
            return T;
        }
        if (!std::isfinite(a[size_t(n)]))
        {
            T.error = "a(n) overflows at n = " + std::to_string(n) +
                      " -> terms do not tend to 0: the series diverges";
            T.ok = true;
            T.result = "diverges (terms blow up)";
            return T;
        }
    }
    auto D = [](double v) { return math::formatNumber(v); };
    T.steps.push_back(
        { "terms: a_1 = " + D(a[1]) + ", a_10 = " + D(a[std::min(10, N)]) +
              ", a_100 = " + D(a[std::min(100, N)]) + ", a_N = " + D(a[N]),
          "a_1 = " + D(a[1]) + ",\\; a_{10} = " + D(a[std::min(10, N)]) +
              ",\\; a_{100} = " + D(a[std::min(100, N)]) + ",\\; a_N = " + D(a[N]) });

    // 1) term test (max over the last window: parity chains have a[N] = 0)
    double amax = 0.0, aprev = 0.0;
    std::vector<double> nz;  // non-zero |a| in the last two windows
    for (int k = std::max(1, N - 2 * look); k <= N; ++k)
        if (a[size_t(k)] != 0.0)
            nz.push_back(std::fabs(a[size_t(k)]));
    const size_t hz = nz.size() / 2;
    if (nz.size() >= 3 && hz >= 1)
    {
        for (size_t j = 0; j < hz; ++j)
            aprev = std::max(aprev, nz[j]);
        for (size_t j = hz; j < nz.size(); ++j)
            amax = std::max(amax, nz[j]);
    }
    if (amax > 0.05 && amax >= 0.99 * aprev)
    {
        T.ok = true;
        T.result = "diverges (term test: a_n -> " + D(amax) +
                   ", not 0)";
        T.resultTex = "a_n \\not\\to 0 \\Rightarrow \\text{diverges}";
        T.steps.push_back({ "term test: a_n does not tend to 0",
                            "\\lim a_n \\ne 0" });
        return T;
    }
    T.steps.push_back({ "term test: a_N is small, no verdict yet",
                        "a_n \\to 0 \\text{ (necessary only)}" });

    // 2) ratio test, with a reliability gate: short windows (Taylor
    // endpoints) show |a_(k+1)/a_k| ~ 0.8 for the harmonic family because
    // the ratios are still climbing to 1 - only settled ratios may decide.
    std::vector<double> rr;
    for (int k = std::max(2, N / 4); k <= N - 1; ++k)
    {
        const double ak = std::fabs(a[size_t(k)]);
        if (ak == 0.0)
            continue;
        rr.push_back(std::fabs(a[size_t(k) + 1]) / ak);
    }
    const bool haveRatio = (int)rr.size() >= std::max(4, N / 8);
    bool ratiosRising = false;
    double L = 0.0;
    if (haveRatio)
    {
        for (double v : rr)
            L += v;
        L /= double(rr.size());
        double rmin = rr.front(), rmax = rr.front(), early = 0.0, late = 0.0;
        const size_t q = std::max<size_t>(2, rr.size() / 4);
        for (size_t i = 0; i < rr.size(); ++i)
        {
            rmin = std::min(rmin, rr[i]);
            rmax = std::max(rmax, rr[i]);
            if (i < q)
                early += rr[i];
            if (i >= rr.size() - q)
                late += rr[i];
        }
        early /= double(q);
        late /= double(q);
        const bool settled = N >= 30 || rmax - rmin <= 0.12 * L;
        ratiosRising = !settled && late > early + 0.02;
        if (ratiosRising)
            T.steps.push_back(
                { "ratios still climbing toward 1 (" + D(early) + " -> " +
                      D(late) + "): ratio/root would lie, keep going",
                  "\\left|\\dfrac{a_{k+1}}{a_k}\\right| \\to 1 \\text{ (slowly)}" });
        else
            T.steps.push_back(
                { "ratio test: |a_(k+1)/a_k| ~ " + D(L),
                  "\\left|\\dfrac{a_{k+1}}{a_k}\\right| \\to L = " + D(L) });
        const bool canDecide = settled && !ratiosRising;
        if (canDecide && L < 0.97)
        {
            T.ok = true;
            double S = 0.0;
            for (int n = 1; n <= N; ++n)
                S += a[size_t(n)];
            const double tail =
                L < 0.999 ? a[size_t(N) + 1] * L / (1.0 - L) : 0.0;
            T.result = "converges (ratio test: L = " + D(L) +
                       " < 1), sum ~= " + D(S + tail);
            T.resultTex = "L = " + D(L) +
                          " < 1 \\Rightarrow \\text{converges}";
            return T;
        }
        if (canDecide && L > 1.03)
        {
            T.ok = true;
            T.result = "diverges (ratio test: L = " + D(L) + " > 1)";
            T.resultTex = "L = " + D(L) + " > 1 \\Rightarrow \\text{diverges}";
            return T;
        }
        T.steps.push_back({ "ratio L ~ 1: inconclusive", "L \\approx 1" });
    }

    // 3) root test (mainly catches n-th power forms); skipped when the
    // ratios were seen rising to 1 - the root of a short harmonic tail
    // (1/8)^(1/8) ~ 0.77 lies and would "prove" convergence.
    int kn = N;
    while (kn > 1 && a[size_t(kn)] == 0.0)
        --kn;
    const double R = std::pow(std::fabs(a[size_t(kn)]), 1.0 / double(kn));
    T.steps.push_back({ "root test: |a_" + std::to_string(kn) +
                            "|^(1/" + std::to_string(kn) + ") ~ " + D(R),
                        "|a_N|^{1/N} \\to " + D(R) });
    if (!ratiosRising && R < 0.97 && std::fabs(R - 1.0) > 0.02)
    {
        T.ok = true;
        T.result = "converges (root test: L = " + D(R) + " < 1)";
        T.resultTex = "|a_N|^{1/N} < 1 \\Rightarrow \\text{converges}";
        return T;
    }
    if (!ratiosRising && R > 1.03)
    {
        T.ok = true;
        T.result = "diverges (root test: L = " + D(R) + " > 1)";
        T.resultTex = "|a_N|^{1/N} > 1 \\Rightarrow \\text{diverges}";
        return T;
    }

    // 4) Leibniz alternating test
    bool alternating = true, monotone = true;
    for (int k = leibStart; k <= N; ++k)
    {
        if (a[size_t(k)] * a[size_t(k) - 1] >= 0.0)
            alternating = false;
        if (std::fabs(a[size_t(k)]) >
            std::fabs(a[size_t(k) - 1]) + 1e-15)
            monotone = false;
    }
    if (alternating && monotone && N >= 2 * leibStart)
    {
        // absolute behaviour via power-law fit
        const double p = pFit(a, N);
        T.ok = true;
        T.steps.push_back(
            { "Leibniz: signs alternate, |a_n| decreases to 0",
              "(-1)^n b_n,\\; b_n \\downarrow 0" });
        const bool absolute = p > 1.02;
        double S = 0.0;
        for (int n = 1; n <= N; ++n)
            S += a[size_t(n)];
        T.result = std::string("converges (Leibniz alternating test, ") +
                   (absolute ? "absolutely" : "conditionally") +
                   "), sum ~= " + D(S);
        T.resultTex = "\\text{Leibniz} \\Rightarrow \\text{converges}";
        return T;
    }

    // 5) comparison with p-series: log-log regression of the tail
    {
        const double p = pFit(a, N);
        if (!std::isnan(p))
        T.steps.push_back(
            { "p-fit (log-log regression on the tail): p ~ " + D(p) +
                  " (compare with 1/n^p)",
              "\\ln|a_k| = C - p\\,\\ln k,\\; p \\approx " + D(p) });
        if (!std::isnan(p))
        {
        if (p > 1.02)
        {
            T.ok = true;
            double S = 0.0;
            for (int n = 1; n <= N; ++n)
                S += a[size_t(n)];
            const double tail = a[N] * double(N) / (p - 1.0);
            T.result = "converges (comparison with p-series, p = " + D(p) +
                       " > 1), sum ~= " + D(S + tail);
            T.resultTex = "p = " + D(p) +
                          " > 1 \\Rightarrow \\text{converges}";
            return T;
        }
        else if (!std::isnan(p))
        {
            T.ok = true;
            T.result = "diverges (comparison with p-series, p = " + D(p) +
                       " <= 1: harmonic-type tail)";
            T.resultTex = "p = " + D(p) +
                          " \\le 1 \\Rightarrow \\text{diverges}";
            return T;
        }
        }
    }
    T.ok = true;
    T.result = "standard tests are inconclusive (L ~ 1)";
    T.resultTex = "\\text{tests inconclusive}";
    return T;
}

// The expression engine exposes x as its analysis variable. Accept the natural
// series notation n as well, replacing only whole identifier tokens so names
// such as ln, sin and fact remain untouched.
static std::string normalizeSeriesIndex(const std::string &source)
{
    std::string normalized;
    normalized.reserve(source.size());
    for (size_t i = 0; i < source.size();)
    {
        const unsigned char ch = static_cast<unsigned char>(source[i]);
        if (std::isalpha(ch) || ch == '_')
        {
            size_t end = i + 1;
            while (end < source.size())
            {
                const unsigned char next = static_cast<unsigned char>(source[end]);
                if (!std::isalnum(next) && next != '_')
                    break;
                ++end;
            }
            const std::string token = source.substr(i, end - i);
            normalized += token == "n" ? "x" : token;
            i = end;
        }
        else
        {
            normalized += source[i++];
        }
    }
    return normalized;
}

Trace seriesSteps(const std::string &exprSource)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(normalizeSeriesIndex(exprSource), true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    const int N = 400;
    std::vector<double> a(size_t(N) + 2, 0.0);
    for (int n = 1; n <= N + 1; ++n)
    {
        bool ok = false;
        a[size_t(n)] = f.evaluate(double(n), ok);
        if (!ok || std::isnan(a[size_t(n)]))
        {
            if (n > 5 && std::isfinite(a[size_t(n) - 1]) &&
                std::fabs(a[size_t(n) - 1]) < 1e-15)
            {
                for (int k = n; k <= N; ++k)
                    a[size_t(k)] = 0.0;
                break;
            }
            T.error = "a(n) undefined at n = " + std::to_string(n);
            return T;
        }
        if (!std::isfinite(a[size_t(n)]))
        {
            T.ok = true;
            T.result = "diverges (terms blow up)";
            return T;
        }
    }
    return seriesStepsSeq(a);
}



// Shared analysis of a coefficient sequence a[k] (the term of the power
// series is a[k]*(x-x0)^k). Works for sampled infinite sequences (radius-
// Steps) and short Taylor coefficient chains (taylorSeriesSteps), so all
// windows adapt to N; endpoint verdicts run the same seriesStepsSeq battery.
static Trace radiusCore(const std::vector<double> &a, double x0,
                        bool factorialTail, bool grew, double scanR)
{
    Trace T;
    const int N = (int)a.size() - 1;
    auto D = [](double v) { return math::formatNumber(v); };
    // sample four REAL indices of the chain: fixed labels clamped with
    // min() used to print c_8 values under a c_20 label
    std::vector<int> idx = { 1, 5, 20, 50 };
    if (N < 50)
    {
        idx = { 1, std::max(2, N / 4), std::max(3, N / 2), N };
        idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
    }
    {
        std::string st = "coefficients: ";
        std::string sx;
        for (size_t q = 0; q < idx.size(); ++q)
        {
            if (q)
            {
                st += ", ";
                sx += "\\;, ";
            }
            st += "c_" + std::to_string(idx[q]) + " = " + D(a[size_t(idx[q])]);
            sx += "c_{" + std::to_string(idx[q]) + "} = " + D(a[size_t(idx[q])]);
        }
        T.steps.push_back({ st, sx });
    }

    double R = 0.0;
    std::string method;
    if (grew)
    {
        T.steps.push_back({ "c_n overflows: coefficients grow faster than any "
                            "geometric sequence",
                            "|c_n| \\to \\infty" });
        method = "coefficients blow up";
    }
    else if (factorialTail)
    {
        T.steps.push_back({ "factorial-like decay: |c_(k+1)/c_k| -> 0",
                            "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to 0" });
        R = std::numeric_limits<double>::infinity();
        method = "ratio tends to 0 (factorial-like coefficients)";
    }
    else
    {
        // Parity/sparsity check: Taylor series of 1/(1-x^2) style functions
        // have every other coefficient 0 - ratio tests on those are noise,
        // the root test on the surviving terms is what students do.
        const int k0 = std::max(2, N / 4);
        // Super-geometric decay truncates the chain to zero mid-way (1/n!):
        // that is factorial-like tail, NOT a parity pattern.
        int lastNZ = 0;
        for (int k = 1; k <= N; ++k)
            if (a[size_t(k)] != 0.0)
                lastNZ = k;
        if (lastNZ >= 5 && lastNZ <= N - 3)
        {
            T.steps.push_back({ "coefficients drop to 0 past k = " +
                                    std::to_string(lastNZ) +
                                    " (faster than any geometric decay)",
                                "c_k = 0 \\text{ for } k > " + std::to_string(lastNZ) });
            R = std::numeric_limits<double>::infinity();
            method = "coefficients truncate (super-geometric decay)";
        }
        int zeros = 0, total = 0;
        for (int k = k0; k <= N; ++k)
        {
            ++total;
            if (a[size_t(k)] == 0.0)
                ++zeros;
        }
        const bool sparse = total > 3 && zeros * 10 >= total * 3;
        const bool shortChain = N < 30;
        if (sparse && method.empty())
            T.steps.push_back({ "many zero coefficients (parity pattern): "
                                "using the root test on the surviving terms",
                                "\\text{sparse coefficients: root test}" });
        if (!sparse && method.empty())
        {
            std::vector<double> ratios;
            for (int k = k0; k <= N - 1; ++k)
            {
                const double ak = std::fabs(a[size_t(k)]);
                if (ak == 0.0)
                    continue;
                ratios.push_back(std::fabs(a[size_t(k) + 1]) / ak);
            }
            const size_t need = std::max<size_t>(4, ratios.empty() ? 0 : 4);
            if (ratios.size() >= need)
            {
                // L from the TAIL (the head only feeds trend detection).
                const size_t tail0 = ratios.size() * 2 / 5;
                double Lr = 0.0;
                for (size_t i = tail0; i < ratios.size(); ++i)
                    Lr += ratios[i];
                Lr /= double(ratios.size() - tail0);
                const size_t q = std::max<size_t>(2, ratios.size() / 4);
                double early = 0.0, late = 0.0;
                for (size_t i = 0; i < q; ++i)
                    early += ratios[i];
                for (size_t i = ratios.size() - q; i < ratios.size(); ++i)
                    late += ratios[i];
                early /= double(q);
                late /= double(q);
                if (late < 0.6 * early && late < 0.05)
                {
                    T.steps.push_back(
                        { "coefficient ratios keep shrinking (" + D(early) +
                              " -> " + D(late) + "): L = 0, factorial-like decay",
                          "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to 0" });
                    R = std::numeric_limits<double>::infinity();
                    method = "ratio tends to 0 (factorial-like coefficients)";
                }
                else if (N < 30 && late < 0.55 * early)
                {
                    T.steps.push_back(
                        { "short chain: ratios still shrinking (" + D(early) +
                              " -> " + D(late) + "): treated as factorial-like, L = 0",
                          "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to 0" });
                    R = std::numeric_limits<double>::infinity();
                    method = "shrinking ratios in the Taylor chain (L = 0)";
                }
                else
                {
                    double rmin = ratios.front(), rmax = ratios.front();
                    for (double v : ratios)
                    {
                        rmin = std::min(rmin, v);
                        rmax = std::max(rmax, v);
                    }
                    const bool settled = N >= 30 || rmax - rmin <= 0.12 * Lr;
                    if (!settled && late > early + 0.02)
                        T.steps.push_back(
                            { "ratios still climbing toward 1 (" + D(early) +
                                  " -> " + D(late) + "): inconclusive",
                              "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to 1" });
                    else
                    {
                        T.steps.push_back(
                            { "ratio test on coefficients: |c_(k+1)/c_k| ~ " + D(Lr),
                              "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to L = " + D(Lr) });
                        if (Lr < 0.97 || Lr > 1.03)
                        {
                            R = 1.0 / Lr;
                            method = "ratio test on |c_n|: R = 1/L";
                        }
                    }
                }
            }
        }
        if (method.empty() && shortChain && scanR <= 0.0)
            T.steps.push_back({ "no real singularity and short chain: any complex "
                                "singularity also limits R - trusting the root test",
                                "\\text{root test decides (complex singularities possible)}" });
        if (method.empty() && shortChain && scanR > 0.0)
        {
            R = scanR;
            method = "distance to the nearest singularity of f";
            T.steps.push_back({ "radius = distance to nearest singularity: " +
                                    D(R) + " (coefficient chain too short to decide)",
                                "R = " + D(R) + "\\text{: nearest singularity}" });
        }
        if (method.empty())
        {
            int kn = N;
            while (kn > 1 && a[size_t(kn)] == 0.0)
                --kn;
            const double Lroot =
                std::pow(std::fabs(a[size_t(kn)]), 1.0 / double(kn));
            T.steps.push_back({ "root test: |c_" + std::to_string(kn) +
                                    "|^(1/" + std::to_string(kn) + ") ~ " + D(Lroot),
                                "|c_n|^{1/n} \\to " + D(Lroot) });
            if (Lroot < 0.98)
            {
                R = 1.0 / Lroot;
                method = "root test on |c_n|: R = 1/L";
            }
            else if (Lroot > 1.02)
            {
                method = "root test: coefficients grow (L > 1)";
            }
            else
            {
                R = 1.0;
                method = "ratio and root both tend to 1";
            }
        }
        if (R > 0.0 && R < 1e9)
        {
            if (std::fabs(R - std::round(R)) <= 0.0075 * R)
                R = std::round(R);
            else if (std::fabs(R * 2.0 - std::round(R * 2.0)) <= 0.015 * R)
                R = std::round(R * 2.0) / 2.0;
        }
    }

    if (std::isinf(R))
    {
        T.ok = true;
        T.result = "R = infinity: the series converges for every real x (" +
                   method + ")";
        T.resultTex = "R = \\infty:\\;\\text{converges for all } x";
        return T;
    }
    if (R == 0.0)
    {
        T.ok = true;
        T.result = "R = 0: the series converges only at x = " + D(x0) +
                   " (" + method + ")";
        T.resultTex = "R = 0:\\;\\text{converges only at } x_0";
        return T;
    }

    const double lo = x0 - R, hi = x0 + R;
    auto endpoint = [&](double x)
    {
        const double base = x - x0;
        std::vector<double> e(a.size());
        double pw = 1.0;
        for (size_t k = 1; k < a.size(); ++k)
        {
            pw *= base;
            e[k] = a[k] * pw;
        }
        Trace t2 = seriesStepsSeq(e);
        T.steps.push_back(
            { "endpoint x = " + D(x) + ": " +
                  (t2.ok ? t2.result : "standard tests failed: " + t2.error),
              "\\text{at } x = " + D(x) + ":\\;" +
                  (t2.ok && !t2.resultTex.empty()
                       ? t2.resultTex : "\\text{inconclusive}") });
        if (!t2.ok)
            return std::string("undecided (") + t2.error + ")";
        return std::string(t2.result.find("diverges") != std::string::npos
                               ? "diverges" : "converges");
    };
    const std::string vh = endpoint(hi);
    const std::string vl = endpoint(lo);
    T.ok = true;
    T.result = "R = " + D(R) + " (" + method + "): converges for |x - " +
               D(x0) + "| < " + D(R) + ", i.e. " + D(lo) + " < x < " + D(hi) +
               "; at x = " + D(hi) + ": " + vh + "; at x = " + D(lo) + ": " + vl;
    T.resultTex = "R = " + D(R) + "\\;,\\quad |x - x_0| < R";
    return T;
}

Trace radiusSteps(const std::string &cSrc, double x0)
{
    Trace pre;  // compile errors surface directly
    math::Expression f;
    std::string err;
    if (!f.compile(cSrc, true, err))
    {
        Trace T;
        T.error = "compile: " + err;
        return T;
    }
    (void)pre;
    const int N = 400;
    std::vector<double> a(size_t(N) + 1, 0.0);
    bool factorialTail = false;
    bool grew = false;
    for (int n = 1; n <= N; ++n)
    {
        bool ok = false;
        a[size_t(n)] = f.evaluate(double(n), ok);
        if (!ok || std::isnan(a[size_t(n)]))
        {
            if (n > 5 && std::isfinite(a[size_t(n) - 1]) &&
                std::fabs(a[size_t(n) - 1]) < 1e-15)
            {
                for (int k = n; k <= N; ++k)
                    a[size_t(k)] = 0.0;
                factorialTail = true;
                break;
            }
            Trace T;
            T.error = "c_n undefined at n = " + std::to_string(n);
            return T;
        }
        if (!std::isfinite(a[size_t(n)]))
        {
            grew = true;
            break;
        }
    }
    return radiusCore(a, x0, factorialTail, grew, -1.0);
}

// Taylor series of f at x0 as a power series: builds the chain of
// derivatives (to order 12), prints the polynomial, then analyzes the
// coefficient sequence for the radius and checks it against the nearest
// undefined/blowing-up point of f found by scanning away from x0.
Trace taylorSeriesSteps(const std::string &fSrc, double x0)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(fSrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
    const int N = 8;  // chain cost roughly doubles per order; 8 is the cap
    std::unique_ptr<math::Expression> cur;
    std::vector<double> c;  // c[k] = f^(k)(x0)/k!, k = 0..N
    double fact = 1.0;
    for (int k = 0; k <= N; ++k)
    {
        if (k > 0)
        {
            std::unique_ptr<math::Expression> nxt(
                k == 1 ? new math::Expression(f.differentiate(err))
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
        const math::Expression &cf = k == 0 ? f : *cur;
        bool ok = false;
        const double v = cf.evaluate(x0, ok);
        if (!ok || !std::isfinite(v))
        {
            T.error = "f^(" + std::to_string(k) + ")(x0) is undefined";
            return T;
        }
        c.push_back(v / fact);
    }
    auto D = [](double v) { return math::formatNumber(v); };
    // print the polynomial
    {
        std::string poly, polyTex;
        std::string b = x0 == 0.0 ? "x" : "(x-" + D(x0) + ")";
        std::string bTex = x0 == 0.0 ? "x"
            : "(x - " + D(x0) + ")";
        for (int k = 0; k <= N; ++k)
        {
            const double cv = c[size_t(k)];
            if (std::fabs(cv) < 1e-14)
                continue;
            const std::string acv = D(std::fabs(cv));
            if (poly.empty())
                poly = (cv < 0 ? "-" : "") + (k == 0 ? acv : acv + "*" + b + (k == 1 ? "" : "^" + std::to_string(k)));
            else
                poly += (cv < 0 ? " - " : " + ") + (k == 0 ? acv : acv + "*" + b + (k == 1 ? "" : "^" + std::to_string(k)));
            const std::string tc = k == 0 ? acv
                : acv + bTex + (k == 1 ? "" : "^{" + std::to_string(k) + "}");
            if (polyTex.empty())
                polyTex = (cv < 0 ? "-" : "") + tc;
            else
                polyTex += (cv < 0 ? " - " : " + ") + tc;
        }
        T.steps.push_back({ "Taylor coefficients c_k = f^(k)(x0)/k! give: " + poly,
                            "\\sum_k \\dfrac{f^{(k)}(x_0)}{k!}(x-x_0)^k = " + polyTex });
    }
    // nearest singularity on the real line: coarse scan then bisection
    double scanR = -1.0;
    {
        auto bad = [&](double s)
        {
            bool ok = false;
            const double v = f.evaluate(s, ok);
            if (!ok || std::isnan(v) || !std::isfinite(v))
                return true;
            if (std::fabs(v) < 1e6)
                return false;
            // huge but finite: a pole flips sign ACROSS the point; an
            // entire function (exp) just grows - growth is not a singularity
            bool ol = false, orr = false;
            const double vl = f.evaluate(s - 1e-4, ol);
            const double vr = f.evaluate(s + 1e-4, orr);
            if (!ol || !orr || std::isnan(vl) || std::isnan(vr))
                return true;
            if (std::fabs(vl) > 1e4 && std::fabs(vr) > 1e4)
                return (vl > 0.0) != (vr > 0.0);
            return (v > 0.0) != (vr > 0.0);
        };
        double lo = 0.0, hi = -1.0;
        for (double r = 0.02; r <= 30.0; r *= 1.05)
        {
            if (bad(x0 + r) || bad(x0 - r))
            {
                lo = r / 1.05;
                hi = r;
                break;
            }
        }
        if (hi > 0)
        {
            for (int it = 0; it < 60; ++it)
            {
                const double mid = 0.5 * (lo + hi);
                if (bad(x0 + mid) || bad(x0 - mid))
                    hi = mid;
                else
                    lo = mid;
            }
            scanR = 0.5 * (lo + hi);
            if (std::fabs(scanR - std::round(scanR)) <= 1e-6 * scanR)
                scanR = std::round(scanR);
            T.steps.push_back(
                { "singularity scan: f stops being finite at distance ~" +
                      D(scanR) + " from x0",
                  "\\text{nearest singularity at distance } \\approx " + D(scanR) });
        }
        else
        {
            T.steps.push_back({ "singularity scan: f stays finite within distance 30",
                                "\\text{no real singularity within 30}" });
        }
    }

    // radius analysis on c_1..c_N (c_0 never affects the radius)
    std::vector<double> a(size_t(N) + 1, 0.0);
    for (int k = 1; k <= N; ++k)
        a[size_t(k)] = c[size_t(k)];
    Trace r = radiusCore(a, x0, false, false, scanR);
    T.steps.insert(T.steps.end(), r.steps.begin(), r.steps.end());
    T.ok = r.ok;
    T.error = r.error;
    T.result = r.result;
    T.resultTex = "f(x) \\sim " + T.steps[0].latex.substr(
                       T.steps[0].latex.find('=') + 1) +
                  ",\\quad " + r.resultTex;
    return T;
}

} // namespace series
