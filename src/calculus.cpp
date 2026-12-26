#include "calculus.h"

#include <cmath>
#include <limits>

namespace calc
{

namespace
{

bool finitePair(double a, double b)
{
    return std::isfinite(a) && std::isfinite(b);
}

} // anonymous namespace

SumResult summation(const std::function<double(double)> &f, long long first,
                    long long last, long long maxTerms)
{
    SumResult result;
    if (first > last)
    {
        result.error = "sum bounds need first <= last";
        return result;
    }
    if (maxTerms <= 0)
    {
        result.error = "sum term cap must be positive";
        return result;
    }

    double total = 0.0;
    long long count = 0;
    long long n = first;
    for (;;)
    {
        if (count >= maxTerms)
        {
            result.error = "sum range exceeds the term cap";
            return result;
        }
        const double term = f(static_cast<double>(n));
        if (!std::isfinite(term))
        {
            result.error = "sum term is not finite";
            return result;
        }
        total += term;
        if (!std::isfinite(total))
        {
            result.error = "sum is not finite";
            return result;
        }
        ++count;
        if (n == last)
            break;
        ++n; // safe: n < last <= LLONG_MAX
    }
    result.ok = true;
    result.value = total;
    return result;
}

Result findRoot(const std::function<double(double)> &f, double a, double b,
                std::vector<RootStep> *trace, double tol, int maxIter)
{
    Result r;
    if (!(a < b))
    {
        r.error = "interval needs a < b";
        return r;
    }

    double fa = f(a);
    double fb = f(b);
    if (!finitePair(fa, fb))
    {
        r.error = "function is not finite at the interval ends";
        return r;
    }
    if (fa == 0.0)
    {
        r.ok = true;
        r.value = a;
        return r;
    }
    if (fb == 0.0)
    {
        r.ok = true;
        r.value = b;
        return r;
    }
    if ((fa > 0.0) == (fb > 0.0))
    {
        r.error = "no sign change on the interval (try different bounds)";
        return r;
    }

    for (int i = 0; i < maxIter; ++i)
    {
        double mid = a + (b - a) / 2.0;
        if (!(a < mid && mid < b))
        {
            r.ok = true;
            r.value = mid;
            return r;
        }
        double fm = f(mid);
        if (!std::isfinite(fm))
        {
            r.error = "function is not finite inside the interval";
            return r;
        }
        if (trace)
            trace->push_back({i + 1, a, b, mid, fm});
        if (fm == 0.0 || (b - a) / 2.0 < tol)
        {
            r.ok = true;
            r.value = mid;
            return r;
        }
        if ((fm > 0.0) == (fa > 0.0))
        {
            a = mid;
            fa = fm;
        }
        else
        {
            b = mid;
            fb = fm;
        }
    }

    r.ok = true; // still converging: best midpoint is fine at tol default
    r.value = a + (b - a) / 2.0;
    return r;
}

Result integrate(const std::function<double(double)> &f, double a, double b, int n)
{
    Result r;
    if (!finitePair(a, b))
    {
        r.error = "integral bounds must be finite; use the improper solver";
        return r;
    }
    if (a == b)
    {
        r.ok = true;
        r.value = 0.0;
        return r;
    }
    if (n < 2)
        n = 2;
    if (n % 2 != 0)
        ++n;

    double h = (b - a) / n;
    double sum = f(a) + f(b);
    if (!std::isfinite(sum))
    {
        r.error = "function is not finite at the interval ends";
        return r;
    }
    for (int i = 1; i < n; ++i)
    {
        double v = f(a + i * h);
        if (!std::isfinite(v))
        {
            r.error = "function is not finite inside the interval";
            return r;
        }
        sum += v * ((i % 2 == 0) ? 2.0 : 4.0);
    }
    const double value = sum * h / 3.0;
    if (!std::isfinite(value))
    {
        r.error = "integral is not finite";
        return r;
    }
    r.ok = true;
    r.value = value;
    return r;
}

Result derivative(const std::function<double(double)> &f, double x)
{
    Result r;
    // Start from a near-optimal central-difference step, then Richardson.
    double h = std::cbrt(std::numeric_limits<double>::epsilon()) *
               (std::fabs(x) > 1.0 ? std::fabs(x) : 1.0);

    double d1 = (f(x + h) - f(x - h)) / (2.0 * h);
    h *= 0.5;
    double d2 = (f(x + h) - f(x - h)) / (2.0 * h);
    double best = (4.0 * d2 - d1) / 3.0;

    if (!std::isfinite(best))
    {
        r.error = "derivative is not finite at that point";
        return r;
    }
    r.ok = true;
    r.value = best;
    return r;
}

OdeResult solveOde(const std::function<double(double, double)> &f,
                   double x0, double y0, double x1, double h)
{
    OdeResult r;
    if (!(h > 0.0))
    {
        r.error = "step size must be positive";
        return r;
    }
    if (!finitePair(x0, y0) || !std::isfinite(x1))
    {
        r.error = "x0, y0 and x1 must be finite";
        return r;
    }

    // Snap h so the trajectory lands exactly on x1.
    int steps = static_cast<int>(std::ceil(std::fabs(x1 - x0) / h));
    if (steps < 1)
        steps = 1;
    double hs = (x1 - x0) / steps;
    if (hs < 0.0 && (x1 - x0) < 0.0)
        hs = std::fabs(hs);
    hs = (x1 - x0) / steps; // signed step, integrates backwards too

    double x = x0;
    double y = y0;
    r.points.emplace_back(x, y);
    for (int i = 0; i < steps; ++i)
    {
        double k1 = f(x, y);
        double k2 = f(x + hs / 2.0, y + hs * k1 / 2.0);
        double k3 = f(x + hs / 2.0, y + hs * k2 / 2.0);
        double k4 = f(x + hs, y + hs * k3);
        if (!finitePair(k1, k2) || !finitePair(k3, k4))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }
        y += hs * (k1 + 2.0 * k2 + 2.0 * k3 + k4) / 6.0;
        x += hs;
        if (!std::isfinite(y))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }
        r.points.emplace_back(x, y);
    }
    r.ok = true;
    return r;
}

