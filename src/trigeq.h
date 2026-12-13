#ifndef DEARMATH_TRIGEQ_H
#define DEARMATH_TRIGEQ_H

#include "limitscan.h"
#include <string>

namespace tri
{
using limits::Trace;

// Solve a trig equation the student way: find the fundamental period,
// list the zeros inside ONE period (sign changes + bisection, poles
// rejected), then express them as solution families x = base + k*step.
// src is the whole equation, e.g. "sin(2*x+1) = 0.5".
Trace trigSteps(const std::string &src);
}

#endif
