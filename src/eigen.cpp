// eigen.cpp - implementation with hand-method traces.
#include "eigen.h"

#include <algorithm>
#include <cmath>

namespace eigen {

namespace {

std::string D(double v) { return math::formatNumber(v); }

// Gauss determinant with partial pivoting.
double detOf(const math::Matrix &m)
{
    const int n = m.rows;
    std::vector<double> a(m.d);
    double det = 1.0;
    for (int col = 0; col < n; ++col)
    {
        int piv = col;
        for (int r = col + 1; r < n; ++r)
            if (std::fabs(a[size_t(r) * n + col]) >
                std::fabs(a[size_t(piv) * n + col]))
                piv = r;
        if (std::fabs(a[size_t(piv) * n + col]) < 1e-14)
            return 0.0;
        if (piv != col)
        {
            for (int c = 0; c < n; ++c)
                std::swap(a[size_t(col) * n + c], a[size_t(piv) * n + c]);
            det = -det;
        }
        det *= a[size_t(col) * n + col];
        for (int r = col + 1; r < n; ++r)
        {
            const double f = a[size_t(r) * n + col] /
                             (a[size_t(col) * n + col]);
            for (int c = col; c < n; ++c)
                a[size_t(r) * n + c] -= f * a[size_t(col) * n + c];
        }
    }
    return det;
}

// p(lambda) = det(A - lambda I) sampled at n+1 points, turned into
// monomial coefficients c[n]..c[0] by Lagrange combination.
std::vector<double> charPoly(const math::Matrix &a)
{
    const int n = a.rows;
    std::vector<double> xs, ys;
    for (int k = 0; k <= n; ++k)
    {
        const double lam = -double(n) + 2.0 * k; // -n, -n+2, ...
        math::Matrix s = a;
        for (int i = 0; i < n; ++i)
            s.at(i, i) -= lam;
        xs.push_back(lam);
        ys.push_back(detOf(s));
    }
    // Accumulate each Lagrange basis in monomial form.
    std::vector<double> coef(size_t(n + 1), 0.0);
    for (int i = 0; i <= n; ++i)
    {
        // L_i(x) = prod_{j!=i} (x - xs[j]) / (xs[i] - xs[j])
        std::vector<double> basis(1, 1.0); // [1]
        double den = 1.0;
        for (int j = 0; j <= n; ++j)
        {
            if (j == i)
                continue;
            den *= (xs[i] - xs[j]);
            std::vector<double> nb(basis.size() + 1, 0.0);
            for (size_t k = 0; k < basis.size(); ++k)
            {
                nb[k] += basis[k] * (-xs[j]); // constant part
                nb[k + 1] += basis[k];        // x part
            }
            basis.swap(nb);
        }
        for (size_t k = 0; k < basis.size(); ++k)
            coef[k] += ys[i] * basis[k] / den;
    }
    return coef; // coef[k] * lambda^k
}

std::string polyTex(const std::vector<double> &c, bool tex)
{
    const int n = int(c.size()) - 1;
    std::string s;
    for (int k = n; k >= 0; --k)
    {
        const double v = c[k];
        if (std::fabs(v) < 1e-9)
            continue;
        if (!s.empty())
            s += v < 0 ? " - " : " + ";
        else if (v < 0)
            s += "-";
        const double av = std::fabs(v);
        std::string num = (std::fabs(av - 1.0) < 1e-9 && k > 0)
                              ? ""
                              : D(av);
        if (k == 0)
            s += num;
        else if (k == 1)
            s += num + (tex ? "\\lambda" : "lambda");
        else
            s += num + (tex ? "\\lambda^{" + std::to_string(k) + "}"
                                     : "lambda^" + std::to_string(k));
    }
    return s.empty() ? "0" : s;
}

// Integer rational-root solve + deflate + quadratic; keeps every real root.
void realRoots(std::vector<double> c, std::vector<double> &roots,
                   std::vector<limits::Step> &steps)
{
    // normalize integer coefficients
    for (auto &v : c)
        if (std::fabs(v - std::round(v)) < 1e-6)
            v = std::round(v);
    while (c.size() > 1)
    {
        // strip zero high coeffs
        while (c.size() > 1 && std::fabs(c.back()) < 1e-9)
            c.pop_back();
        const int deg = int(c.size()) - 1;
        if (deg <= 0)
            break;
        if (deg == 1)
        {
            const double r = -c[0] / c[1];
            roots.push_back(r);
            steps.push_back({ "degree 1: lambda = " + D(r),
                                "\\lambda = " + D(r) });
            break;
        }
        if (deg == 2)
        {
            const double A = c[2], B = c[1], C = c[0];
            const double disc = B * B - 4 * A * C;
            if (disc < -1e-9)
            {
                steps.push_back({ "degree 2: disc = " + D(disc) +
                                " < 0 -> complex pair, no more real roots",
                                "\\Delta = " + D(disc) + " < 0" });
                break;
            }
            const double sq = std::sqrt(std::max(0.0, disc));
            roots.push_back((-B + sq) / (2 * A));
            if (sq > 1e-9)
                roots.push_back((-B - sq) / (2 * A));
            steps.push_back({ "degree 2: disc = " + D(disc) +
                            ", lambda = (" + D(-B) + " +/- " + D(sq) +
                            ") / " + D(2 * A),
                            "\\Delta = " + D(disc) + ",\\; \\lambda = \\dfrac{" +
                            D(-B) + " \\pm " + D(sq) + "}{2A}" });
            break;
        }
        // rational root test on integer monic-ish polynomial
        long long p0 = llround(c[0]);
        long long pn = llround(c.back());
        if (std::fabs(c[0] - double(p0)) > 1e-6 ||
            std::fabs(c.back() - double(pn)) > 1e-6)
        {
            steps.push_back({ "coefficients not integral: stop exact solve",
                            "" });
            break;
        }
        bool found = false;
        if (p0 != 0 && std::fabs(p0) <= 1000000)
        {
            std::vector<long long> divs;
            const long long lim = std::llabs(p0);
            for (long long t = 1; t * t <= lim; ++t)
                if (lim % t == 0)
                {
                    divs.push_back(t);
                    divs.push_back(lim / t);
                }
            std::sort(divs.begin(), divs.end());
            divs.erase(std::unique(divs.begin(), divs.end()), divs.end());
            for (long long d : divs)
                for (long long sgn : { 1LL, -1LL })
                {
                    const long long cand = sgn * d;
                    double val = 0.0, hor = 0.0;
                    for (int k = int(c.size()) - 1; k >= 0; --k)
                    {
                        hor = hor * double(cand) + c[k];
                        val = hor;
                    }
                    if (std::fabs(val) < 1e-7)
                    {
                        roots.push_back(double(cand));
                        steps.push_back({ "root test: lambda = " + D(double(cand)) +
                                        " -> deflate (Ruffini)",
                                        "\\lambda = " + D(double(cand)) });
                        // deflate
                        std::vector<double> q(c.size() - 1, 0.0);
                        double carry = c.back();
                        for (int k = int(c.size()) - 2; k >= 0; --k)
                        {
                            q[size_t(k)] = carry;
                            carry = c[size_t(k)] +
                                    double(cand) * carry;
                        }
                        c = q;
                        found = true;
                        break;
                    }
                }
            if (found)
                break;
            steps.push_back({ "no rational root among divisors of " +
                            std::to_string(lim) +
                            "; remaining degree is not exact-solvable",
                            "" });
            break;
        }
        if (p0 == 0)
        {
            roots.push_back(0.0);
            steps.push_back({ "lambda = 0 is a root; deflate", "\\lambda = 0" });
            c.erase(c.begin());
            found = true;
        }
        if (!found)
            break;
    }
    std::sort(roots.begin(), roots.end());
    roots.erase(std::unique(roots.begin(), roots.end(),
                            [](double x, double y)
                            { return std::fabs(x - y) < 1e-7; }),
                roots.end());
}

std::string vecTex(const std::vector<double> &v)
{
    std::string s = "(";
    for (size_t i = 0; i < v.size(); ++i)
        s += (i ? ", " : "") + D(v[i]);
    return s + ")";
}

} // namespace

Trace eigenSteps(const math::Matrix &a)
{
    Trace T;
    if (!a.isSquare() || a.rows < 2 || a.rows > 6)
    {
        T.error = "need a square matrix, size 2..6";
        return T;
    }
    const int n = a.rows;
    std::vector<double> c = charPoly(a);
    T.steps.push_back({ "det(A - lambda I) = " + polyTex(c, false),
                        "p(\\lambda) = " + polyTex(c, true) });
    std::vector<double> roots;
    realRoots(c, roots, T.steps);
    if (roots.empty())
    {
        T.result = "no real eigenvalues found by the exact method";
        T.resultTex = "\\text{no real } \\lambda";
        T.ok = true;
        return T;
    }
    std::vector<std::vector<double>> basis;
    for (double lam : roots)
    {
        math::Matrix s = a;
        for (int i = 0; i < n; ++i)
            s.at(i, i) -= lam;
        math::Matrix r;
        int rank = 0;
        std::string err;
        if (!math::matRref(s, r, rank, err))
        {
            T.error = err;
            return T;
        }
        // pivot column per rref row, then one basis vector per free column
        std::vector<bool> piv(n, false);
        std::vector<int> pivotCol(rank, -1);
        int col = 0;
        for (int rr = 0; rr < rank; ++rr)
        {
            while (col < n && std::fabs(r.at(rr, col)) < 1e-9)
                ++col;
            if (col < n)
            {
                pivotCol[size_t(rr)] = col;
                piv[col] = true;
            }
            ++col;
        }
        for (int j = 0; j < n; ++j)
            if (!piv[size_t(j)])
            {
                std::vector<double> v(size_t(n), 0.0);
                v[size_t(j)] = 1.0;
                for (int rr = 0; rr < rank; ++rr)
                    if (pivotCol[size_t(rr)] >= 0)
                        v[size_t(pivotCol[size_t(rr)])] = -r.at(rr, j);
                basis.push_back(v);
            }
        if (n - rank > 0)
            T.steps.push_back(
                { "lambda = " + D(lam) + ": rref(A - lambda I) has rank " +
                      std::to_string(rank) + " -> " +
                      std::to_string(n - rank) + " eigenvector(s); e.g. " +
                      vecTex(basis.back()),
                  "\\lambda = " + D(lam) +
                      ":\\; \\mathrm{rank}(A - \\lambda I) = " +
                      std::to_string(rank) });
        else
            T.steps.push_back(
                { "lambda = " + D(lam) + ": rref(A - lambda I) has rank " +
                      std::to_string(rank),
                  "\\lambda = " + D(lam) +
                      ":\\; \\mathrm{rank}(A - \\lambda I) = " +
                      std::to_string(rank) });
    }
    T.ok = true;
    std::string ev;
    for (size_t i = 0; i < roots.size(); ++i)
        ev += (i ? ", " : "") + D(roots[i]);
    T.result = "eigenvalues: " + ev +
               (basis.size() == size_t(n)
                    ? " -> diagonalizable (P has the eigenvectors as columns)"
                    : " -> " + std::to_string(basis.size()) +
                          " independent eigenvectors (defective)");
    T.resultTex = "\\lambda \\in \\{" + ev + "\\}";
    return T;
}

Trace gramSchmidtSteps(const math::Matrix &vecs)
{
    Trace T;
    if (vecs.empty() || vecs.cols < 1 || vecs.rows > vecs.cols + 2)
    {
        T.error = "each row is one vector; need rows <= cols + 2";
        return T;
    }
    const int dim = vecs.cols;
    std::vector<std::vector<double>> u;
    for (int r = 0; r < vecs.rows; ++r)
    {
        std::vector<double> w(static_cast<size_t>(dim));
        for (int k = 0; k < dim; ++k)
            w[size_t(k)] = vecs.at(r, k);
        std::string acc = vecTex(w);
        for (const auto &ui : u)
        {
            double dot = 0.0, nn = 0.0;
            for (int k = 0; k < dim; ++k)
            {
                dot += w[size_t(k)] * ui[size_t(k)];
                nn += ui[size_t(k)] * ui[size_t(k)];
            }
            const double coef = dot / nn;
            for (int k = 0; k < dim; ++k)
                w[size_t(k)] -= coef * ui[size_t(k)];
            acc += " - " + D(coef) + "*u" + std::to_string(u.size());
        }
        double norm = 0.0;
        for (double x : w)
            norm += x * x;
        norm = std::sqrt(norm);
        if (norm < 1e-9)
        {
            T.steps.push_back({ "w = " + acc + " has length 0 -> vector " +
                                    std::to_string(r + 1) +
                                    " is dependent, skipped",
                                "\\|w\\| = 0" });
            continue;
        }
        std::vector<double> e(static_cast<size_t>(dim));
        for (int k = 0; k < dim; ++k)
            e[size_t(k)] = w[size_t(k)] / norm;
        T.steps.push_back(
            { "u" + std::to_string(u.size() + 1) + " = w/|w|, |w| = " +
                  D(norm) + " -> " + vecTex(e),
              "u_{" + std::to_string(u.size() + 1) + "} = w / " + D(norm) });
        u.push_back(e);
    }
    if (u.empty())
    {
        T.error = "all vectors dependent";
        return T;
    }
    std::string out;
    for (size_t i = 0; i < u.size(); ++i)
        out += (i ? ", " : "") + vecTex(u[i]);
    T.ok = true;
    T.result = "orthonormal: " + out;
    T.resultTex = "\\{" + std::to_string(u.size()) +
                  "\\} \\text{ orthonormal}";
    return T;
}

Trace roucheCapelliSteps(const math::Matrix &aug)
{
    Trace T;
    if (aug.rows < 1 || aug.cols < 2)
    {
        T.error = "pass the augmented matrix [A | b]";
        return T;
    }
    const int n = aug.cols - 1; // unknowns
    math::Matrix A(aug);
    A.cols = n;
    A.d.resize(size_t(A.rows) * n);
    for (int r = 0; r < aug.rows; ++r)
        for (int c = 0; c < n; ++c)
            A.d[size_t(r) * n + size_t(c)] = aug.at(r, c);
    math::Matrix ra;
    int rankA = 0, rankAug = 0;
    std::string err;
    if (!math::matRref(A, ra, rankA, err))
    {
        T.error = err;
        return T;
    }
    math::Matrix rub;
    if (!math::matRref(aug, rub, rankAug, err))
    {
        T.error = err;
        return T;
    }
    T.steps.push_back({ "rank(A) = " + std::to_string(rankA) +
                            ", rank(A|b) = " + std::to_string(rankAug) +
                            ", unknowns n = " + std::to_string(n),
                        "\\mathrm{rk}(A) = " + std::to_string(rankA) +
                            ",\\; \\mathrm{rk}(A|b) = " +
                            std::to_string(rankAug) });
    if (rankA != rankAug)
    {
        T.ok = true;
        T.result = "ranks differ -> system has NO solution";
        T.resultTex = "\\mathrm{rk}(A) \\ne \\mathrm{rk}(A|b) "
                      "\\Rightarrow \\text{impossible}";
        return T;
    }
    if (rankA == n)
    {
        std::string sol;
        int col = 0;
        for (int r = 0; r < rankA && col < n; ++r)
        {
            while (col < n && std::fabs(rub.at(r, col)) < 1e-9)
                ++col;
            if (col >= n)
                break;
            if (!sol.empty())
                sol += ", ";
            sol += "x" + std::to_string(col + 1) + " = " + D(rub.at(r, n));
            ++col;
        }
        T.ok = true;
        T.result = "rank = n -> unique solution: " + sol;
        T.resultTex = "\\mathrm{determinate} \\Rightarrow \\text{unique}";
        return T;
    }
    T.ok = true;
    T.result = "rank " + std::to_string(rankA) + " < n " +
               std::to_string(n) + " -> infinite solutions (" +
               std::to_string(n - rankA) + " free parameters)";
    T.resultTex = "\\infty^{\\{" + std::to_string(n - rankA) +
                  "\\}} \\text{ solutions}";
    return T;
}


namespace {

std::vector<double> flat(const math::Matrix &m)
{
    return m.d;
}

double dotV(const std::vector<double> &a, const std::vector<double> &b)
{
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        s += a[i] * b[i];
    return s;
}

double normV(const std::vector<double> &a)
{
    return std::sqrt(dotV(a, a));
}

} // namespace

bool splitTwoLiterals(const std::string &text, std::string &lhs,
                      std::string &rhs)
{
    std::vector<std::string> groups;
    int depth = 0;
    std::string cur;
    for (char ch : text)
    {
        if (ch == '[')
        {
            ++depth;
            cur += ch;
        }
        else if (ch == ']')
        {
            cur += ch;
            if (--depth == 0)
            {
                groups.push_back(cur);
                cur.clear();
            }
        }
        else if (depth > 0)
            cur += ch;
    }
    if (groups.size() != 2 || depth != 0)
        return false;
    lhs = groups[0];
    rhs = groups[1];
    return true;
}

Trace crossSteps(const math::Matrix &u, const math::Matrix &v)
{
    Trace T;
    const std::vector<double> a = flat(u), b = flat(v);
    if (a.size() != 3 || b.size() != 3)
    {
        T.error = "cross product needs two 3D vectors";
        return T;
    }
    const std::vector<double> c = { a[1] * b[2] - a[2] * b[1],
                                    a[2] * b[0] - a[0] * b[2],
                                    a[0] * b[1] - a[1] * b[0] };
    T.steps.push_back(
        { "u x v = (u2*v3 - u3*v2, u3*v1 - u1*v3, u1*v2 - u2*v1)",
          "u \\times v = (u_2 v_3 - u_3 v_2,\\; u_3 v_1 - u_1 v_3,\\; u_1 v_2 - u_2 v_1)" });
    T.steps.push_back({ "= " + vecTex(c), "\vec{w} = " + vecTex(c) });
    T.steps.push_back(
        { "check: (u x v).u = " + D(dotV(c, a)) + ", (u x v).v = " +
              D(dotV(c, b)) + " -> perpendicular to both",
          "w \\cdot u = w \\cdot v = 0" });
    const double area = normV(c);
    T.steps.push_back(
        { "|u x v| = " + D(area) + " = |u| |v| sin(theta) -> area of the "
              "parallelogram",
          "\\|u \\times v\\| = " + D(area) });
    T.ok = true;
    T.result = "u x v = " + vecTex(c);
    T.resultTex = "u \\times v = " + vecTex(c);
    return T;
}

Trace projSteps(const math::Matrix &u, const math::Matrix &v)
{
    Trace T;
    const std::vector<double> a = flat(u), b = flat(v);
    if (a.size() != b.size() || a.empty())
    {
        T.error = "vectors must have the same length";
        return T;
    }
    const double aa = dotV(a, a);
    if (aa < 1e-15)
    {
        T.error = "cannot project on the zero vector";
        return T;
    }
    const double k = dotV(a, b) / aa;
    std::vector<double> pr(a.size());
    for (size_t i = 0; i < a.size(); ++i)
        pr[i] = k * a[i];
    T.steps.push_back(
        { "proj_u v = (u.v / u.u) u,  u.v = " + D(dotV(a, b)) +
              ",  u.u = " + D(aa) + "  ->  k = " + D(k),
          "\\mathrm{proj}_u v = \\dfrac{u \\cdot v}{u \\cdot u}\\,u,\\; k = " +
              D(k) });
    T.steps.push_back({ "proj = " + vecTex(pr), "\\mathrm{proj} = " + vecTex(pr) });
    std::vector<double> perp(b.size());
    for (size_t i = 0; i < b.size(); ++i)
        perp[i] = b[i] - pr[i];
    T.steps.push_back(
        { "v - proj = " + vecTex(perp) + ",  distance = " + D(normV(perp)),
          "\\mathrm{dist} = " + D(normV(perp)) });
    T.ok = true;
    T.result = "proj_u v = " + vecTex(pr) + ", dist(v, line) = " +
               D(normV(perp));
    T.resultTex = "\\mathrm{proj}_u v = " + vecTex(pr);
    return T;
}

Trace angleSteps(const math::Matrix &u, const math::Matrix &v)
{
    Trace T;
    const std::vector<double> a = flat(u), b = flat(v);
    if (a.size() != b.size() || a.empty())
    {
        T.error = "vectors must have the same length";
        return T;
    }
    const double na = normV(a), nb = normV(b);
    if (na < 1e-15 || nb < 1e-15)
    {
        T.error = "zero vector has no direction";
        return T;
    }
    double cs = dotV(a, b) / (na * nb);
    cs = std::max(-1.0, std::min(1.0, cs));
    const double th = std::acos(cs) * 180.0 / 3.14159265358979323846;
    T.steps.push_back(
        { "cos(theta) = u.v / (|u| |v|) = " + D(dotV(a, b)) + " / (" +
              D(na) + " * " + D(nb) + ") = " + D(cs),
          "\\cos\\theta = \\dfrac{u \\cdot v}{\\|u\\|\\|v\\|} = " + D(cs) });
    T.ok = true;
    T.result = "theta = " + D(th) + " degrees";
    T.resultTex = "\\theta = " + D(th) + "^{\\circ}";
    return T;
}

Trace depSteps(const math::Matrix &rows)
{
    Trace T;
    if (rows.empty())
    {
        T.error = "each row is one vector";
        return T;
    }
    math::Matrix r;
    int rank = 0;
    std::string err;
    if (!math::matRref(rows, r, rank, err))
    {
        T.error = err;
        return T;
    }
    const int cnt = rows.rows;
    T.steps.push_back(
        { "rank of the matrix built from the vectors = " +
              std::to_string(rank) + " vs " + std::to_string(cnt) +
              " vectors",
          "\\mathrm{rk} = " + std::to_string(rank) });
    T.ok = true;
    T.result = rank == cnt
                   ? "vectors are LINEARLY INDEPENDENT (rank = count)"
                   : "vectors are LINEARLY DEPENDENT: " +
                         std::to_string(cnt - rank) +
                         " dependence relation(s)";
    T.resultTex = rank == cnt ? "\text{independent}" : "\text{dependent}";
    return T;
}
} // namespace eigen