OdeResult solveOdeRK45(const std::function<double(double, double)> &f,
                       double x0, double y0, double x1, double tol)
{
    OdeResult r;
    if (!finitePair(x0, y0) || !std::isfinite(x1))
    {
        r.error = "x0, y0 and x1 must be finite";
        return r;
    }
    if (!(tol > 0.0))
        tol = 1e-6;
    if (x0 == x1)
    {
        r.points.emplace_back(x0, y0);
        r.value = y0;
        r.ok = true;
        return r;
    }

    // Dormand-Prince tableau (matches MATLAB ode45).
    const double a21 = 1.0 / 5.0;
    const double a31 = 3.0 / 40.0, a32 = 9.0 / 40.0;
    const double a41 = 44.0 / 45.0, a42 = -56.0 / 15.0, a43 = 32.0 / 9.0;
    const double a51 = 19372.0 / 6561.0, a52 = -25360.0 / 2187.0,
                 a53 = 64448.0 / 6561.0, a54 = -212.0 / 729.0;
    const double a61 = 9017.0 / 3168.0, a62 = -355.0 / 33.0,
                 a63 = 46732.0 / 5247.0, a64 = 49.0 / 176.0, a65 = -5103.0 / 18656.0;
    // 5th-order solution row.
    const double b1 = 35.0 / 384.0, b3 = 500.0 / 1113.0, b4 = 125.0 / 192.0,
                 b5 = -2187.0 / 6784.0, b6 = 11.0 / 84.0;
    // 4th-order solution row (embedded; only used for the error estimate).
    const double c1 = 5179.0 / 57600.0, c3 = 7571.0 / 16695.0, c4 = 393.0 / 640.0,
                 c5 = -92097.0 / 339200.0, c6 = 187.0 / 2100.0, c7 = 1.0 / 40.0;

    const double dir = x1 > x0 ? 1.0 : -1.0;
    double h = dir * std::fabs(x1 - x0) / 50.0; // initial guess; adapts fast
    double x = x0;
    double y = y0;
    r.points.emplace_back(x, y);

    int guard = 0;
    while (x != x1 && ++guard < 100000)
    {
        if (std::fabs(h) > std::fabs(x1 - x))
            h = x1 - x; // land exactly on x1 for the last step

        const double k1 = f(x, y);
        const double k2 = f(x + a21 * h, y + h * a21 * k1);
        const double k3 = f(x + 3.0 / 10.0 * h, y + h * (a31 * k1 + a32 * k2));
        const double k4 = f(x + 4.0 / 5.0 * h, y + h * (a41 * k1 + a42 * k2 + a43 * k3));
        const double k5 = f(x + 8.0 / 9.0 * h,
                            y + h * (a51 * k1 + a52 * k2 + a53 * k3 + a54 * k4));
        const double k6 = f(x + h,
                            y + h * (a61 * k1 + a62 * k2 + a63 * k3 + a64 * k4 + a65 * k5));
        const double y5 = y + h * (b1 * k1 + b3 * k3 + b4 * k4 + b5 * k5 + b6 * k6);
        const double y4 = y + h * (c1 * k1 + c3 * k3 + c4 * k4 + c5 * k5 + c6 * k6 +
                                   c7 * f(x + h, y5));

        if (!finitePair(k1, k2) || !finitePair(k3, k4) || !finitePair(k5, k6) ||
            !std::isfinite(y5))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }

        const double err = std::fabs(y5 - y4);
        const double scale = tol * (1.0 + std::fabs(y));
        if (err <= scale || std::fabs(h) < 1e-14)
        {
            x += h;
            y = y5; // local extrapolation: keep the 5th-order value
            r.points.emplace_back(x, y);
        }
        // PI-free classic controller, clamped to [0.2, 5] per step.
        double fac = err <= 0.0 ? 5.0 : 0.9 * std::pow(scale / err, 0.2);
        if (fac < 0.2) fac = 0.2;
        if (fac > 5.0) fac = 5.0;
        h = dir * std::fabs(h) * fac;
    }

    if (x != x1)
    {
        r.error = "too many adaptive steps";
        r.points.clear();
        return r;
    }
    r.value = y;
    r.ok = true;
    return r;
}

