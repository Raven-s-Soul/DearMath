#ifndef DEARMATH_LIMSTEPS_H
#define DEARMATH_LIMSTEPS_H

#include "limitscan.h"
#include <string>

namespace lim
{
using limits::Trace;

// Limit by the hand methods students use, with the algebra shown:
// direct substitution when it works, factor+cancel for 0/0 rational
// forms, dominant power for x -> +/-infinity, notable sin/tan limits.
// Unrecognized shapes fall back to the numeric probe, stated honestly.
// point may be +/-infinity (std::numeric_limits<double>::infinity()).
Trace limitSteps(const std::string &src, double point);
}

#endif
