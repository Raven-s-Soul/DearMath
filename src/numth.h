// Number theory & combinatorics: the classical hand methods (Euclid, Bezout,
// modular inverse, linear congruences, CRT, prime factorization, counting).
// Every entry point returns the same Step trace used by :solvesteps so the
// GUI/CLI can print one line per hand step, plain + LaTeX.
#pragma once

#include <string>
#include <vector>

namespace numth
{
struct Step
{
    std::string text;
    std::string latex;
};

struct Trace
{
    bool ok = false;
    std::string error;
    std::vector<Step> steps;
    std::string result;     // plain result line
    std::string resultTex;  // same, LaTeX
};

Trace gcdSteps(long long a, long long b);
Trace lcmSteps(long long a, long long b);
Trace bezoutSteps(long long a, long long b);            // a x + b y = g
Trace modInvSteps(long long a, long long m);            // a^-1 mod m
Trace congSteps(long long a, long long b, long long m); // a x = b (mod m)
Trace crtSteps(const std::vector<std::pair<long long, long long>> &congs);
Trace factorSteps(long long n);
Trace factSteps(long long n);
Trace chooseSteps(long long n, long long k);
Trace permSteps(long long n);
Trace arrangementsSteps(long long n, long long k);  // D_{n,k}
Trace chooseRepSteps(long long n, long long k);     // C'_{n,k}
Trace pascalSteps(long long n);                     // rows 0..n
Trace binomialSteps(long long n);                   // (x+y)^n

// Split a string on whitespace into integers; empty/error -> ok=false.
bool parseInts(const std::string &line, std::vector<long long> &out,
               std::string &error);
} // namespace numth
