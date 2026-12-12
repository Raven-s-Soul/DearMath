// limitscan.h - one-variable limits and Taylor (Peano) expansions with
// the hand-method trace, for the DearMath console and CLI.
#ifndef DEARMATH_LIMITSCAN_H
#define DEARMATH_LIMITSCAN_H

#include <string>
#include <vector>

#include "expression.h"

namespace limits {

// A trace line: plain text + LaTeX.
struct Step { std::string text; std::string latex; };

struct Trace {
    bool ok = false;
    std::string error;
    std::vector<Step> steps;
    std::string result;      // plain text summary
    std::string resultTex;   // LaTeX summary
};

// Numerical limit of e as x -> a (or +/-infinity). Samples both sides
// at shrinking distances and reports one-sided behaviour honestly.
Trace limitAt(const math::Expression &e, double a, bool atInfinity);

// Taylor polynomial of degree n around x0 (Peano form), computed from
// successive symbolic derivatives: c_k = f^(k)(x0) / k!.
Trace taylorAt(const math::Expression &e, double x0, int n);
// Lagrange remainder for the Taylor polynomial of degree n at x0,
// evaluated at xt: samples f^(n+1) on [x0, xt] for the bound M and
// compares the bound with the actual |f(xt) - P_n(xt)|.
Trace taylorErrAt(const math::Expression &e, double x0, int n, double xt);

} // namespace limits

#endif // DEARMATH_LIMITSCAN_H
