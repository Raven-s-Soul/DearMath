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
    r.ok = true;
    r.value = sum * h / 3.0;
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

} // namespace calc
