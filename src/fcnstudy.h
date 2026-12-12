#ifndef DEARMATH_FCNSTUDY_H
#define DEARMATH_FCNSTUDY_H

#include "limitscan.h"
#include <string>

namespace fcn
{
using limits::Trace;
// Full single-variable function study in the order a student uses:
// domain (singularity/boundary scan), limits and asymptotes, f' critical
// points + monotonicity, f'' inflection points + convexity, summary.
// Uses only the symbolic derivatives and numeric bisection the other
// modules already rely on.
limits::Trace studySteps(const std::string &fSrc);
}

#endif
