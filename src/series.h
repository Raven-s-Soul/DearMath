// series.h - infinite series convergence tests with the hand-method trace:
// term test, ratio test, root test, Leibniz (alternating), p-series
// comparison, plus an estimate of the sum when it converges.
#ifndef DEARMATH_SERIES_H
#define DEARMATH_SERIES_H

#include <string>
#include <vector>

#include "limitscan.h"

namespace series {

using limits::Trace; // shared trace shape (see limitscan.h)

// Compiles f(x) or f(n) (both play the role of the integer index n, sampled at
// integers 1..) and runs the classical tests in the order a student would apply them.
Trace seriesSteps(const std::string &exprSource);
// Same battery applied directly to a term/coefficient sequence (a[k] = k-th term).
Trace seriesStepsSeq(std::vector<double> a);
// Power series sum c_n (x - x0)^n: cSrc uses x as the index n.
// Radius via ratio/root test on |c_n| + honest endpoint verdicts.
Trace radiusSteps(const std::string &cSrc, double x0);
// Taylor series of f at x0 (chain to order 12) analyzed as a power series:
// polynomial, radius from the coefficient chain, singularity-distance cross-check.
Trace taylorSeriesSteps(const std::string &fSrc, double x0);

} // namespace series

#endif // DEARMATH_SERIES_H
