#pragma once
// Exact polynomial solving: rational-root test + Ruffini (synthetic
// division) deflation + quadratic formula, with Cardano for irreducible
// cubics. Produces human-readable steps (plain text + LaTeX) so
// :solvesteps shows real algebra instead of brute-force bisection.
#include <string>
#include <vector>

namespace poly
{

struct Step
{
    std::string text; // console line (plain)
    std::string latex; // typeset line (may be empty)
};

struct SolveResult
{
    bool isPoly = false;          // input was a polynomial in x
    bool exactPath = false;       // rational/Cardano path was used
    std::vector<Step> steps;      // trace
    std::vector<double> roots;    // real roots found (sorted)
    std::string note;             // fallback reason ("no rational roots...")
};

// Try to read the compiled expression tree as a polynomial in x.
// Returns ascending coefficients c[i] for x^i; false if not polynomial.
bool coefficients(const std::string &expr, std::vector<double> &c,
                  int &degree, std::string &err);

// Full exact-style trace for c (degree >= 1). Roots inside [lo,hi]
// (when lo < hi) drive the final "root x = ..." pick for compatibility.
SolveResult solve(const std::vector<double> &c, int degree, double lo,
                  double hi);

// Factorization over the rationals (approximate over the reals when the
// roots are irrational): reuses the Ruffini machinery from solve().
struct FactorResult
{
    bool ok = false;                // polynomial handled
    std::vector<Step> steps;        // trace
    std::string factored;           // plain text, e.g. "(x-2)(x+2)(x^2+1)"
    std::string factoredTex;        // LaTeX form of the same
    std::vector<std::string> factors; // individual factor strings (plain)
    std::string note;               // e.g. "x^2+1 is irreducible over R"
};

FactorResult factorize(const std::vector<double> &c, int degree);

} // namespace poly
