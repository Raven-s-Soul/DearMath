#ifndef DEARMATH_TRIINEQ_H
#define DEARMATH_TRIINEQ_H

#include "limitscan.h"
#include <string>

namespace tri
{
using limits::Trace;

// Trigonometric inequality by period + sign table: solve f = lhs - rhs
// in ONE period (zeros, test points), then translate the kept intervals
// by k * period. src is the whole relation, e.g. "sin(x) > 0.5".
Trace triIneqSteps(const std::string &src);
}

#endif
