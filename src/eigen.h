// eigen.h - eigenvalues/eigenvectors via characteristic polynomial,
// Gram-Schmidt orthogonalization, and Rouche-Capelli classification.
// All produce the hand-method trace (limits::Trace/Step shared shape).
#ifndef DEARMATH_EIGEN_H
#define DEARMATH_EIGEN_H

#include <vector>

#include "limitscan.h"
#include "matrix.h"

namespace eigen {

using limits::Trace; // shared {steps, result, resultTex} trace shape

// Eigenvalues from p(lambda) = det(A - lambda I) (interpolated, rounded to
// integer coefficients when the input is integral), rational-root test +
// deflation + quadratic formula; then eigenvectors as null-space bases of
// (A - lambda I) via rref. Diagonalization note when eigenvectors span R^n.
Trace eigenSteps(const math::Matrix &a);

// Gram-Schmidt on the rows of `vecs`: orthogonalize, then normalize.
Trace gramSchmidtSteps(const math::Matrix &vecs);

// Rouche-Capelli on an augmented matrix [A | b] (last column is b):
// rank(A) vs rank(A|b) vs number of unknowns, then the general solution.
Trace roucheCapelliSteps(const math::Matrix &aug);

} // namespace eigen

#endif // DEARMATH_EIGEN_H
