// series.cpp - implementation with hand-method traces (ASCII text, LaTeX
// arms, cp1252-safe like every other engine trace).
#include "series.h"

#include <cmath>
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
        if (ak < 1e-15)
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

} // namespace series
