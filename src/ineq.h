#ifndef DEARMATH_INEQ_H
#define DEARMATH_INEQ_H

#include "limitscan.h"
#include <string>

namespace ineq
{
using limits::Trace;

// Solve an inequality the way students do: bring everything to the left,
// factor if polynomial, find critical points (zeros, poles, domain
// boundaries), build the sign table interval by interval, then assemble
// the solution set with the right open/closed endpoints.
// src is the whole relation, e.g. "(x^2-1)/(x-2) >= 0".
Trace ineqSteps(const std::string &src);
}

#endif
