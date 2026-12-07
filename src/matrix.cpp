#include "matrix.h"
#include "expression.h"

#include <cctype>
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
        // Rows of the form "[a, b], [c, d]".
        for (const std::string &rowText : splitTopLevel(inner, ','))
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
        // Flat list: stored as a single row.
        std::vector<double> row;
        for (const std::string &cell : splitTopLevel(inner, ','))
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
        rows.push_back(std::move(row));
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
                // Function call: det(expr), tr(expr), dot(expr, expr).
                if (!advance())
                    return false;
                Val a;
                if (!expr(a))
                    return false;
                if (name == "det" || name == "tr")
                {
                    if (peek().kind != Token::RParen)
                        return fail("expected ')' after det()/tr() argument");
                    if (!advance())
                        return false;
                    if (!a.isMatrix)
                        return fail(name + "() needs a matrix, not a scalar");
                    if (name == "tr")
                    {
                        matTranspose(a.m, out.m);
                        out.isMatrix = true;
                        return true;
                    }
                    double d = std::numeric_limits<double>::quiet_NaN();
                    if (!matDet(a.m, d, tz.error))
                        return false;
                    out.isMatrix = false;
                    out.number = d;
                    return true;
                }
                if (name == "dot")
                {
                    if (peek().kind != Token::Comma)
                        return fail("dot() needs two arguments: dot(a, b)");
                    if (!advance())
                        return false;
                    Val b;
                    if (!expr(b))
                        return false;
                    if (peek().kind != Token::RParen)
                        return fail("expected ')' after dot() arguments");
                    if (!advance())
                        return false;
                    if (!a.isMatrix || !b.isMatrix)
                        return fail("dot() needs vectors, not scalars");
                    double d = std::numeric_limits<double>::quiet_NaN();
                    if (!matDot(a.m, b.m, d, tz.error))
                        return false;
                    out.isMatrix = false;
                    out.number = d;
                    return true;
                }
                return fail("unknown function '" + name + "' (have: det, dot, tr)");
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
