#include "poly.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace poly
{

// ---------- mini parser: expression string -> ascending coefficients ----
namespace
{

struct Poly
{
    std::vector<double> c; // c[i] x^i
    Poly() : c(1, 0.0) {}
    Poly(double k) : c(1, k) {}
    static Poly X()
    {
        Poly p;
        p.c.push_back(1.0);
        return p;
    }
    void trim()
    {
        while (c.size() > 1 && c.back() == 0.0)
            c.pop_back();
    }
};

Poly pAdd(const Poly &a, const Poly &b, double sgn)
{
    Poly r = a;
    for (size_t i = 0; i < b.c.size(); ++i)
    {
        if (r.c.size() <= i)
            r.c.resize(i + 1, 0.0);
        r.c[i] += sgn * b.c[i];
    }
    r.trim();
    return r;
}

Poly pMul(const Poly &a, const Poly &b)
{
    Poly r;
    r.c.assign(a.c.size() + b.c.size() - 1, 0.0);
    for (size_t i = 0; i < a.c.size(); ++i)
        for (size_t j = 0; j < b.c.size(); ++j)
            r.c[i + j] += a.c[i] * b.c[j];
    r.trim();
    return r;
}

struct PParse
{
    const std::string &s;
    size_t i = 0;
    bool bad = false;
    std::string why;
    explicit PParse(const std::string &str) : s(str) {}

    void skip()
    {
        while (i < s.size() && isspace((unsigned char)s[i]))
            ++i;
    }
    char peek()
    {
        skip();
        return i < s.size() ? s[i] : '\0';
    }
    Poly fail(const std::string &m)
    {
        bad = true;
        why = m;
        return Poly();
    }

    // tokenizer-ish: number, x, (expr), or known constant
    Poly atom()
    {
        skip();
        if (i >= s.size())
            return fail("empty expression");
        char ch = s[i];
        if (ch == '(')
        {
            ++i;
            Poly v = expr();
            skip();
            if (peek() != ')')
                return fail("missing )");
            ++i;
            return v;
        }
        if (isdigit((unsigned char)ch) || ch == '.')
        {
            size_t st = i;
            while (i < s.size() &&
                   (isdigit((unsigned char)s[i]) || s[i] == '.' ||
                    s[i] == 'e' || s[i] == 'E' ||
                    ((s[i] == '+' || s[i] == '-') && i > st &&
                     (s[i - 1] == 'e' || s[i - 1] == 'E'))))
                ++i;
            return Poly(strtod(s.substr(st, i - st).c_str(), nullptr));
        }
        if (isalpha((unsigned char)ch) || ch == '_')
        {
            size_t st = i;
            while (i < s.size() &&
                   (isalnum((unsigned char)s[i]) || s[i] == '_'))
                ++i;
            const std::string name = s.substr(st, i - st);
            if (name == "x" || name == "X")
                return Poly::X();
            if (name == "pi")
                return Poly(3.14159265358979323846);
            if (name == "e")
                return Poly(2.71828182845904523536);
            return fail("not a polynomial in x: '" + name + "'");
        }
        return fail("unexpected character");
    }

    Poly unary()
    {
        skip();
        if (peek() == '-')
        {
            ++i;
            Poly v = unary();
            return pAdd(Poly(), v, -1.0);
        }
        if (peek() == '+')
        {
            ++i;
            return unary();
        }
        return power();
    }

    Poly power()
    {
        Poly base = atom();
        skip();
        if (peek() == '^')
        {
            ++i;
            Poly ex = unary();
            if (ex.c.size() != 1)
                return fail("x must not be in an exponent");
            const double k = ex.c[0];
            if (fabs(k - floor(k)) > 1e-12 || k < 0 || k > 8)
                return fail("only whole-number exponents up to 8");
            Poly r(1.0);
            for (long n = 0; n < (long)k; ++n)
                r = pMul(r, base);
            return r;
        }
        return base;
    }

    // implicit multiplication: 2x, x(x+1)...
    Poly mul()
    {
        Poly a = power();
        for (;;)
        {
            const char ch = peek();
            Poly b;
            if (ch == '*' || ch == '/')
            {
                ++i;
                b = power();
            }
            else if (ch == '(' || isalpha((unsigned char)ch) ||
                     isdigit((unsigned char)ch) || ch == '.')
            {
                b = power(); // implicit *
            }
            else
                break;
            if (bad)
                return a;
            const bool isDiv = ch == '/';
            if (isDiv)
            {
                if (b.c.size() != 1)
                    return fail("only division by numbers is polynomial");
                a = pMul(a, Poly(1.0 / b.c[0]));
            }
            else
                a = pMul(a, b);
        }
        return a;
    }

    Poly expr()
    {
        Poly a = mul();
        while (!bad)
        {
            const char ch = peek();
            if (ch == '+' || ch == '-')
            {
                ++i;
                a = pAdd(a, mul(), ch == '+' ? 1.0 : -1.0);
            }
            else
                break;
        }
        return a;
    }
};

double horner(const std::vector<double> &c, double x)
{
    double v = 0.0;
    for (size_t i = c.size(); i-- > 0;)
        v = v * x + c[i];
    return v;
}

std::string n(double v)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%.12g", v);
    return buf;
}

// pretty x^k term printer for the trace header
std::string polyTex(const std::vector<double> &c)
{
    std::string s;
    for (size_t i = c.size(); i-- > 0;)
    {
        const double a = c[i];
        if (fabs(a) < 1e-12)
            continue;
        if (!s.empty())
            s += a < 0 ? " - " : " + ";
        const double aa = fabs(a);
        std::string coef;
        if (i == 0 || fabs(aa - 1.0) > 1e-12)
            coef = n(aa);
        std::string xs;
        if (i == 1)
            xs = "x";
        else if (i >= 2)
            xs = "x^{" + std::to_string(i) + "}";
        s += coef + xs;
    }
    return s.empty() ? "0" : s;
}

} // namespace

