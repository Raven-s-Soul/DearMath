#ifndef DEARMATH_IMPROPER_H
#define DEARMATH_IMPROPER_H

#include "limitscan.h"
#include <string>

namespace imp
{
using limits::Trace;

// Improper integral of f over [a, b] where a or b may be +-infinity and
// f may blow up inside the interval: the interval is split at break
// points, every improper piece is attacked the way a student does -
// integrate up to a sequence of cutoffs (trend of the pieces) plus the
// p-behaviour of f near the bad end (p-test for integrals), then pieces
// are summed when convergent.
Trace improperSteps(const std::string &fSrc, double a, double b);
}

#endif