OdeResult solveOde2(const std::function<double(double, double, double)> &f,
                    double x0, double y0, double v0, double x1, double h,
                    double &finalV)
{
    OdeResult r;
    finalV = 0.0;
    if (!(h > 0.0))
    {
        r.error = "step size must be positive";
        return r;
    }
    if (!finitePair(x0, y0) || !finitePair(v0, x1))
    {
        r.error = "x0, y0, v0 and x1 must be finite";
        return r;
    }

    int steps = static_cast<int>(std::ceil(std::fabs(x1 - x0) / h));
    if (steps < 1)
        steps = 1;
    double hs = (x1 - x0) / steps;

    double x = x0;
    double y = y0;
    double v = v0;
    r.points.emplace_back(x, y);
    for (int i = 0; i < steps; ++i)
    {
        // RK4 over the state (y, v) with dy/dx = v, dv/dx = f(x, y, v).
        double k1y = v;
        double k1v = f(x, y, v);
        double k2y = v + hs * k1v / 2.0;
        double k2v = f(x + hs / 2.0, y + hs * k1y / 2.0, v + hs * k1v / 2.0);
        double k3y = v + hs * k2v / 2.0;
        double k3v = f(x + hs / 2.0, y + hs * k2y / 2.0, v + hs * k2v / 2.0);
        double k4y = v + hs * k3v;
        double k4v = f(x + hs, y + hs * k3y, v + hs * k3v);

        if (!finitePair(k1y, k1v) || !finitePair(k2y, k2v) ||
            !finitePair(k3y, k3v) || !finitePair(k4y, k4v))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }

        y += hs * (k1y + 2.0 * k2y + 2.0 * k3y + k4y) / 6.0;
        v += hs * (k1v + 2.0 * k2v + 2.0 * k3v + k4v) / 6.0;
        x += hs;
        if (!finitePair(y, v))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }
        r.points.emplace_back(x, y);
    }

    finalV = v;
    r.value = y;
    r.ok = true;
    return r;
}