bool coefficients(const std::string &expr, std::vector<double> &c,
                  int &degree, std::string &err)
{
    PParse pp(expr);
    Poly p = pp.expr();
    if (pp.bad || pp.i != expr.size())
    {
        err = pp.why.empty() ? "expression has more tokens" : pp.why;
        return false;
    }
    p.trim();
    degree = (int)p.c.size() - 1;
    if (degree < 1)
    {
        err = "constant: no root to find";
        return false;
    }
    c = p.c;
    return true;
}

SolveResult solve(const std::vector<double> &cin, int degree, double lo,
                  double hi)
{
    SolveResult R;
    R.isPoly = true;
    std::vector<double> c = cin;
    R.steps.push_back({"polynomial: f(x) = " + polyTex(c),
                       "f(x) = " + polyTex(c)});

    // ---- degree 1 -------------------------------------------------------
    if (degree == 1)
    {
        const double r = -c[0] / c[1];
        R.steps.push_back({"linear: x = " + n(r),
                           "x = -\\frac{" + n(c[0]) + "}{" + n(c[1]) +
                               "} = " + n(r)});
        R.roots.push_back(r);
        R.exactPath = true;
        return R;
    }

    // ---- rational root test ----------------------------------------------
    // try to scale to integer coefficients (up to x12)
    std::vector<long long> ic(c.size());
    bool ints = false;
    for (long long g = 1; g <= 12 && !ints; ++g)
    {
        bool ok = true;
        for (size_t k = 0; k < c.size(); ++k)
        {
            const double v = c[k] * (double)g;
            if (fabs(v - round(v)) > 1e-9)
            {
                ok = false;
                break;
            }
            ic[k] = (long long)round(v);
        }
        ints = ok;
    }
    std::vector<double> cur = c;
    int deg = degree;
    std::set<double> found;

    // Quadratics go straight to the standard formula (-b +/- sqrt(D))/2A,
    // the way people actually solve them; Ruffini is only shown for deg >= 3.
    if (ints && deg >= 3)
    {
        std::vector<long long> ps, qs;
        const long long a0 = llabs(ic[0]) ? llabs(ic[0]) : 1;
        const long long an = llabs(ic.back()) ? llabs(ic.back()) : 1;
        for (long long d = 1; d * d <= std::max<long long>(a0, 1) && ps.size() < 24; ++d)
            if (a0 % d == 0)
            {
                ps.push_back(d);
                if (a0 / d != d)
                    ps.push_back(a0 / d);
            }
        for (long long d = 1; d * d <= an && qs.size() < 12; ++d)
            if (an % d == 0)
            {
                qs.push_back(d);
                if (an / d != d)
                    qs.push_back(an / d);
            }
        std::set<std::pair<long long, long long>> seen;
        std::vector<double> cands;
        for (long long p : ps)
            for (long long q : qs)
            {
                if (!seen.insert({p, q}).second)
                    continue;
                cands.push_back((double)p / (double)q);
                cands.push_back(-(double)p / (double)q);
            }
        std::sort(cands.begin(), cands.end());
        std::string candTxt;
        for (size_t k = 0; k < cands.size() && k < 10; ++k)
        {
            if (k)
                candTxt += ", ";
            candTxt += n(cands[k]);
        }
        R.steps.push_back(
            {"rational root test: candidates " + candTxt + " ...",
             "\\text{candidates } p \\mid " + n(fabs(c.front())) +
                 ",\\ q \\mid " + n(fabs(c.back()))});
        while (deg >= 2)
        {
            double root = 0.0;
            bool got = false;
            for (double r : cands)
            {
                if (fabs(horner(cur, r)) < 1e-9)
                {
                    root = r;
                    got = true;
                    break;
                }
            }
            if (!got)
                break;
            found.insert(root);
            // Ruffini synthetic division on cur
            std::vector<double> q(cur.size() - 1, 0.0);
            q.assign(cur.size() - 1, 0.0);
            q[cur.size() - 2] = cur.back();
            for (size_t k = cur.size() - 2; k-- > 0;)
                q[k] = cur[k + 1] + root * q[k + 1];
            std::vector<double> dq(q.begin(), q.end()); // ascending
            R.steps.push_back(
                {"root x = " + n(root) + " -> factor (x " +
                     (root < 0 ? "+ " + n(-root) : "- " + n(root)) + ")",
                 "f(" + n(root) + ") = 0 \\quad \\Rightarrow \\quad (x" +
                     (root < 0 ? "+" + n(-root) : "-" + n(root)) + ")"});
            R.steps.push_back(
                {"quotient: " + polyTex(dq), "Q(x) = " + polyTex(dq)});
            cur = dq;
            --deg;
        }
    }
    else if (deg >= 3)
    {
        R.steps.push_back({"coefficients are not rational: no Ruffini",
                           "\\text{coefficients not rational}"});
    }

    for (double r : found)
        R.roots.push_back(r);

    if (deg == 1)
    {
        const double r = -cur[0] / cur[1];
        R.steps.push_back({"linear leftover: x = " + n(r),
                           "x = " + n(r)});
        if (found.insert(r).second)
            R.roots.push_back(r);
        R.exactPath = true;
    }
    // ---- leftover quadratic / cubic / quartic ----------------------------
    if (deg == 2)
    {
        const double A = cur[2], B = cur[1], C = cur[0];
        const double D = B * B - 4 * A * C;
        R.steps.push_back({"quadratic" + std::string(degree == 2 ? " equation" : " leftover") +
                               ": A=" + n(A) + " B=" + n(B) +
                               " C=" + n(C) + ", disc = " + n(D),
                           "A = " + n(A) + ",\\ B = " + n(B) +
                               ",\\ C = " + n(C) +
                               ",\\ \\Delta = " + n(D)});
        if (D >= -1e-12)
        {
            const double sq = sqrt(std::max(0.0, D));
            const double r1 = (-B - sq) / (2 * A);
            const double r2 = (-B + sq) / (2 * A);
            R.steps.push_back(
                {"x = (-B +/- sqrt(D)) / 2A = " + n(r1) + ", " + n(r2),
                 "x = \\frac{-" + n(B) + " \\pm \\sqrt{" + n(D) +
                     "}}{2 \\cdot " + n(A) + "} = " + n(r1) + ",\\ " + n(r2)});
            if (found.insert(r1).second)
                R.roots.push_back(r1);
            if (found.insert(r2).second)
                R.roots.push_back(r2);
            R.exactPath = true;
        }
        else
            R.steps.push_back({"discriminant < 0: no real roots here",
                               "\\Delta < 0: \\text{no real roots}"});
    }
    else if (deg == 3 && !found.empty() == false)
    {
        // irreducible cubic: Cardano on depressed form
        const double a = cur[3], b = cur[2], cc = cur[1], d = cur[0];
        const double p = (3 * a * cc - b * b) / (3 * a * a);
        const double q = (2 * b * b * b - 9 * a * b * cc + 27 * a * a * d) /
                         (27 * a * a * a);
        const double D = (q / 2) * (q / 2) + (p / 3) * (p / 3) * (p / 3);
        R.steps.push_back({"cubic has no rational roots -> Cardano",
                           "\\text{Cardano: } t^{3} + " + n(p) + "t + " +
                               n(q)});
        if (D >= -1e-12)
        {
            const double sq = sqrt(std::max(0.0, D));
            const double u = std::cbrt(-q / 2 + sq);
            const double v = std::cbrt(-q / 2 - sq);
            const double r = u + v - b / (3 * a);
            R.steps.push_back({"x = cbrt(-q/2+sqrt(D)) + cbrt(-q/2-sqrt(D)) = " +
                                   n(r),
                               "x = \\sqrt[3]{" + n(-q / 2 + sq) + "} + " +
                                   "\\sqrt[3]{" + n(-q / 2 - sq) + "} = " + n(r)});
            R.roots.push_back(r);
            R.exactPath = true;
        }
        else
        {
            R.note = "casus irreducibilis (3 real roots, trig form)";
            for (int k = 0; k < 3; ++k)
            {
                const double arg =
                    (1.0 / 3.0) * asin(std::max(-1.0, std::min(
                        1.0, (3.0 * q) / (2.0 * p) *
                                 sqrt(-3.0 / p)))) -
                    2.0 * 3.14159265358979323846 * (double)k / 3.0;
                const double t = 2.0 * sqrt(-p / 3.0) * sin(arg);
                R.roots.push_back(t - b / (3 * a));
            }
            std::sort(R.roots.begin(), R.roots.end());
            R.steps.push_back(
                {"three real roots (trigonometric form)",
                 "\\text{three real roots}"});
            R.exactPath = true;
        }
    }
    else if (deg >= 3)
    {
        R.note = "leftover degree " + std::to_string(deg) + " has no rational roots";
    }

    std::sort(R.roots.begin(), R.roots.end());
    if (lo < hi && !R.roots.empty())
    {
        // keep compatibility: pick root inside interval if asked
        for (double r : R.roots)
            if (r >= lo && r <= hi)
            {
                R.steps.push_back({"root in interval: x = " + n(r),
                                   "x = " + n(r)});
                break;
            }
    }
    return R;
}

