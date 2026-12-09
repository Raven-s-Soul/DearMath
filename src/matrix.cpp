#include "matrix.h"
#include "expression.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace math
{

namespace
{

bool isIdentChar(char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

// Split a string on a separator that is not nested inside brackets.
std::vector<std::string> splitTopLevel(const std::string &s, char sep)
{
    std::vector<std::string> parts;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '[')
            ++depth;
        else if (s[i] == ']')
            --depth;
        else if (s[i] == sep && depth == 0)
        {
            parts.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    parts.push_back(s.substr(start));
    return parts;
}

std::string trimWs(const std::string &s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

double detRec(const std::vector<std::vector<double>> &a)
{
    size_t n = a.size();
    if (n == 1)
        return a[0][0];

    double total = 0.0;
    for (size_t c = 0; c < n; ++c)
    {
        std::vector<std::vector<double>> minor;
        minor.reserve(n - 1);
        for (size_t r = 1; r < n; ++r)
        {
            std::vector<double> row;
            row.reserve(n - 1);
            for (size_t k = 0; k < n; ++k)
                if (k != c)
                    row.push_back(a[r][k]);
            minor.push_back(std::move(row));
        }
        double term = a[0][c] * detRec(minor);
        total += (c % 2 == 0) ? term : -term;
    }
    return total;
}

} // anonymous namespace

//
//* Literals and formatting
//

bool parseArrayLiteral(const std::string &src, Matrix &out, std::string &error)
{
    std::string s = trimWs(src);
    if (s.size() < 2 || s.front() != '[' || s.back() != ']')
    {
        error = "expected an array literal like [1, 2, 3] or [[1,2],[3,4]]";
        return false;
    }
    std::string inner = trimWs(s.substr(1, s.size() - 2));
    if (inner.empty())
    {
        error = "empty array literal";
        return false;
    }

    std::vector<std::vector<double>> rows;
    if (inner.front() == '[')
    {
        // Rows of the form "[a, b], [c, d]" or "[a, b]; [c, d]".
        char rowSep = inner.find(';') != std::string::npos ? ';' : ',';
        for (const std::string &rowText : splitTopLevel(inner, rowSep))
        {
            std::string r = trimWs(rowText);
            if (r.size() < 2 || r.front() != '[' || r.back() != ']')
            {
                error = "row is not a bracketed list: '" + r + "'";
                return false;
            }
            std::vector<std::string> cells = splitTopLevel(r.substr(1, r.size() - 2), ',');
            std::vector<double> row;
            for (const std::string &cell : cells)
            {
                std::string c = trimWs(cell);
                char *end = nullptr;
                double v = std::strtod(c.c_str(), &end);
                if (c.empty() || (end && *end != '\0'))
                {
                    error = "not a number inside a row: '" + c + "'";
                    return false;
                }
                row.push_back(v);
            }
            rows.push_back(std::move(row));
        }
    }
    else
    {
        // Flat list, with ';' as an optional row separator: [1, 2; 3, 4]
        // is the matrix [[1,2],[3,4]]; without ';' a single row.
        for (const std::string &rowText : splitTopLevel(inner, ';'))
        {
            std::vector<double> row;
            for (const std::string &cell : splitTopLevel(trimWs(rowText), ','))
            {
                std::string c = trimWs(cell);
                char *end = nullptr;
                double v = std::strtod(c.c_str(), &end);
                if (c.empty() || (end && *end != '\0'))
                {
                    error = "not a number in array literal: '" + c + "'";
                    return false;
                }
                row.push_back(v);
            }
            if (row.empty())
            {
                error = "empty row in array literal";
                return false;
            }
            rows.push_back(std::move(row));
        }
    }

    if (rows.empty())
    {
        error = "empty array literal";
        return false;
    }
    size_t cols = rows[0].size();
    for (const std::vector<double> &r : rows)
    {
        if (r.size() != cols)
        {
            error = "rows have different lengths (ragged matrix)";
            return false;
        }
    }

    out.rows = int(rows.size());
    out.cols = int(cols);
    out.d.clear();
    out.d.reserve(rows.size() * cols);
    for (const std::vector<double> &r : rows)
        for (double v : r)
            out.d.push_back(v);
    return true;
}

std::string formatMatrix(const Matrix &m)
{
    std::string s = "[";
    for (int r = 0; r < m.rows; ++r)
    {
        if (r > 0)
            s += "; ";
        for (int c = 0; c < m.cols; ++c)
        {
            if (c > 0)
                s += ", ";
            s += formatNumber(m.at(r, c));
        }
    }
    s += "]";
    return s;
}
// LaTeX for typesetting: real bracketed matrix via MicroTeX bmatrix env.
std::string matrixToLatex(const Matrix &m)
{
    std::string s = "\\begin{bmatrix} ";
    for (int r = 0; r < m.rows; ++r)
    {
        for (int c = 0; c < m.cols; ++c)
        {
            s += formatNumber(m.at(r, c));
            if (c + 1 < m.cols)
                s += " & ";
        }
        if (r + 1 < m.rows)
            s += " \\\\ ";
    }
    s += " \\end{bmatrix}";
    return s;
}

//
//* Operators
//

bool matAdd(const Matrix &a, const Matrix &b, Matrix &out, std::string &error)
{
    if (a.rows != b.rows || a.cols != b.cols)
    {
        error = "size mismatch: " + formatMatrix(a) + " and " + formatMatrix(b);
        return false;
    }
    out = a;
    for (size_t i = 0; i < out.d.size(); ++i)
        out.d[i] = a.d[i] + b.d[i];
    return true;
}

bool matSub(const Matrix &a, const Matrix &b, Matrix &out, std::string &error)
{
    if (a.rows != b.rows || a.cols != b.cols)
    {
        error = "size mismatch: " + formatMatrix(a) + " and " + formatMatrix(b);
        return false;
    }
    out = a;
    for (size_t i = 0; i < out.d.size(); ++i)
        out.d[i] = a.d[i] - b.d[i];
    return true;
}

void matScale(double k, const Matrix &a, Matrix &out)
{
    out = a;
    for (double &v : out.d)
        v *= k;
}

void matTranspose(const Matrix &a, Matrix &out)
{
    out.rows = a.cols;
    out.cols = a.rows;
    out.d.assign(size_t(a.rows) * a.cols, 0.0);
    for (int r = 0; r < a.rows; ++r)
        for (int c = 0; c < a.cols; ++c)
            out.at(c, r) = a.at(r, c);
}

bool matMul(const Matrix &a, const Matrix &b, Matrix &out, std::string &error)
{
    if (a.cols != b.rows)
    {
        error = "size mismatch for * : " + formatMatrix(a) + " and " + formatMatrix(b);
        return false;
    }
    out.rows = a.rows;
    out.cols = b.cols;
    out.d.assign(size_t(out.rows) * out.cols, 0.0);
    for (int r = 0; r < out.rows; ++r)
        for (int c = 0; c < out.cols; ++c)
        {
            double sum = 0.0;
            for (int k = 0; k < a.cols; ++k)
                sum += a.at(r, k) * b.at(k, c);
            out.at(r, c) = sum;
        }
    return true;
}

bool matDot(const Matrix &a, const Matrix &b, double &out, std::string &error)
{
    if (!a.isVector() || !b.isVector())
    {
        error = "dot() needs vectors like [1, 2, 3]";
        return false;
    }
    if (a.d.size() != b.d.size())
    {
        error = "dot() vectors must have the same length";
        return false;
    }
    double sum = 0.0;
    for (size_t i = 0; i < a.d.size(); ++i)
        sum += a.d[i] * b.d[i];
    out = sum;
    return true;
}

bool matDet(const Matrix &a, double &out, std::string &error)
{
    if (!a.isSquare())
    {
        error = "det() needs a square matrix";
        return false;
    }
    if (a.rows > 6)
    {
        error = "det() supports matrices up to 6x6";
        return false;
    }
    std::vector<std::vector<double>> sq(size_t(a.rows), std::vector<double>(size_t(a.cols)));
    for (int r = 0; r < a.rows; ++r)
        for (int c = 0; c < a.cols; ++c)
            sq[size_t(r)][size_t(c)] = a.at(r, c);
    out = detRec(sq);
    return true;
}

double matNorm(const Matrix &a)
{
    double sum = 0.0;
    for (double v : a.d)
        sum += v * v;
    return std::sqrt(sum);
}

bool matCross(const Matrix &a, const Matrix &b, Matrix &out, std::string &error)
{
    if (!a.isVector() || !b.isVector() || a.d.size() != 3 || b.d.size() != 3)
    {
        error = "cross() needs two 3-element vectors like [1, 0, 0]";
        return false;
    }
    out.rows = 1;
    out.cols = 3;
    out.d = {
        a.d[1] * b.d[2] - a.d[2] * b.d[1],
        a.d[2] * b.d[0] - a.d[0] * b.d[2],
        a.d[0] * b.d[1] - a.d[1] * b.d[0],
    };
    return true;
}

Matrix matEye(int n)
{
    Matrix m;
    if (n < 1)
        n = 1;
    m.rows = n;
    m.cols = n;
    m.d.assign(size_t(n) * size_t(n), 0.0);
    for (int i = 0; i < n; ++i)
        m.at(i, i) = 1.0;
    return m;
}

// Shared Gauss-Jordan core: builds the augmented system [a | rhs] with
// rhsCols columns and reduces a to the identity. rhs receives the solution
// block. Used by matInv (rhs = identity) and matSolve (rhs = b column).
static bool gaussReduce(Matrix &a, std::vector<double> &rhsFlat, int rhsCols,
                        std::string &error)
{
    const int n = a.rows;
    const double eps = 1e-12;
    for (int col = 0; col < n; ++col)
    {
        // Partial pivoting: biggest |value| in this column.
        int piv = col;
        for (int r = col + 1; r < n; ++r)
            if (std::fabs(a.at(r, col)) > std::fabs(a.at(piv, col)))
                piv = r;
        if (std::fabs(a.at(piv, col)) < eps)
        {
            error = "matrix is singular (no inverse / unique solution)";
            return false;
        }
        if (piv != col)
        {
            for (int c = 0; c < a.cols; ++c)
                std::swap(a.at(col, c), a.at(piv, c));
            for (int k = 0; k < rhsCols; ++k)
                std::swap(rhsFlat[size_t(col) * rhsCols + size_t(k)],
                          rhsFlat[size_t(piv) * rhsCols + size_t(k)]);
        }
        const double diag = a.at(col, col);
        for (int c = 0; c < a.cols; ++c)
            a.at(col, c) /= diag;
        for (int k = 0; k < rhsCols; ++k)
            rhsFlat[size_t(col) * rhsCols + size_t(k)] /= diag;

        for (int r = 0; r < n; ++r)
        {
            if (r == col)
                continue;
            const double factor = a.at(r, col);
            if (factor == 0.0)
                continue;
            for (int c = 0; c < a.cols; ++c)
                a.at(r, c) -= factor * a.at(col, c);
            for (int k = 0; k < rhsCols; ++k)
                rhsFlat[size_t(r) * rhsCols + size_t(k)] -=
                    factor * rhsFlat[size_t(col) * rhsCols + size_t(k)];
        }
    }
    return true;
}

bool matRref(const Matrix &a, Matrix &out, int &rank, std::string &error)
{
    if (a.rows <= 0 || a.cols <= 0)
    {
        error = "rref() needs a non-empty matrix";
        return false;
    }
    out = a;
    rank = 0;
    int row = 0;
    for (int col = 0; col < out.cols && row < out.rows; ++col)
    {
        // Partial pivoting: biggest magnitude in this column at/below `row`.
        int piv = row;
        double best = std::fabs(out.at(row, col));
        for (int r = row + 1; r < out.rows; ++r)
        {
            double v = std::fabs(out.at(r, col));
            if (v > best) { best = v; piv = r; }
        }
        if (best < 1e-12)
            continue; // free column
        if (piv != row)
            for (int k = 0; k < out.cols; ++k)
                std::swap(out.at(row, k), out.at(piv, k));
        const double d = out.at(row, col);
        for (int k = 0; k < out.cols; ++k)
            out.at(row, k) /= d;
        for (int r = 0; r < out.rows; ++r)
        {
            if (r == row)
                continue;
            const double f = out.at(r, col);
            if (f == 0.0)
                continue;
            for (int k = 0; k < out.cols; ++k)
                out.at(r, k) -= f * out.at(row, k);
        }
        ++row;
        ++rank;
    }
    return true;
}

bool matInv(const Matrix &a, Matrix &out, std::string &error)
{
    if (!a.isSquare())
    {
        error = "inv() needs a square matrix";
        return false;
    }
    if (a.rows > 16)
    {
        error = "inv() supports matrices up to 16x16";
        return false;
    }
    Matrix work = a;
    Matrix identity = matEye(a.rows);
    std::vector<double> rhs = identity.d; // rows x cols == n x n
    if (!gaussReduce(work, rhs, a.cols, error))
        return false;
    out.rows = a.rows;
    out.cols = a.cols;
    out.d = std::move(rhs);
    return true;
}

bool matSolve(const Matrix &a, const Matrix &b, Matrix &out, std::string &error)
{
    if (!a.isSquare())
    {
        error = "solve() needs a square coefficient matrix";
        return false;
    }
    if (!b.isVector() || b.d.size() != size_t(a.rows))
    {
        error = "solve() needs a vector with " + std::to_string(a.rows) + " elements";
        return false;
    }
    Matrix work = a;
    std::vector<double> rhs(b.d); // treated as one column
    if (!gaussReduce(work, rhs, 1, error))
        return false;
    out.rows = b.rows; // keep the caller's vector orientation (flat -> 1xN)
    out.cols = b.cols;
    out.d = std::move(rhs);
    return true;
}

//
//* Mixed scalar/matrix expression layer
//

namespace
{

struct Token
{
    enum Kind { End, Number, Ident, Literal, Op, LParen, RParen, Comma };
    Kind kind = End;
    double number = 0.0;
    std::string text; // identifiers and raw literal text
};

struct Tokenizer
{
    std::string src;
    size_t pos = 0;
    std::string error;

    explicit Tokenizer(const std::string &s) : src(s) {}

    void skipWs()
    {
        while (pos < src.size() && isspace((unsigned char)src[pos]))
            ++pos;
    }

    // Scan a balanced [...] block starting at src[pos] == '['.
    bool scanLiteral(Token &tok)
    {
        int depth = 0;
        size_t start = pos;
        for (; pos < src.size(); ++pos)
        {
            if (src[pos] == '[')
                ++depth;
            else if (src[pos] == ']')
            {
                --depth;
                if (depth == 0)
                {
                    ++pos;
                    tok.kind = Token::Literal;
                    tok.text = src.substr(start, pos - start);
                    return true;
                }
            }
        }
        error = "unmatched '[' in array literal";
        return false;
    }

    bool next(Token &tok)
    {
        skipWs();
        tok.kind = Token::End;
        tok.text.clear();
        if (pos >= src.size())
            return true;

        char c = src[pos];
        if (c == '[')
            return scanLiteral(tok);
        if (isdigit((unsigned char)c) || (c == '.' && pos + 1 < src.size() && isdigit((unsigned char)src[pos + 1])))
        {
            char *end = nullptr;
            double v = std::strtod(src.c_str() + pos, &end);
            if (!end || end == src.c_str() + pos)
            {
                error = "bad number at position " + std::to_string(pos);
                return false;
            }
            pos = size_t(end - src.c_str());
            tok.kind = Token::Number;
            tok.number = v;
            return true;
        }
        if (isalpha((unsigned char)c) || c == '_')
        {
            size_t start = pos;
            while (pos < src.size() && isIdentChar(src[pos]))
                ++pos;
            tok.kind = Token::Ident;
            tok.text = src.substr(start, pos - start);
            return true;
        }
        if (c == '+' || c == '-' || c == '*')
        {
            tok.kind = Token::Op;
            tok.text = std::string(1, c);
            ++pos;
            return true;
        }
        if (c == '(')
        {
            tok.kind = Token::LParen;
            ++pos;
            return true;
        }
        if (c == ')')
        {
            tok.kind = Token::RParen;
            ++pos;
            return true;
        }
        if (c == ',')
        {
            tok.kind = Token::Comma;
            ++pos;
            return true;
        }
        error = "unexpected character '" + std::string(1, c) + "' at position " + std::to_string(pos);
        return false;
    }
};

struct Val
{
    bool isMatrix = false;
    double number = 0.0;
    Matrix m;
};

struct Parser
{
    Tokenizer tz;
    const std::map<std::string, Matrix> &mats;
    Token look;
    bool haveLook = false;

    Parser(const std::string &src, const std::map<std::string, Matrix> &m)
        : tz(src), mats(m) {}

    bool ensureLook()
    {
        if (!haveLook)
        {
            if (!tz.next(look))
            {
                look.kind = Token::End;
                return false;
            }
            haveLook = true;
        }
        return true;
    }

    bool advance()
    {
        if (!ensureLook())
            return false;
        look = Token();
        haveLook = false;
        return true;
    }

    const Token &peek()
    {
        ensureLook();
        return look;
    }

    bool fail(const std::string &msg) { tz.error = msg; return false; }

    // Matrix/vector function dispatch.
    bool call(const std::string &name, std::vector<Val> &args, Val &out)
    {
        auto needMatrix = [&](size_t i) -> bool {
            if (i >= args.size() || !args[i].isMatrix)
            {
                tz.error = name + "() argument " + std::to_string(i + 1) +
                           " must be a vector/matrix";
                return false;
            }
            return true;
        };
        auto needScalar = [&](size_t i) -> bool {
            if (i >= args.size() || args[i].isMatrix)
            {
                tz.error = name + "() argument " + std::to_string(i + 1) + " must be a number";
                return false;
            }
            return true;
        };

        if (name == "rref" || name == "rank")
        {
            // rref() -> reduced row echelon form; rank() -> pivot count.
            if (args.size() != 1 || !needMatrix(0))
                return false;
            Matrix rr;
            int rk = 0;
            if (!matRref(args[0].m, rr, rk, tz.error))
                return false;
            if (name == "rank")
            {
                out.isMatrix = false;
                out.number = double(rk);
            }
            else
            {
                out.isMatrix = true;
                out.m = rr;
            }
            return true;
        }
        if (name == "det")
        {
            if (args.size() != 1 || !needMatrix(0))
                return false;
            double d = std::numeric_limits<double>::quiet_NaN();
            if (!matDet(args[0].m, d, tz.error))
                return false;
            out.isMatrix = false;
            out.number = d;
            return true;
        }
        if (name == "trace")
        {
            // Sum of the main diagonal (scalar). 'tr' stays transpose, the
            // more common console shorthand; trace() is the unambiguous name.
            if (args.size() != 1 || !needMatrix(0))
                return false;
            if (!args[0].m.isSquare())
                return fail("trace() needs a square matrix");
            double s = 0.0;
            for (int i = 0; i < args[0].m.rows; ++i)
                s += args[0].m.at(i, i);
            out.isMatrix = false;
            out.number = s;
            return true;
        }
        if (name == "tr")
        {
            if (args.size() != 1 || !needMatrix(0))
                return false;
            matTranspose(args[0].m, out.m);
            out.isMatrix = true;
            return true;
        }
        if (name == "norm")
        {
            if (args.size() != 1 || !needMatrix(0))
                return false;
            out.isMatrix = false;
            out.number = matNorm(args[0].m);
            return true;
        }
        if (name == "dot")
        {
            if (args.size() != 2 || !needMatrix(0) || !needMatrix(1))
                return false;
            double d = std::numeric_limits<double>::quiet_NaN();
            if (!matDot(args[0].m, args[1].m, d, tz.error))
                return false;
            out.isMatrix = false;
            out.number = d;
            return true;
        }
        if (name == "cross")
        {
            if (args.size() != 2 || !needMatrix(0) || !needMatrix(1))
                return false;
            if (!matCross(args[0].m, args[1].m, out.m, tz.error))
                return false;
            out.isMatrix = true;
            return true;
        }
        if (name == "inv")
        {
            if (args.size() != 1 || !needMatrix(0))
                return false;
            if (!matInv(args[0].m, out.m, tz.error))
                return false;
            out.isMatrix = true;
            return true;
        }
        if (name == "eye")
        {
            if (args.size() != 1 || !needScalar(0))
                return false;
            out.m = matEye(static_cast<int>(args[0].number));
            out.isMatrix = true;
            return true;
        }
        if (name == "solve")
        {
            if (args.size() != 2 || !needMatrix(0) || !needMatrix(1))
                return false;
            if (!matSolve(args[0].m, args[1].m, out.m, tz.error))
                return false;
            out.isMatrix = true;
            return true;
        }
        if (name == "element")
        {
            if (args.size() != 3 || !needScalar(0) || !needScalar(1) || !needMatrix(2))
            {
                tz.error = "element(row, col, m) needs two numbers and a matrix (rows/cols are 1-based)";
                return false;
            }
            const Matrix &m = args[2].m;
            const int r = static_cast<int>(args[0].number);
            const int c = static_cast<int>(args[1].number);
            if (r < 1 || r > m.rows || c < 1 || c > m.cols)
            {
                tz.error = "element(" + std::to_string(r) + ", " + std::to_string(c) +
                           ") is outside this " + std::to_string(m.rows) + "x" +
                           std::to_string(m.cols) + " matrix";
                return false;
            }
            out.isMatrix = false;
            out.number = m.at(r - 1, c - 1);
            return true;
        }
        // Statistics over every element (a matrix is treated as its flattened
        // element list, which matches how a vector behaves).
        if (name == "sum" || name == "mean" || name == "avg" || name == "var" ||
            name == "std" || name == "stdev" || name == "min" || name == "max" ||
            name == "median" || name == "len")
        {
            if (args.size() != 1 || !needMatrix(0))
                return false;
            const std::vector<double> &d = args[0].m.d;
            if (d.empty())
                return fail(name + "() needs at least one element");
            out.isMatrix = false;
            if (name == "len")
            {
                out.number = double(d.size());
                return true;
            }
            double s = 0.0;
            for (double x : d)
                s += x;
            if (name == "sum")
            {
                out.number = s;
                return true;
            }
            if (name == "mean" || name == "avg")
            {
                out.number = s / double(d.size());
                return true;
            }
            if (name == "min" || name == "max")
            {
                double m = d[0];
                for (double x : d)
                    m = (name == "min") ? std::min(m, x) : std::max(m, x);
                out.number = m;
                return true;
            }
            // variance/std/median need a sorted or centred pass
            std::vector<double> sorted = d;
            std::sort(sorted.begin(), sorted.end());
            if (name == "median")
            {
                size_t n = sorted.size();
                out.number = (n % 2) ? sorted[n / 2]
                                     : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
                return true;
            }
            double mean = s / double(d.size());
            double vs = 0.0;
            for (double x : d)
                vs += (x - mean) * (x - mean);
            vs /= double(d.size() - 1); // sample variance, like calculators
            if (name == "var")
                out.number = vs;
            else
                out.number = std::sqrt(vs);
            return true;
        }
        return fail("unknown function '" + name +
                    "' (have: det, tr, trace, norm, dot, cross, inv, eye, solve, "
                    "element, sum, mean, std, var, median, min, max, len)");
    }

    bool atom(Val &out)
    {
        const Token &t = peek();
        if (t.kind == Token::Number)
        {
            out.isMatrix = false;
            out.number = t.number;
            return advance();
        }
        if (t.kind == Token::Literal)
        {
            Matrix m;
            std::string err;
            if (!parseArrayLiteral(t.text, m, err))
                return fail(err);
            out.isMatrix = true;
            out.m = m;
            return advance();
        }
        if (t.kind == Token::LParen)
        {
            if (!advance())
                return false;
            if (!expr(out))
                return false;
            if (peek().kind != Token::RParen)
                return fail("expected ')'");
            return advance();
        }
        if (t.kind == Token::Ident)
        {
            std::string name = t.text;
            if (!advance())
                return false;
            if (peek().kind == Token::LParen)
            {
                // Function call: comma-separated args, dispatched by name.
                if (!advance())
                    return false;
                std::vector<Val> args;
                Val first;
                if (!expr(first))
                    return false;
                args.push_back(std::move(first));
                while (peek().kind == Token::Comma)
                {
                    if (!advance())
                        return false;
                    Val arg;
                    if (!expr(arg))
                        return false;
                    args.push_back(std::move(arg));
                }
                if (peek().kind != Token::RParen)
                    return fail("expected ')' to close " + name + "()");
                if (!advance())
                    return false;
                return call(name, args, out);
            }
            auto it = mats.find(name);
            if (it != mats.end())
            {
                out.isMatrix = true;
                out.m = it->second;
                return true;
            }
            return fail("unknown identifier '" + name + "' in matrix expression");
        }
        return fail("unexpected end of expression");
    }

    bool unary(Val &out)
    {
        const Token &t = peek();
        if (t.kind == Token::Op && t.text == "-")
        {
            if (!advance())
                return false;
            Val v;
            if (!unary(v))
                return false;
            if (v.isMatrix)
            {
                matScale(-1.0, v.m, out.m);
                out.isMatrix = true;
            }
            else
            {
                out.isMatrix = false;
                out.number = -v.number;
            }
            return true;
        }
        if (t.kind == Token::Op && t.text == "+")
        {
            if (!advance())
                return false;
            return unary(out);
        }
        return atom(out);
    }

    bool term(Val &out)
    {
        Val left;
        if (!unary(left))
            return false;
        while (peek().kind == Token::Op && peek().text == "*")
        {
            if (!advance())
                return false;
            Val right;
            if (!unary(right))
                return false;
            if (!left.isMatrix && !right.isMatrix)
            {
                left.number = left.number * right.number;
            }
            else if (left.isMatrix && !right.isMatrix)
            {
                Matrix s;
                matScale(right.number, left.m, s);
                left.m = s;
                left.isMatrix = true;
            }
            else if (!left.isMatrix && right.isMatrix)
            {
                Matrix s;
                matScale(left.number, right.m, s);
                left.m = s;
                left.isMatrix = true;
            }
            else
            {
                Matrix prod;
                if (!matMul(left.m, right.m, prod, tz.error))
                    return false;
                left.m = prod;
            }
        }
        out = left;
        return true;
    }

    bool expr(Val &out)
    {
        Val left;
        if (!term(left))
            return false;
        while (peek().kind == Token::Op && (peek().text == "+" || peek().text == "-"))
        {
            std::string op = peek().text;
            if (!advance())
                return false;
            Val right;
            if (!term(right))
                return false;
            if (!left.isMatrix && !right.isMatrix)
            {
                left.number = (op == "+") ? left.number + right.number
                                          : left.number - right.number;
                continue;
            }
            if (!left.isMatrix || !right.isMatrix)
                return fail("cannot mix scalar and matrix with '" + op + "' (use * to scale)");
            Matrix res;
            bool ok = (op == "+") ? matAdd(left.m, right.m, res, tz.error)
                                  : matSub(left.m, right.m, res, tz.error);
            if (!ok)
                return false;
            left.m = res;
        }
        out = left;
        return true;
    }
};

} // anonymous namespace

MatResult matEval(const std::string &src,
                  const std::map<std::string, Matrix> &namedMatrices)
{
    MatResult r;
    Parser p(src, namedMatrices);
    Val v;
    if (!p.expr(v))
    {
        r.error = p.tz.error.empty() ? "invalid matrix expression" : p.tz.error;
        return r;
    }
    const Token &t = p.peek();
    if (t.kind != Token::End)
    {
        r.error = "unexpected trailing input";
        return r;
    }
    r.ok = true;
    r.isMatrix = v.isMatrix;
    if (v.isMatrix)
        r.matrix = v.m;
    else
        r.number = v.number;
    return r;
}

bool referencesMatrix(const std::string &src,
                      const std::map<std::string, Matrix> &namedMatrices)
{
    if (src.empty())
        return false;
    size_t pos = 0;
    while (pos < src.size())
    {
        char c = src[pos];
        if (isIdentChar(c))
        {
            size_t start = pos;
            while (pos < src.size() && isIdentChar(src[pos]))
                ++pos;
            std::string word = src.substr(start, pos - start);
            if (namedMatrices.count(word))
                return true;
        }
        else if (c == '[')
        {
            return true; // array literal in the line
        }
        else
        {
            ++pos;
        }
    }
    return false;
}

} // namespace math
