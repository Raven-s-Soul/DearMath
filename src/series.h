// series.h - infinite series convergence tests with the hand-method trace:
// term test, ratio test, root test, Leibniz (alternating), p-series
// comparison, plus an estimate of the sum when it converges.
#ifndef DEARMATH_SERIES_H
#define DEARMATH_SERIES_H

#include <string>

#include "limitscan.h"

namespace series {

using limits::Trace; // shared trace shape (see limitscan.h)

// Compiles f(x) (x plays the role of n, sampled at integers 1..) and runs
// the classical tests in the order a student would apply them.
Trace seriesSteps(const std::string &exprSource);

} // namespace series

#endif // DEARMATH_SERIES_H
