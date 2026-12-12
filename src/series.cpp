// series.cpp - implementation with hand-method traces (ASCII text, LaTeX
// arms, cp1252-safe like every other engine trace).
#include "series.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>

#include "expression.h"

namespace series {

Trace seriesSteps(const std::string &exprSource)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(exprSource, true, err))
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
        { "terms: a_1 = " + D(a[1]) + ", a_10 = " + D(a[10]) +
              ", a_100 = " + D(a[100]) + ", a_400 = " + D(a[N]),
          "a_1 = " + D(a[1]) + ",\\; a_{10} = " + D(a[10]) +
              ",\\; a_{100} = " + D(a[100]) + ",\\; a_{400} = " + D(a[N]) });

    // 1) term test
    if (std::fabs(a[N]) > 0.05 &&
        std::fabs(a[N]) >= 0.99 * std::fabs(a[N - 10]))
    {
        T.ok = true;
        T.result = "diverges (term test: a_n -> " + D(a[N]) +
                   ", not 0)";
        T.resultTex = "a_n \\not\\to 0 \\Rightarrow \\text{diverges}";
        T.steps.push_back({ "term test: a_n does not tend to 0",
                            "\\lim a_n \\ne 0" });
        return T;
    }
    T.steps.push_back({ "term test: a_400 is small, no verdict yet",
                        "a_n \\to 0 \\text{ (necessary only)}" });

    // 2) ratio test
    double L = 0.0;
    int cnt = 0;
    for (int k = 100; k <= N - 1; ++k)
    {
        const double ak = std::fabs(a[size_t(k)]);
        if (ak == 0.0)
            continue;
        L += std::fabs(a[size_t(k) + 1]) / ak;
        ++cnt;
    }
    const bool haveRatio = cnt > 50;
    if (haveRatio)
    {
        L /= double(cnt);
        T.steps.push_back(
            { "ratio test: |a_(k+1)/a_k| ~ " + D(L),
              "\\left|\\dfrac{a_{k+1}}{a_k}\\right| \\to L = " + D(L) });
        if (L < 0.97)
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
        if (L > 1.03)
        {
            T.ok = true;
            T.result = "diverges (ratio test: L = " + D(L) + " > 1)";
            T.resultTex = "L = " + D(L) + " > 1 \\Rightarrow \\text{diverges}";
            return T;
        }
        T.steps.push_back({ "ratio L ~ 1: inconclusive", "L \\approx 1" });
    }

    // 3) root test (mainly catches n-th power forms)
    const double R = std::pow(std::fabs(a[N]), 1.0 / double(N));
    T.steps.push_back({ "root test: |a_400|^(1/400) ~ " + D(R),
                        "|a_N|^{1/N} \\to " + D(R) });
    if (R < 0.97)
    {
        T.ok = true;
        T.result = "converges (root test: L = " + D(R) + " < 1)";
        T.resultTex = "|a_N|^{1/N} < 1 \\Rightarrow \\text{converges}";
        return T;
    }
    if (R > 1.03)
    {
        T.ok = true;
        T.result = "diverges (root test: L = " + D(R) + " > 1)";
        T.resultTex = "|a_N|^{1/N} > 1 \\Rightarrow \\text{diverges}";
        return T;
    }

    // 4) Leibniz alternating test
    bool alternating = true, monotone = true;
    for (int k = 50; k <= N; ++k)
    {
        if (a[size_t(k)] * a[size_t(k) - 1] >= 0.0)
            alternating = false;
        if (std::fabs(a[size_t(k)]) >
            std::fabs(a[size_t(k) - 1]) + 1e-15)
            monotone = false;
    }
    if (alternating && monotone)
    {
        // absolute behaviour via p-fit
        double p = 0.0;
        if (std::fabs(a[size_t(N)]) > 1e-15 &&
            std::fabs(a[size_t(N) / 2]) > 1e-15)
            p = std::log(std::fabs(a[size_t(N) / 2]) /
                         std::fabs(a[size_t(N)])) /
                std::log(2.0);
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

    // 5) comparison with p-series: fit p from a_200 vs a_400
    if (std::fabs(a[size_t(N)]) > 1e-15 &&
        std::fabs(a[size_t(N) / 2]) > 1e-15)
    {
        const double p = std::log(std::fabs(a[size_t(N) / 2]) /
                                  std::fabs(a[size_t(N)])) /
                         std::log(2.0);
        T.steps.push_back(
            { "p-fit from a_200/a_400: p ~ " + D(p) +
                  " (compare with 1/n^p)",
              "\\dfrac{a_{200}}{a_{400}} = 2^{p},\\; p \\approx " + D(p) });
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
        else
        {
            T.ok = true;
            T.result = "diverges (comparison with p-series, p = " + D(p) +
                       " <= 1: harmonic-type tail)";
            T.resultTex = "p = " + D(p) +
                          " \\le 1 \\Rightarrow \\text{diverges}";
            return T;
        }
    }
    T.ok = true;
    T.result = "standard tests are inconclusive (L ~ 1)";
    T.resultTex = "\\text{tests inconclusive}";
    return T;
}


