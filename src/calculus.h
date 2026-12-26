#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

// Numerical analysis layer for the console: roots, definite integrals,
// derivatives and initial-value ODE problems. Everything takes plain
// std::function callbacks so the compiled Expression engine can be
// adapted at the call site (see Console::handleCommand).
namespace calc
{

struct Result
{
    bool ok = false;
    std::string error;
    double value = 0.0;
};

struct SumResult
{
    bool ok = false;
    std::string error;
    double value = 0.0;
};

// Finite sum over inclusive integer bounds. The term callback receives the
// index as a double; non-finite terms and excessive ranges are rejected.
SumResult summation(const std::function<double(double)> &f, long long first,
                    long long last, long long maxTerms = 1000000);

// One bisection iteration, for teaching traces (:solvesteps).
struct RootStep
{
    int iter = 0;
    double a = 0.0, b = 0.0; // bracket before the step
    double mid = 0.0, fm = 0.0;
};

// Root of f in [a, b] by bisection; a sign change is required
// (f(a) == 0 or f(b) == 0 counts). Deterministic, ~1e-12 by default.
// Optional trace records every iteration (root found or not).
Result findRoot(const std::function<double(double)> &f, double a, double b,
                std::vector<RootStep> *trace = nullptr,
                double tol = 1e-12, int maxIter = 300);

// Definite integral by composite Simpson (n rounded up to even).
Result integrate(const std::function<double(double)> &f, double a, double b,
                 int n = 1000);

// First derivative at x: central difference with one Richardson
// extrapolation step.
Result derivative(const std::function<double(double)> &f, double x);

// Points of the solution of y' = f(x, y), y(x0) = y0, RK4 fixed step.
// h is adjusted to land exactly on x1; points includes (x0, y0).
struct OdeResult
{
    bool ok = false;
    std::string error;
    double value = 0.0; // y(x1)
    std::vector<std::pair<double, double>> points;
};
OdeResult solveOde(const std::function<double(double, double)> &f,
                   double x0, double y0, double x1, double h);

// Adaptive Dormand-Prince RK4(5), like MATLAB's ode45: embedded 4th/5th
// pair estimates local error; the step is rejected and retried when the
// error exceeds tol * (1 + |y|), and h is rescaled by the standard 1/5
// controller. Points are recorded at every accepted step; the trajectory
// always lands exactly on x1.
OdeResult solveOdeRK45(const std::function<double(double, double)> &f,
                       double x0, double y0, double x1, double tol = 1e-6);

// Stiff IVP y' = f(x, y): variable-order BDF1/BDF2 with Newton iteration
// (numerical Jacobian). Takes a BDF1 step and a BDF2 step from the same
// state: when they agree within tol the BDF2 step is accepted (and the
// order is raised), otherwise the BDF1 result is kept and the step is
// cut. Much larger stable steps than RK45 on stiff problems.
OdeResult solveOdeBDF(const std::function<double(double, double)> &f,
                      double x0, double y0, double x1, double tol = 1e-6);


// Second-order IVP y'' = f(x, y, y') as the first-order pair y' = v,
// v' = f(x, y, v), same fixed-step RK4. points are (x, y(x)); finalV
// holds y'(x1) and value holds y(x1).
OdeResult solveOde2(const std::function<double(double, double, double)> &f,
                    double x0, double y0, double v0, double x1, double h,
                    double &finalV);

// First-order system y' = f(x, y) with N state variables (y1'..yN'),
// fixed-step RK4 on the state vector. fs[i] computes yi' from (x, y).
// points[i] is the (x, yi(x)) trace of component i; finals[i] = yi(x1).
struct SysResult
{
    bool ok = false;
    std::string error;
    std::vector<std::vector<std::pair<double, double>>> points; // per component
    std::vector<double> finals;
};
SysResult solveOdeSystem(const std::vector<std::function<double(double, const std::vector<double> &)>> &fs,
                         double x0, const std::vector<double> &y0,
                         double x1, double h);

} // namespace calc