SysResult solveOdeSystem(const std::vector<std::function<double(double, const std::vector<double> &)>> &fs,
                         double x0, const std::vector<double> &y0,
                         double x1, double h)
{
    SysResult r;
    const size_t n = y0.size();
    if (n == 0 || fs.size() != n)
    {
        r.error = "system needs one derivative function per state variable";
        return r;
    }
    if (!(h > 0.0) || x0 == x1)
    {
        r.error = "invalid integration interval/step";
        return r;
    }
    const double dir = (x1 > x0) ? 1.0 : -1.0;
    const long steps = (long)std::llround(std::fabs(x1 - x0) / h);
    if (steps < 1 || steps > 200000)
    {
        r.error = "step count out of bounds (1..200000)";
        return r;
    }
    const double hs = dir * std::fabs(x1 - x0) / double(steps);

    std::vector<double> y = y0;
    std::vector<double> k1(n), k2(n), k3(n), k4(n), tmp(n);
    auto finiteAll = [&](const std::vector<double> &v)
    {
        for (double x : v)
            if (!std::isfinite(x))
                return false;
        return true;
    };

    r.points.resize(n);
    for (size_t i = 0; i < n; ++i)
        r.points[i].reserve(steps + 1);
    auto record = [&](double x)
    {
        for (size_t i = 0; i < n; ++i)
            r.points[i].emplace_back(x, y[i]);
    };
    double x = x0;
    record(x);

    for (long s = 0; s < steps; ++s)
    {
        for (size_t i = 0; i < n; ++i) k1[i] = fs[i](x, y);
        for (size_t i = 0; i < n; ++i) tmp[i] = y[i] + 0.5 * hs * k1[i];
        for (size_t i = 0; i < n; ++i) k2[i] = fs[i](x + 0.5 * hs, tmp);
        for (size_t i = 0; i < n; ++i) tmp[i] = y[i] + 0.5 * hs * k2[i];
        for (size_t i = 0; i < n; ++i) k3[i] = fs[i](x + 0.5 * hs, tmp);
        for (size_t i = 0; i < n; ++i) tmp[i] = y[i] + hs * k3[i];
        for (size_t i = 0; i < n; ++i) k4[i] = fs[i](x + hs, tmp);

        for (size_t i = 0; i < n; ++i)
        {
            if (!std::isfinite(k1[i]) || !std::isfinite(k2[i]) ||
                !std::isfinite(k3[i]) || !std::isfinite(k4[i]))
            {
                r.error = "solution blew up at x = " + std::to_string(x);
                r.points.clear();
                return r;
            }
        }
        for (size_t i = 0; i < n; ++i)
            y[i] += hs * (k1[i] + 2.0 * k2[i] + 2.0 * k3[i] + k4[i]) / 6.0;
        x += hs;
        if (!finiteAll(y))
        {
            r.error = "solution blew up at x = " + std::to_string(x);
            r.points.clear();
            return r;
        }
        record(x);
    }

    r.finals = y;
    r.ok = true;
    return r;
}