FactorResult factorize(const std::vector<double> &cin, int degree)
{
    FactorResult F;
    std::vector<double> cur = cin;
    int deg = degree;
    if (deg < 1)
    {
        F.note = "constant: nothing to factor";
        return F;
    }
    F.ok = true;
    F.steps.push_back({"factor: " + polyTex(cur), "f(x) = " + polyTex(cur)});

    // scale to integer coefficients (same trick as solve)
    std::vector<long long> ic(cur.size());
    bool ints = false;
    for (long long g = 1; g <= 12 && !ints; ++g)
    {
        bool ok = true;
        for (size_t k = 0; k < cur.size(); ++k)
        {
            const double v = cur[k] * (double)g;
            if (fabs(v - round(v)) > 1e-9)
            {
                ok = false;
                break;
            }
            ic[k] = (long long)round(v);
        }
        ints = ok;
    }

    std::vector<double> roots; // with multiplicity, found linear factors
    const double origLead = cur.back();

    // rational candidate roots
    std::vector<double> cands;
    if (ints)
    {
        std::vector<long long> ps, qs;
        const long long a0 = llabs(ic[0]) ? llabs(ic[0]) : 1;
        const long long an = llabs(ic.back()) ? llabs(ic.back()) : 1;
        for (long long d = 1; d * d <= std::max<long long>(a0, 1) && ps.size() < 24; ++d)
            if (a0 % d == 0)
            {
                ps.push_back(d);
                if (a0 / d != d)
                    ps.push_back(a0 / d);
            }
        for (long long d = 1; d * d <= an && qs.size() < 12; ++d)
            if (an % d == 0)
            {
                qs.push_back(d);
                if (an / d != d)
                    qs.push_back(an / d);
            }
        std::set<std::pair<long long, long long>> seen;
        for (long long p : ps)
            for (long long q : qs)
            {
                if (!seen.insert({p, q}).second)
                    continue;
                cands.push_back((double)p / (double)q);
                cands.push_back(-(double)p / (double)q);
            }
        std::sort(cands.begin(), cands.end());
    }

    while (deg >= 1)
    {
        double root = 0.0;
        bool got = false;
        for (double r : cands)
            if (fabs(horner(cur, r)) < 1e-9)
            {
                root = r;
                got = true;
                break;
            }
        if (!got && deg == 3)
        {
            // one irrational real root: peel it approximately via Cardano
            const double a = cur[3], b = cur[2], cc = cur[1], d = cur[0];
            const double p = (3 * a * cc - b * b) / (3 * a * a);
            const double q =
                (2 * b * b * b - 9 * a * b * cc + 27 * a * a * d) /
                (27 * a * a * a);
            const double D = (q / 2) * (q / 2) + (p / 3) * (p / 3) * (p / 3);
            if (D >= -1e-12)
            {
                const double sq = sqrt(std::max(0.0, D));
                root = std::cbrt(-q / 2 + sq) + std::cbrt(-q / 2 - sq) -
                       b / (3 * a);
                got = true;
                F.note = "approximate factorization (irrational real root)";
                F.steps.push_back({"irrational real root via Cardano: " + n(root),
                                   "x_0 = " + n(root)});
            }
        }
        if (!got)
            break;
        roots.push_back(root);
        std::vector<double> q(cur.size() - 1, 0.0);
        q[cur.size() - 2] = cur.back();
        for (size_t k = cur.size() - 2; k-- > 0;)
            q[k] = cur[k + 1] + root * q[k + 1];
        F.steps.push_back({"divide by (x " +
                               (root < 0 ? "+ " + n(-root) : "- " + n(root)) +
                               ") -> " + polyTex(q),
                           "Q(x) = " + polyTex(q)});
        cur = q;
        --deg;
    }

    // build the factored string
    std::string txt, tex;
    // Prefix the original leading coefficient only when everything was
    // peeled into linear factors (cur == [origLead]); otherwise the
    // leftover quadratic already carries it.
    if (deg == 0 && !roots.empty() && fabs(origLead - 1.0) > 1e-12)
    {
        txt = n(origLead);
        tex = n(origLead) + " \\cdot ";
    }
    // group multiplicities
    std::sort(roots.begin(), roots.end());
    size_t i = 0;
    while (i < roots.size())
    {
        size_t j = i;
        while (j + 1 < roots.size() && fabs(roots[j + 1] - roots[i]) < 1e-9)
            ++j;
        const size_t mult = j - i + 1;
        const double r = roots[i];
        std::string one, oneTex;
        if (fabs(r) < 1e-12)
        {
            one = "x";
            oneTex = "x";
        }
        else
        {
            one = "(x" + (r < 0 ? " + " + n(-r) : " - " + n(r)) + ")";
            oneTex = "(x" + (r < 0 ? "+" + n(-r) : "-" + n(r)) + ")";
        }
        if (mult > 1)
        {
            one += "^" + std::to_string(mult);
            oneTex += "^{" + std::to_string(mult) + "}";
        }
        txt += one;
        tex += oneTex;
        F.factors.push_back(one);
        i = j + 1;
    }
    if (deg >= 1)
    {
        // leftover quadratic (or higher): keep as-is
        std::string pTex = polyTex(cur);
        if (deg >= 2)
        {
            const double A = cur[2], B = cur[1], C = cur[0];
            const double D = B * B - 4 * A * C;
            if (D < -1e-12)
            {
                F.note = (F.note.empty() ? "" : F.note + "; ") +
                         "quadratic leftover has no real roots";
            }
        }
        txt += "(" + pTex + ")";
        tex += "\\left(" + pTex + "\\right)";
        F.factors.push_back("(" + pTex + ")");
    }
    F.factored = txt;
    F.factoredTex = tex;
    return F;
}

} // namespace poly
