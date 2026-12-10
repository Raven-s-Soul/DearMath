#include "numth.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <climits>
#include <cstdlib>
#include <sstream>

namespace numth
{
namespace
{
std::string N(long long v) { return std::to_string(v); }

// absolute value safe for the ranges we accept
long long abssl(long long v) { return v < 0 ? -v : v; }

// Portable 64-bit overflow guards (MSVC has no __int128).
bool mulOverflows(long long a, long long b)
{
    a = a < 0 ? -a : a;
    b = b < 0 ? -b : b;
    if (a == 0 || b == 0)
        return false;
    return a > LLONG_MAX / b;
}

// iterative xgcd; also returns the Euclid chain (a = q b + r lines)
struct XG
{
    long long g = 0, x = 1, y = 0;
};

long long gcdll(long long a, long long b)
{
    a = abssl(a);
    b = abssl(b);
    while (b)
    {
        const long long t = a % b;
        a = b;
        b = t;
    }
    return a;
}

XG xgcd(long long a, long long b)
{
    long long old_r = a, r = b, old_s = 1, s = 0, old_t = 0, t = 1;
    while (r != 0)
    {
        const long long q = old_r / r;
        const long long nr = old_r - q * r;
        old_r = r;
        r = nr;
        const long long ns = old_s - q * s;
        old_s = s;
        s = ns;
        const long long nt = old_t - q * t;
        old_t = t;
        t = nt;
    }
    return {old_r, old_s, old_t};
}
} // namespace

bool parseInts(const std::string &line, std::vector<long long> &out,
               std::string &error)
{
    std::istringstream is(line);
    std::string tok;
    while (is >> tok)
    {
        size_t pos = 0;
        try
        {
            out.push_back(std::stoll(tok, &pos));
        }
        catch (...)
        {
            error = "not an integer: '" + tok + "'";
            return false;
        }
        if (pos != tok.size())
        {
            error = "not an integer: '" + tok + "'";
            return false;
        }
        if (out.back() > 4000000000000000000LL ||
            out.back() < -4000000000000000000LL)
        {
            error = "value too large: '" + tok + "'";
            return false;
        }
    }
    if (out.empty())
    {
        error = "expected integer arguments";
        return false;
    }
    return true;
}

Trace gcdSteps(long long a, long long b)
{
    Trace T;
    a = abssl(a);
    b = abssl(b);
    if (a == 0 && b == 0)
    {
        T.error = "gcd(0, 0) is undefined";
        return T;
    }
    long long x = std::max(a, b), y = std::min(a, b);
    T.steps.push_back({"Euclidean algorithm: divide until the remainder is 0",
                       "\\text{Euclid: divide until } r = 0"});
    while (y != 0)
    {
        const long long q = x / y, r = x % y;
        T.steps.push_back({N(x) + " = " + N(q) + " * " + N(y) + " + " + N(r),
                           N(x) + " = " + N(q) + " \\cdot " + N(y) +
                               " + " + N(r)});
        x = y;
        y = r;
    }
    T.ok = true;
    T.result = "gcd(" + N(a) + ", " + N(b) + ") = " + N(x);
    T.resultTex = "\\gcd(" + N(a) + ", " + N(b) + ") = " + N(x);
    return T;
}

Trace lcmSteps(long long a, long long b)
{
    Trace T = gcdSteps(a, b);
    if (!T.ok)
        return T;
    const long long g = gcdll(a, b);
    a = abssl(a);
    b = abssl(b);
    if (mulOverflows(a / g, b))
    {
        T.error = "lcm too large";
        T.ok = false;
        return T;
    }
    const long long l = (a / g) * b;
    T.steps.push_back({"lcm(a, b) = a * b / gcd(a, b)",
                       "\\mathrm{lcm}(a,b) = \\dfrac{a \\cdot b}"
                       "{\\gcd(a,b)}"});
    T.result = "lcm(" + N(a) + ", " + N(b) + ") = " + N(l);
    T.resultTex = "\\mathrm{lcm}(" + N(a) + ", " + N(b) + ") = " + N(l);
    return T;
}

Trace bezoutSteps(long long a, long long b)
{
    Trace T;
    if (a == 0 && b == 0)
    {
        T.error = "bezout(0, 0) is undefined";
        return T;
    }
    const XG r = xgcd(a, b);
    T.steps.push_back({"Extended Euclid: track each remainder as a combination "
                       "of a and b",
                       "\\text{extended Euclid: } r_i = s_i a + t_i b"});
    long long x = abssl(a), y = abssl(b);
    x = std::max(x, y);
    const long long A0 = a, B0 = b;
    // forward pass printing the combination for every remainder
    long long old_r = A0, rr = B0, old_s = 1, s = 0, old_t = 0, t = 1;
    T.steps.push_back({"r = " + N(old_r) + "  (" + N(old_s) + "*a + " +
                           N(old_t) + "*b)",
                       old_r == A0 ? "r_0 = a" : "r_0 = a"});
    T.steps.push_back({"r = " + N(rr) + "  (" + N(s) + "*a + " + N(t) + "*b)",
                       "r_1 = b"});
    while (rr != 0)
    {
        const long long q = old_r / rr;
        const long long nr = old_r - q * rr;
        old_r = rr;
        rr = nr;
        const long long ns = old_s - q * s;
        old_s = s;
        s = ns;
        const long long nt = old_t - q * t;
        old_t = t;
        t = nt;
        if (rr != 0)
            T.steps.push_back({"r = " + N(rr) + "  (" + N(s) + "*a + " +
                                   N(t) + "*b)",
                               "r_i = s_i a + t_i b"});
    }
    T.ok = true;
    T.result = "gcd = " + N(r.g) + ",  " + N(A0) + "*(" + N(r.x) + ") + " +
               N(B0) + "*(" + N(r.y) + ") = " + N(r.g);
    T.resultTex = N(A0) + " \\cdot (" + N(r.x) + ") + " + N(B0) + " \\cdot (" +
                  N(r.y) + ") = " + N(r.g);
    return T;
}

Trace modInvSteps(long long a, long long m)
{
    Trace T;
    if (m <= 1)
    {
        T.error = "modulus must be > 1";
        return T;
    }
    const XG r = xgcd(a, m);
    if (r.g != 1)
    {
        T.error = "no inverse: gcd(" + N(a) + ", " + N(m) + ") = " + N(r.g) +
                  " != 1";
        return T;
    }
    long long x = r.x % m;
    if (x < 0)
        x += m;
    T.steps.push_back({"a x + m y = 1  =>  reduce x modulo m",
                       "a x + m y = 1 \\Rightarrow x \\bmod m"});
    T.ok = true;
    T.result = N(a) + "^-1 = " + N(x) + " (mod " + N(m) + ")";
    T.resultTex = N(a) + "^{-1} \\equiv " + N(x) + " \\pmod{" + N(m) + "}";
    return T;
}

Trace congSteps(long long a, long long b, long long m)
{
    Trace T;
    if (m <= 0)
    {
        T.error = "modulus must be positive";
        return T;
    }
    const long long g = gcdll(a, m);
    T.steps.push_back({"d = gcd(a, m): solutions exist iff d divides b",
                       "d = \\gcd(a, m) \\mid b \\text{ required}"});
    T.steps.push_back({"gcd(" + N(a) + ", " + N(m) + ") = " + N(g),
                       "\\gcd(" + N(a) + ", " + N(m) + ") = " + N(g)});
    if (b % g != 0)
    {
        T.error = N(g) + " does not divide " + N(b) + ": no solutions";
        return T;
    }
    const long long a1 = a / g, b1 = b / g, m1 = m / g;
    T.steps.push_back({"divide through by d: " + N(a1) + "x = " + N(b1) +
                           " (mod " + N(m1) + ")",
                       N(a1) + "x \\equiv " + N(b1) + " \\pmod{" + N(m1) + "}"});
    long long x0 = 0;
    if (m1 == 1)
    {
        T.steps.push_back({"modulus collapses to 1: x = 0 is the class",
                           "x \\equiv 0"});
    }
    else
    {
        const XG r = xgcd(a1, m1);
        if (mulOverflows(b1 % m1, r.x % m1))
        {
            T.error = "intermediate too large";
            return T;
        }
        x0 = (b1 % m1) * (r.x % m1) % m1;
        if (x0 < 0)
            x0 += m1;
        T.steps.push_back({"inverse of " + N(a1) + " mod " + N(m1) + " is " +
                               N((r.x % m1 + m1) % m1) + ", multiply by b'",
                           "x_0 \\equiv b' \\cdot a'^{-1} \\pmod{" + N(m1) + "}"});
    }
    T.ok = true;
    if (g == 1)
    {
        T.result = "x = " + N(x0) + " (mod " + N(m) + ")";
        T.resultTex = "x \\equiv " + N(x0) + " \\pmod{" + N(m) + "}";
    }
    else
    {
        std::string cls, clsTex;
        for (long long i = 0; i < g; ++i)
        {
            const long long xi = (x0 + i * m1) % m;
            cls += (i ? ", " : "") + N(xi);
            clsTex += std::string(i ? ",\\; " : "") + "x \\equiv " + N(xi) +
                      " \\pmod{" + N(m) + "}";
        }
        T.steps.push_back({"d solutions modulo m: add multiples of m/d",
                           "x \\mapsto x + k\\, m/d,\\; k = 0..d-1"});
        T.result = "x = " + cls + " (mod " + N(m) + ")";
        T.resultTex = clsTex;
    }
    return T;
}

Trace crtSteps(const std::vector<std::pair<long long, long long>> &congs)
{
    Trace T;
    if (congs.size() < 2)
    {
        T.error = "CRT needs at least 2 congruences";
        return T;
    }
    long long r = congs[0].first, m = congs[0].second;
    if (m <= 0)
    {
        T.error = "moduli must be positive";
        return T;
    }
    T.steps.push_back({"combine the congruences two at a time",
                       "\\text{merge congruences pairwise}"});
    for (size_t i = 1; i < congs.size(); ++i)
    {
        const long long a2 = congs[i].first, m2 = congs[i].second;
        if (m2 <= 0)
        {
            T.error = "moduli must be positive";
            T.ok = false;
            return T;
        }
        // x = r + m k  ==  a2 (mod m2)  ->  m k == a2 - r (mod m2)
        const long long d = gcdll(m, m2);
        const long long diff = a2 - r;
        if (diff % d != 0)
        {
            T.error = "incompatible: x = " + N(r) + " (mod " + N(m) +
                      ") vs (mod " + N(m2) + ")";
            return T;
        }
        const long long m1 = m / d, m2d = m2 / d, diff1 = diff / d;
        const XG g = xgcd(m1, m2d);
        if (mulOverflows(m, m2d) || mulOverflows(diff1 % m2d, g.x % m2d))
        {
            T.error = "solution too large";
            T.ok = false;
            return T;
        }
        const long long nm = m * m2d;      // guarded above
        if (nm > LLONG_MAX / 2)
        {
            T.error = "solution too large";
            T.ok = false;
            return T;
        }
        long long k = (diff1 % m2d) * (g.x % m2d) % m2d;
        if (k < 0)
            k += m2d;
        const long long mk = m * k;        // k < m2d -> m*k < nm
        const long long r0 = r;
        const long long m0 = m;
        long long nr = r + mk;             // < 2*nm <= LLONG_MAX
        if (nr >= nm)
            nr -= nm;
        r = nr;
        m = nm;
        T.steps.push_back({"merge x = " + N(r0) + " (mod " + N(m0) +
                               ") with x = " + N(a2) + " (mod " + N(m2) + ")",
                           "x \\equiv " + N(a2) + " \\pmod{" + N(m2) +
                               "} \\Rightarrow x \\equiv " + N(r) +
                               " \\pmod{" + N(m) + "}"});
    }
    T.ok = true;
    T.result = "x = " + N(r) + " (mod " + N(m) + ")";
    T.resultTex = "x \\equiv " + N(r) + " \\pmod{" + N(m) + "}";
    return T;
}

Trace factorSteps(long long n)
{
    Trace T;
    if (n < 2)
    {
        T.error = "need an integer >= 2";
        return T;
    }
    long long v = n;
    std::vector<std::pair<long long, int>> fs;
    T.steps.push_back({"trial division: try 2, then odd 3, 5, ... up to sqrt",
                       "\\text{trial division up to } \\sqrt{n}"});
    for (long long p = 2; p * p <= v; p += (p == 2 ? 1 : 2))
    {
        while (v % p == 0)
        {
            T.steps.push_back({N(v) + " = " + N(p) + " * " + N(v / p),
                               N(v) + " = " + N(p) + " \\cdot " + N(v / p)});
            fs.push_back({p, 1});
            v /= p;
        }
    }
    if (v > 1)
        fs.push_back({v, 1});
    std::string tex, plain;
    for (size_t i = 0; i < fs.size(); ++i)
    {
        // merge multiplicities
        if (i + 1 < fs.size() && fs[i + 1].first == fs[i].first)
        {
            fs[i + 1].second += fs[i].second;
            continue;
        }
        plain += (plain.empty() ? "" : " * ") + N(fs[i].first);
        if (fs[i].second > 1)
        {
            plain += "^" + N(fs[i].second);
            tex += N(fs[i].first) + "^{" + N(fs[i].second) + "}";
        }
        else
            tex += N(fs[i].first);
        if (i + 1 < fs.size())
            tex += " \\cdot ";
    }
    T.ok = true;
    T.result = N(n) + " = " + plain;
    T.resultTex = N(n) + " = " + tex;
    return T;
}

Trace factSteps(long long n)
{
    Trace T;
    if (n < 0 || n > 20)
    {
        T.error = "factorial supports 0..20 (fits in 64 bits)";
        return T;
    }
    long long f = 1;
    std::string chain, texchain;
    for (long long k = n; k >= 1; --k)
    {
        f *= k;
        chain += (k == n ? "" : " * ") + N(k);
        texchain += (k == n ? "" : " \\cdot ") + N(k);
    }
    if (n == 0)
    {
        chain = "1";
        texchain = "1";
    }
    T.ok = true;
    T.result = N(n) + "! = " + chain + " = " + N(f);
    T.resultTex = N(n) + "! = " + texchain + " = " + N(f);
    return T;
}

Trace chooseSteps(long long n, long long k)
{
    Trace T;
    if (n < 0 || k < 0 || k > n)
    {
        T.error = "need 0 <= k <= n";
        return T;
    }
    if (k > n - k)
    {
        T.steps.push_back({"symmetry: C(n, k) = C(n, n-k): use C(" + N(n) + ", " +
                               N(n - k) + ")",
                           "\\binom{n}{k} = \\binom{n}{n-k}"});
        k = n - k;
    }
    if (n > 60)
    {
        T.error = "n too large (result overflows)";
        return T;
    }
    long long r = 1;
    std::string num, den, numTex, denTex;
    for (long long i = 0; i < k; ++i)
    {
        // partial binomials are <= the final value, and n <= 60 keeps
        // r * (n - i) inside 64 bits; the division is exact every step.
        r = r * (n - i) / (i + 1);
        num += (i ? " * " : "") + N(n - i);
        den += (i ? " * " : "") + N(i + 1);
        numTex += (i ? " \\cdot " : "") + N(n - i);
        denTex += (i ? " \\cdot " : "") + N(i + 1);
    }
    T.steps.push_back({"multiplicative formula, dividing at each step to "
                       "keep integers",
                       "\\binom{n}{k} = \\dfrac{n(n-1)\\cdots(n-k+1)}{k!}"});
    T.ok = true;
    T.result = "C(" + N(n) + ", " + N(k) + ") = " + num + " / " + den +
               " = " + N(r);
    T.resultTex = "\\binom{" + N(n) + "}{" + N(k) + "} = \\dfrac{" + numTex +
                  "}{" + denTex + "} = " + N(r);
    return T;
}

Trace permSteps(long long n)
{
    Trace T = factSteps(n);
    if (!T.ok)
        return T;
    T.result = "P_" + N(n) + " = " + T.result;
    T.resultTex = "P_{" + N(n) + "} = " + T.resultTex;
    return T;
}

Trace arrangementsSteps(long long n, long long k)
{
    Trace T;
    if (n < 0 || k < 0 || k > n)
    {
        T.error = "need 0 <= k <= n";
        return T;
    }
    if (n > 20)
    {
        T.error = "n too large";
        return T;
    }
    long long r = 1;
    std::string chain, tex;
    for (long long i = 0; i < k; ++i)
    {
        r *= (n - i);
        chain += (i ? " * " : "") + N(n - i);
        tex += (i ? " \\cdot " : "") + N(n - i);
    }
    T.ok = true;
    T.result = "D_(" + N(n) + "," + N(k) + ") = " + chain + " = " + N(r);
    T.resultTex = "D_{n,k} = " + tex + " = " + N(r);
    return T;
}

Trace chooseRepSteps(long long n, long long k)
{
    Trace T;
    if (n < 1 || k < 0)
    {
        T.error = "need n >= 1, k >= 0";
        return T;
    }
    T.steps.push_back({"stars and bars: C'(n, k) = C(n + k - 1, k)",
                       "C'_{n,k} = \\binom{n+k-1}{k}"});
    Trace inner = chooseSteps(n + k - 1, k);
    T.steps.insert(T.steps.end(), inner.steps.begin(), inner.steps.end());
    T.ok = inner.ok;
    T.error = inner.error;
    T.result = "C'_(" + N(n) + "," + N(k) + ") = " + inner.result;
    T.resultTex = "C'_{n,k} = " + inner.resultTex;
    return T;
}

Trace pascalSteps(long long n)
{
    Trace T;
    if (n < 0 || n > 30)
    {
        T.error = "Pascal rows support 0..30";
        return T;
    }
    std::vector<long long> row = {1};
    T.steps.push_back({"each entry is the sum of the two above",
                       "\\binom{n}{k} = \\binom{n-1}{k-1} + \\binom{n-1}{k}"});
    for (long long i = 0; i <= n; ++i)
    {
        std::string s, stex;
        for (size_t k = 0; k < row.size(); ++k)
        {
            s += (k ? " " : "") + N(row[k]);
            stex += (k ? " \\; " : "") + N(row[k]);
        }
        T.steps.push_back({"row " + N(i) + ": " + s, stex});
        std::vector<long long> next = {1};
        for (size_t k = 0; k + 1 < row.size(); ++k)
            next.push_back(row[k] + row[k + 1]);
        next.push_back(1);
        row = next;
    }
    T.ok = true;
    T.result = "Pascal triangle built up to row " + N(n);
    T.resultTex = "\\text{Pascal triangle up to row " + N(n) + "}";
    return T;
}

Trace binomialSteps(long long n)
{
    Trace T;
    if (n < 0 || n > 15)
    {
        T.error = "binomial expansion supports 0..15";
        return T;
    }
    T.steps.push_back({"Newton's binomial: coefficients from row " + N(n) +
                           " of Pascal's triangle",
                       "(x+y)^n = \\sum_{k=0}^{n} \\binom{n}{k} x^{n-k} y^k"});
    std::string sum, sumTex;
    for (long long k = 0; k <= n; ++k)
    {
        const Trace c = chooseSteps(n, k);
        // extract the numeric value from the result tail
        std::string coef = c.result.substr(c.result.rfind("= ") + 2);
        T.steps.push_back({"C(" + N(n) + ", " + N(k) + ") = " + coef,
                           "\\binom{" + N(n) + "}{" + N(k) + "} = " + coef});
        const bool cOne = coef == "1" && n > 0;
        std::string term, termTex;
        if (!cOne)
        {
            term = coef;
            termTex = coef;
        }
        const long long ex = n - k;
        term += ex == 0 ? "" : (ex == 1 ? "x" : "x^" + N(ex));
        termTex += ex == 0 ? "" : (ex == 1 ? "x" : "x^{" + N(ex) + "}");
        term += k == 0 ? "" : (k == 1 ? "y" : "y^" + N(k));
        termTex += k == 0 ? "" : (k == 1 ? "y" : "y^{" + N(k) + "}");
        if (term.empty())
            term = "1";
        if (termTex.empty())
            termTex = "1";
        sum += (k ? " + " : "") + term;
        sumTex += (k ? " + " : "") + termTex;
    }
    T.ok = true;
    T.result = "(x + y)^" + N(n) + " = " + sum;
    T.resultTex = "(x + y)^{" + N(n) + "} = " + sumTex;
    return T;
}

} // namespace numth