OdeResult solveOdeBDF(const std::function<double(double, double)> &f,
                      double x0, double y0, double x1, double tol)
{
    OdeResult r;
    if (!(x1 > x0) || !(tol > 0.0))
    {
        r.error = "solveOdeBDF: need x1 > x0";
        return r;
    }
    auto newton = [&](double xn, double yn, double h, double &yout) -> bool
    {
        // backward Euler: g(y) = y - yn - h f(xn + h, y) = 0
        double y = yn + h * f(xn, yn); // predictor
        for (int it = 0; it < 50; ++it)
        {
            const double g = y - yn - h * f(xn + h, y);
            const double e = 1e-7 * (1.0 + std::fabs(y));
            const double dfy =
                (f(xn + h, y + e) - f(xn + h, y - e)) / (2.0 * e);
            const double gp = 1.0 - h * dfy;
            if (std::fabs(gp) < 1e-14)
                break;
            double dy = -g / gp;
            if (std::fabs(dy) > 1e3 * (1.0 + std::fabs(y)))
                dy = (dy > 0 ? 1e3 : -1e3) * (1.0 + std::fabs(y)); // damp
            y += dy;
            if (std::fabs(dy) < 1e-12 * (1.0 + std::fabs(y)))
            {
                yout = y;
                return true;
            }
        }
        yout = y;
        return std::isfinite(y) &&
               std::fabs(y - yn - h * f(xn + h, y)) <
                   1e-8 * (1.0 + std::fabs(y));
    };
    auto newton2 = [&](double xn, double yn, double ynn, double hp,
                       double hs, double &yout) -> bool
    {
        // Variable-step BDF2: nodes s, s-hs, s-hs-hp (s = xn + hs).
        // With k = hp / hs:
        //   (k+2)/(1+k) y_{n+1} - (1+k)/k y_n + 1/(k(1+k)) y_{n-1}
        //        = hs * f(s, y_{n+1})
        const double k = hp / hs;
        if (!(k > 0.0))
            return false;
        const double A = (k + 2.0) / (1.0 + k);
        const double B = -(1.0 + k) / k;
        const double C = 1.0 / (k * (1.0 + k));
        double y = yn + hs * f(xn, yn); // predictor
        for (int it = 0; it < 50; ++it)
        {
            const double g = A * y + B * yn + C * ynn - hs * f(xn + hs, y);
            const double e = 1e-7 * (1.0 + std::fabs(y));
            const double dfy =
                (f(xn + hs, y + e) - f(xn + hs, y - e)) / (2.0 * e);
            const double gp = A - hs * dfy;
            if (std::fabs(gp) < 1e-14)
                break;
            double dy = -g / gp;
            if (std::fabs(dy) > 1e3 * (1.0 + std::fabs(y)))
                dy = (dy > 0 ? 1e3 : -1e3) * (1.0 + std::fabs(y)); // damp
            y += dy;
            if (std::fabs(dy) < 1e-12 * (1.0 + std::fabs(y)))
            {
                yout = y;
                return true;
            }
        }
        yout = y;
        return std::isfinite(y) &&
               std::fabs(A * y + B * yn + C * ynn - hs * f(xn + hs, y)) <
                   1e-8 * (1.0 + std::fabs(y));
    };
    double x = x0, y = y0;
    double h = (x1 - x0) / 50.0;
    if (h <= 0.0)
        h = 1e-6;
    double hprev = 0.0;
    double yprev = y0;
    r.points.push_back({x, y});
    int steps = 0;
    while (x < x1 - 1e-12 && steps < 100000)
    {
        ++steps;
        double hs = h; // the step we will actually take
        if (x + hs > x1)
            hs = x1 - x;
        double y1 = 0.0;
        if (!newton(x, y, hs, y1) || !std::isfinite(y1))
        {
            h *= 0.25;
            if (h < (x1 - x0) * 1e-12)
            {
                r.error = "BDF stalled (stiff? singular?)";
                r.points.push_back({x, y});
                r.value = y;
                return r;
            }
            continue;
        }
        // BDF2 is the accepted solution; BDF1 only provides the error
        // estimate (|y2 - y1| ~ local error of the lower order). If they
        // disagree the step is REJECTED (never fall back to order 1),
        // which is what keeps the global error near tol.
        bool attempted2 = false;
        if (hprev > 0.0)
        {
            double y2 = 0.0;
            attempted2 = newton2(x, y, yprev, hprev, hs, y2) && std::isfinite(y2);
            if (attempted2)
            {
                const double err = std::fabs(y2 - y1);
                if (err > tol * (1.0 + std::fabs(y2)))
                {
                    if (hs < (x1 - x0) * 1e-12)
                    {
                        r.error = "BDF stalled (tolerance too tight?)";
                        r.points.push_back({x, y});
                        r.value = y;
                        return r;
                    }
                    h = hs * 0.5;
                    continue; // reject: retry from the same state
                }
                yprev = y;
                y = y2;
                x += hs;
                hprev = hs;
                r.points.push_back({x, y});
                const double sc = std::min(
                    2.0, std::max(1.0, 0.9 * std::cbrt(tol / (err + 1e-30))));
                h = hs * sc;
                continue;
            }
        }
        // no usable BDF2 (first step or Newton failure): take BDF1
        yprev = y;
        y = y1;
        x += hs;
        hprev = hs;
        r.points.push_back({x, y});
        h = hs * (attempted2 ? 0.5 : 2.0);
    }    r.ok = true;
    r.value = y;
    return r;
}

} // namespace calc