Trace radiusSteps(const std::string &cSrc, double x0)
{
    Trace T;
    math::Expression f;
    std::string err;
    if (!f.compile(cSrc, true, err))
    {
        T.error = "compile: " + err;
        return T;
    }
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
            T.error = "c_n undefined at n = " + std::to_string(n);
            return T;
        }
        if (!std::isfinite(a[size_t(n)]))
        {
            grew = true;
            break;
        }
    }
    auto D = [](double v) { return math::formatNumber(v); };
    auto F = [](double v)
    {
        std::ostringstream os;
        os << std::setprecision(12) << v;
        return os.str();
    };
    T.steps.push_back(
        { "coefficients: c_1 = " + D(a[1]) + ", c_5 = " + D(a[5]) +
              ", c_20 = " + D(a[20]) + ", c_50 = " + D(a[50]),
          "c_1 = " + D(a[1]) + "\\;, c_{5} = " + D(a[5]) +
              "\\;, c_{20} = " + D(a[20]) + "\\;, c_{50} = " + D(a[50]) });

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
        std::vector<double> ratios;
        for (int k = 20; k <= N - 1; ++k)
        {
            const double ak = std::fabs(a[size_t(k)]);
            if (ak == 0.0)
                continue;
            ratios.push_back(std::fabs(a[size_t(k) + 1]) / ak);
        }
        if (ratios.size() > 50)
        {
            // L from the TAIL of the ratio sequence (the head is only for
            // trend detection: early ratios of poly*x^n forms are biased).
            double Lr = 0.0;
            const size_t tail0 = ratios.size() * 2 / 5;
            for (size_t i = tail0; i < ratios.size(); ++i)
                Lr += ratios[i];
            Lr /= double(ratios.size() - tail0);
            // shrinking ratio window = factorial-like decay, L is really 0
            const size_t q = ratios.size() / 4;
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
            else
            {
                T.steps.push_back(
                    { "ratio test on coefficients: |c_(k+1)/c_k| ~ " + D(Lr),
                      "\\left|\\dfrac{c_{k+1}}{c_k}\\right| \\to L = " + D(Lr) });
            }
            if (method.empty() && (Lr < 0.97 || Lr > 1.03))
            {
                R = 1.0 / Lr;
                method = "ratio test on |c_n|: R = 1/L";
            }
        }
        if (method.empty())
        {
            const double Lroot =
                std::pow(std::fabs(a[size_t(N)]), 1.0 / double(N));
            T.steps.push_back({ "root test: |c_400|^(1/400) ~ " + D(Lroot),
                                "|c_N|^{1/N} \\to " + D(Lroot) });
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
        Trace t2 = seriesSteps("(" + cSrc + ")*(" + F(base) + ")^x");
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

} // namespace series
