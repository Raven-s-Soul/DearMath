#pragma once

#include <map>
#include <string>
#include <vector>

namespace math
{

// Small dense matrix, row-major. Vectors are matrices with a single row or
// a single column, which keeps every operator uniform.
struct Matrix
{
    int rows = 0, cols = 0;
    std::vector<double> d;

    double at(int r, int c) const { return d[size_t(r) * cols + c]; }
    double &at(int r, int c) { return d[size_t(r) * cols + c]; }
    bool empty() const { return rows == 0 || cols == 0; }
    bool isVector() const { return rows == 1 || cols == 1; }
    bool isSquare() const { return rows == cols && rows > 0; }
};

// Parses "[1, 2, 3]" (stored as one row) or "[[1, 2], [3, 4]]" (one row per
// bracket group). Ragged rows or bad syntax return false + error text.
bool parseArrayLiteral(const std::string &src, Matrix &out, std::string &error);

// Formats as "[1, 2; 3, 4]" — rows separated by ';'.
std::string formatMatrix(const Matrix &m);

// LaTeX typeset form ([[1,2],[3,4]] -> \begin{bmatrix} 1 & 2 \\ 3 & 4 \end{bmatrix}).
std::string matrixToLatex(const Matrix &m);

// Element-wise ops: false + error on dimension mismatch.
bool matAdd(const Matrix &a, const Matrix &b, Matrix &out, std::string &error);
bool matSub(const Matrix &a, const Matrix &b, Matrix &out, std::string &error);
void matScale(double k, const Matrix &a, Matrix &out);
void matTranspose(const Matrix &a, Matrix &out);

// Matrix product: false + error on dimension mismatch.
bool matMul(const Matrix &a, const Matrix &b, Matrix &out, std::string &error);

// Dot product of two vectors (single row/column, same length): result is a
// scalar.
bool matDot(const Matrix &a, const Matrix &b, double &out, std::string &error);

// Determinant of a square matrix up to 6x6 (cofactor expansion).
bool matDet(const Matrix &a, double &out, std::string &error);

// Vector magnitude sqrt(sum of squares).
double matNorm(const Matrix &a);

// Cross product of two 3-element vectors -> 1x3 vector.
bool matCross(const Matrix &a, const Matrix &b, Matrix &out, std::string &error);

// Identity matrix of size n (n >= 1).
Matrix matEye(int n);

// Inverse via Gauss-Jordan with partial pivoting; singular matrices fail.
bool matInv(const Matrix &a, Matrix &out, std::string &error);

// Solve a * x = b (a square, b a vector of matching length). The result is
// returned with the same shape as b (1xN for a flat literal).
bool matSolve(const Matrix &a, const Matrix &b, Matrix &out, std::string &error);

// Gauss-Jordan reduced row echelon form (partial pivoting; rows of zeros
// sink to the bottom). Also gives the rank via the number of pivots.
bool matRref(const Matrix &a, Matrix &out, int &rank, std::string &error);

// Result of the mixed scalar/matrix expression layer.
struct MatResult
{
    bool ok = false;
    std::string error;
    bool isMatrix = false;
    double number = 0.0;
    Matrix matrix;
};

// Evaluates expressions over numbers, stored matrices, array literals and
// the operators + - * with scalar/matrix mixing, plus det(...), dot(a, b)
// and tr(...). This is deliberately small: anything scalar-only should go
// through the main engine instead (see referencesMatrix below).
MatResult matEval(const std::string &src,
                  const std::map<std::string, Matrix> &namedMatrices);

// True when the source text references at least one of the named matrices
// (whole-word identifier match). The console uses this to pick between the
// scalar engine and the matrix layer.
bool referencesMatrix(const std::string &src,
                      const std::map<std::string, Matrix> &namedMatrices);

} // namespace math
