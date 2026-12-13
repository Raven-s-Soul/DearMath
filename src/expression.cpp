#include "expression.h"

#include <cmath>
#include <cctype>
#include <algorithm>
#include <set>
#include <limits>
#include <cstdio>
#include <cstring>
#include <map>
#include <functional>

namespace math
{

//*
//* AST
//*

struct Node
{
    enum Kind
    {
        Num,
        Var,
        VarY,
        VarV,
        Add,
        Sub,
        Mul,
        Div,
        Mod,
        Pow,
        Neg,
        Call
    };

    Kind kind = Num;
    double num = 0.0;
    double imag = 0.0; // imaginary part (Num only: baked 'i' / complex vars)
    std::string name; // function name for Call
    std::unique_ptr<Node> lhs, rhs;
    std::vector<std::unique_ptr<Node>> args; // Call arguments
};

//*
//* Function table
//*

namespace
{

using UnaryFn = double (*)(double);

static double factValue(double v)
{
    if (std::isnan(v) || v < 0.0 || std::floor(v) != v)
        return std::nan("");
    if (v > 170.0)
        return INFINITY; // overflow, not invalid input
    double r = 1.0;
    for (int k = 2; k <= static_cast<int>(v); ++k)
        r *= static_cast<double>(k);
    return r;
}

const std::map<std::string, UnaryFn> &unaryFunctions()
{
    // Unary '+' forces each capture-less lambda to a function pointer so the
    // map value type matches exactly (brace-init would otherwise not convert).
    static const std::map<std::string, UnaryFn> table = [] {
        std::map<std::string, UnaryFn> m;
        m.insert({"sin", +[](double v) { return std::sin(v); }});
        m.insert({"cos", +[](double v) { return std::cos(v); }});
        m.insert({"tan", +[](double v) { return std::tan(v); }});
        m.insert({"asin", +[](double v) { return std::asin(v); }});
        m.insert({"acos", +[](double v) { return std::acos(v); }});
        m.insert({"atan", +[](double v) { return std::atan(v); }});
        m.insert({"sinh", +[](double v) { return std::sinh(v); }});
        m.insert({"cosh", +[](double v) { return std::cosh(v); }});
        m.insert({"tanh", +[](double v) { return std::tanh(v); }});
        m.insert({"asinh", +[](double v) { return std::asinh(v); }});
        m.insert({"acosh", +[](double v) { return std::acosh(v); }});
        m.insert({"atanh", +[](double v) { return std::atanh(v); }});
        m.insert({"exp", +[](double v) { return std::exp(v); }});
        m.insert({"ln", +[](double v) { return std::log(v); }});
        m.insert({"log", +[](double v) { return std::log10(v); }});
        m.insert({"log10", +[](double v) { return std::log10(v); }});
        m.insert({"log2", +[](double v) { return std::log2(v); }});
        m.insert({"sqrt", +[](double v) { return std::sqrt(v); }});
        m.insert({"cbrt", +[](double v) { return std::cbrt(v); }});
        m.insert({"sqr", +[](double v) { return v * v; }});
        m.insert({"abs", +[](double v) { return std::fabs(v); }});
        m.insert({"floor", +[](double v) { return std::floor(v); }});
        m.insert({"ceil", +[](double v) { return std::ceil(v); }});
        m.insert({"round", +[](double v) { return std::round(v); }});
        m.insert({"sign", +[](double v) -> double { return (v > 0) - (v < 0); }});
        m.insert({"re", +[](double v) { return v; }});
        m.insert({"conj", +[](double v) { return v; }});
        m.insert({"im", +[](double) { return 0.0; }});
        m.insert({"arg", +[](double v) { return v >= 0.0 ? 0.0 : 3.14159265358979323846; }});
        m.insert({"sec", +[](double v) { return 1.0 / std::cos(v); }});
        m.insert({"fact", +[](double v) { return factValue(v); }});
        m.insert({"factorial", +[](double v) { return factValue(v); }});
        m.insert({"csc", +[](double v) { return 1.0 / std::sin(v); }});
        m.insert({"cot", +[](double v) { return 1.0 / std::tan(v); }});
        return m;
    }();
    return table;
}

bool isVariadic(const std::string &name)
{
    return name == "min" || name == "max" || name == "pow" || name == "atan2";
}


double applyVariadic(const std::string &name, const std::vector<double> &a)
{
    if (name == "pow")
        return std::pow(a[0], a[1]);
    if (name == "atan2")
        return std::atan2(a[0], a[1]);
    double acc = a[0];
    for (size_t i = 1; i < a.size(); ++i)
    {
        if (name == "min")
            acc = std::fmin(acc, a[i]);
        else
            acc = std::fmax(acc, a[i]);
    }
    return acc;
}

const std::map<std::string, double> &constants()
{
    static const std::map<std::string, double> table = {
        {"pi", 3.14159265358979323846},
        {"e", 2.71828182845904523536},
        {"tau", 6.28318530717958647692},
        {"phi", 1.61803398874989484820},
    };
    return table;
}
// "did you mean?" hint for typos: case slips (Sin -> sin) and 1-edit slips
// (sqr -> sqrt). Empty string = no convincing suggestion.
std::string suggestName(const std::string &bad)
{
    std::vector<std::string> pool;
    for (const auto &kv : unaryFunctions())
        pool.push_back(kv.first);
    for (const auto &kv : constants())
        pool.push_back(kv.first);
    for (const char *v : {"min", "max", "pow", "atan2"})
        pool.emplace_back(v);

    std::string low = bad;
    for (auto &c : low)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const auto &n : pool)
        if (n == low)
            return n;

    auto dist = [](const std::string &a, const std::string &b) {
        std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
        for (size_t j = 0; j <= b.size(); ++j)
            prev[j] = (int)j;
        for (size_t i = 1; i <= a.size(); ++i)
        {
            cur[0] = (int)i;
            for (size_t j = 1; j <= b.size(); ++j)
            {
                int sub = prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
                cur[j] = std::min({sub, prev[j] + 1, cur[j - 1] + 1});
            }
            prev = cur;
        }
        return prev[b.size()];
    };
    std::string best;
    int bestD = 2; // only <=1 edits qualifies
    for (const auto &n : pool)
    {
        int dd = dist(low, n);
        if (dd < bestD)
        {
            bestD = dd;
            best = n;
        }
    }
    return best;
}

//*
//* Tokenizer
//*

enum class TokType
{
    Number,
    Ident,
    Op,
    LParen,
    RParen,
    Comma,
    End,
    Invalid
};

struct Token
{
    TokType type = TokType::End;
    std::string text;
    double number = 0.0;
    size_t pos = 0;
};

bool isIdentStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isIdentChar(char c) { return isIdentStart(c) || (c >= '0' && c <= '9'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::vector<Token> tokenize(const std::string &src, std::string &error)
{
    std::vector<Token> out;
    size_t i = 0;
    while (i < src.size())
    {
        char c = src[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
            ++i;
            continue;
        }

        if (isDigit(c) || (c == '.' && i + 1 < src.size() && isDigit(src[i + 1])))
        {
            size_t start = i;
            while (i < src.size() && (isDigit(src[i]) || src[i] == '.'))
                ++i;
            // Scientific notation: consume e/E only if it clearly starts an exponent.
            if (i < src.size() && (src[i] == 'e' || src[i] == 'E'))
            {
                size_t save = i;
                ++i;
                if (i < src.size() && (src[i] == '+' || src[i] == '-'))
                    ++i;
                if (i < src.size() && isDigit(src[i]))
                {
                    while (i < src.size() && isDigit(src[i]))
                        ++i;
                }
                else
                    i = save; // not an exponent: 'e' is the constant, implicit multiplication applies
            }
            Token t;
            t.type = TokType::Number;
            t.text = src.substr(start, i - start);
            t.number = std::strtod(t.text.c_str(), nullptr);
            t.pos = start;
            if (t.text.find('.') != std::string::npos &&
                t.text.find('.', t.text.find('.') + 1) != std::string::npos)
            {
                error = "Invalid number '" + t.text + "' at position " + std::to_string(start);
                return {};
            }
            out.push_back(std::move(t));
            continue;
        }

        if (isIdentStart(c))
        {
            size_t start = i;
            while (i < src.size() && isIdentChar(src[i]))
                ++i;
            Token t;
            t.type = TokType::Ident;
            t.text = src.substr(start, i - start);
            t.pos = start;
            out.push_back(std::move(t));
            continue;
        }

        Token t;
        t.pos = i;
        if (c == '(')
            t.type = TokType::LParen;
        else if (c == ')')
            t.type = TokType::RParen;
        else if (c == ',')
            t.type = TokType::Comma;
        else if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '^')
            t.type = TokType::Op;
        else
            t.type = TokType::Invalid;

        if (t.type == TokType::Invalid)
        {
            error = std::string("Unexpected character '") + c + "' at position " + std::to_string(i);
            return {};
        }
        t.text = std::string(1, c);
        out.push_back(std::move(t));
        ++i;
    }
    Token end;
    end.type = TokType::End;
    end.pos = src.size();
    out.push_back(std::move(end));
    return out;
}

//*
//* Recursive-descent parser
//*

class Parser
{
public:
    Parser(const std::vector<Token> &tokens, bool allowX,
           const std::map<std::string, double> *vars = nullptr, bool allowV = false,
           const std::map<std::string, std::complex<double>> *cvars = nullptr,
           bool symbolic = false)
        : tokens_(tokens), allowX_(allowX), vars_(vars), allowV_(allowV), cvars_(cvars),
          symbolic_(symbolic) {}

    std::unique_ptr<Node> parse(std::string &error)
    {
        auto node = parseExpression(error);
        if (!node)
            return nullptr;
        if (peek().type != TokType::End)
        {
            error = "Unexpected '" + peek().text + "' at position " + std::to_string(peek().pos);
            return nullptr;
        }
        return node;
    }

private:
    const std::vector<Token> &tokens_;
    size_t idx_ = 0;
    bool allowX_;
    bool allowV_ = false;
    const std::map<std::string, double> *vars_;
    const std::map<std::string, std::complex<double>> *cvars_ = nullptr;
    // Typesetting mode: unknown identifiers stay as named Var nodes instead
    // of erroring (used by compileSymbolic for LaTeX output only).
    bool symbolic_ = false;

    const Token &peek(size_t ahead = 0) const
    {
        size_t i = idx_ + ahead;
        return i < tokens_.size() ? tokens_[i] : tokens_.back();
    }
    const Token &advance() { return tokens_[idx_++]; }

    std::unique_ptr<Node> make(Node::Kind k)
    {
        auto n = std::make_unique<Node>();
        n->kind = k;
        return n;
    }

    // Bake a stored user variable (complex-aware) as a Num node; null if unset.
    std::unique_ptr<Node> bakeUserVar(const std::string &name)
    {
        if (cvars_)
        {
            auto cit = cvars_->find(name);
            if (cit != cvars_->end())
            {
                auto n = make(Node::Num);
                n->num = cit->second.real();
                n->imag = cit->second.imag();
                return n;
            }
        }
        if (vars_)
        {
            auto vit = vars_->find(name);
            if (vit != vars_->end())
            {
                auto n = make(Node::Num);
                n->num = vit->second;
                return n;
            }
        }
        return nullptr;
    }

    std::unique_ptr<Node> parseExpression(std::string &error)
    {
        auto lhs = parseTerm(error);
        if (!lhs)
            return nullptr;
        while (peek().type == TokType::Op && (peek().text == "+" || peek().text == "-"))
        {
            std::string op = advance().text;
            auto rhs = parseTerm(error);
            if (!rhs)
                return nullptr;
            auto n = make(op == "+" ? Node::Add : Node::Sub);
            n->lhs = std::move(lhs);
            n->rhs = std::move(rhs);
            lhs = std::move(n);
        }
        return lhs;
    }

    bool startsOperand(const Token &t) const
    {
        return t.type == TokType::Number || t.type == TokType::Ident || t.type == TokType::LParen;
    }

    std::unique_ptr<Node> parseTerm(std::string &error)
    {
        auto lhs = parseUnary(error);
        if (!lhs)
            return nullptr;
        for (;;)
        {
            const Token &t = peek();
            std::string op;
            if (t.type == TokType::Op && (t.text == "*" || t.text == "/" || t.text == "%"))
                op = advance().text;
            else if (startsOperand(t)) // implicit multiplication: 2pi, 2(3), (1+1)(1-1), 2x
                op = "*";
            else
                break;

            auto rhs = parseUnary(error);
            if (!rhs)
                return nullptr;
            Node::Kind k = Node::Mul;
            if (op == "/")
                k = Node::Div;
            else if (op == "%")
                k = Node::Mod;
            auto n = make(k);
            n->lhs = std::move(lhs);
            n->rhs = std::move(rhs);
            lhs = std::move(n);
        }
        return lhs;
    }

    std::unique_ptr<Node> parseUnary(std::string &error)
    {
        if (peek().type == TokType::Op && (peek().text == "-" || peek().text == "+"))
        {
            std::string op = advance().text;
            auto inner = parseUnary(error);
            if (!inner)
                return nullptr;
            if (op == "-")
            {
                auto n = make(Node::Neg);
                n->lhs = std::move(inner);
                return n;
            }
            return inner;
        }
        return parsePower(error);
    }

    std::unique_ptr<Node> parsePower(std::string &error)
    {
        auto base = parsePrimary(error);
        if (!base)
            return nullptr;
        if (peek().type == TokType::Op && peek().text == "^")
        {
            advance();
            auto exponent = parseUnary(error); // right-associative, allows -2^-3
            if (!exponent)
                return nullptr;
            auto n = make(Node::Pow);
            n->lhs = std::move(base);
            n->rhs = std::move(exponent);
            return n;
        }
        return base;
    }

    std::unique_ptr<Node> parsePrimary(std::string &error)
    {
        const Token &t = peek();

        if (t.type == TokType::Number)
        {
            advance();
            auto n = make(Node::Num);
            n->num = t.number;
            return n;
        }

        if (t.type == TokType::LParen)
        {
            advance();
            auto inner = parseExpression(error);
            if (!inner)
                return nullptr;
            if (peek().type != TokType::RParen)
            {
                error = "Missing ')' — expected closing parenthesis at position " + std::to_string(peek().pos);
                return nullptr;
            }
            advance();
            return inner;
        }

        if (t.type == TokType::Ident)
        {
            advance();
            // Function call — only names that actually are functions bind
            // greedily to the following '(', so 'x(x+1)' and 'pi(2)' stay
            // implicit multiplications.
            const bool knownFunction = unaryFunctions().count(t.text) || isVariadic(t.text);
            if (knownFunction && peek().type == TokType::LParen)
            {
                advance();
                auto n = make(Node::Call);
                n->name = t.text;
                if (peek().type != TokType::RParen)
                {
                    for (;;)
                    {
                        auto arg = parseExpression(error);
                        if (!arg)
                            return nullptr;
                        n->args.push_back(std::move(arg));
                        if (peek().type == TokType::Comma)
                        {
                            advance();
                            continue;
                        }
                        break;
                    }
                }
                if (peek().type != TokType::RParen)
                {
                    error = "Missing ')' in call to '" + t.text + "' at position " + std::to_string(peek().pos);
                    return nullptr;
                }
                advance();

                const auto &unary = unaryFunctions();
                if (unary.count(n->name))
                {
                    if (n->args.size() != 1)
                    {
                        error = "'" + n->name + "' takes exactly 1 argument, got " + std::to_string(n->args.size());
                        return nullptr;
                    }
                }
                else if (isVariadic(n->name))
                {
                    size_t need = (n->name == "min" || n->name == "max") ? 1 : 2;
                    if (n->args.size() < need)
                    {
                        error = "'" + n->name + "' takes at least " + std::to_string(need) + " arguments";
                        return nullptr;
                    }
                }
                else
                {
                    std::string sug = suggestName(n->name);
                    error = "Unknown function '" + n->name + "' at position " + std::to_string(t.pos) +
                            (sug.empty() ? "" : " (did you mean '" + sug + "'?)");
                    return nullptr;
                }
                return n;
            }

            // Plot/analysis free variables. A stored value SHADOWS the free
            // binding outside plots: x = 5 then x+1 is 6, while plot/analysis
            // expressions (allowX_) keep x/y as the free variable so
            // ':plot sin(x)' stays an axis curve even if x is assigned.
            if (t.text == "x")
            {
                if (allowX_)
                {
                    auto n = make(Node::Var);
                    return n;
                }
                if (auto baked = bakeUserVar(t.text))
                    return baked;
                error = "Variable 'x' is only allowed in plot expressions (use :plot <expression>) "
                        "or assign a value first (x = 5)";
                return nullptr;
            }
            if (t.text == "y")
            {
                if (allowX_)
                {
                    auto n = make(Node::VarY);
                    return n;
                }
                if (auto baked = bakeUserVar(t.text))
                    return baked;
                error = "Variable 'y' is only allowed in analysis expressions (:solve, :ode, ...) "
                        "or assign a value first (y = 5)";
                return nullptr;
            }
            if (t.text == "v" && allowV_)
            {
                auto n = make(Node::VarV);
                return n;
            }

            // Imaginary unit: bound in console-mode expressions only
            // (plots stay strictly real, 'i' remains unknown there).
            if (t.text == "i" && !allowX_)
            {
                auto n = make(Node::Num);
                n->imag = 1.0;
                return n;
            }

            // User variables FIRST: a stored value shadows a constant of the
            // same name (MATLAB-style `pi = 3`), and `:forget pi` restores the
            // constant because the shadow lives only in the variable store.
            // ('i' is exempt: it is bound at token level, see above.)
            if (auto baked = bakeUserVar(t.text))
                return baked;

            // Constant
            auto it = constants().find(t.text);
            if (it != constants().end())
            {
                auto n = make(Node::Num);
                n->num = it->second;
                return n;
            }

            if (symbolic_)
            {
                auto n = make(Node::Var);
                n->name = t.text;
                return n;
            }
            std::string sug = suggestName(t.text);
            error = "Unknown identifier '" + t.text + "' at position " + std::to_string(t.pos) +
                    (sug.empty() ? "" : " (did you mean '" + sug + "'?)");
            return nullptr;
        }

        if (t.type == TokType::End)
        {
            error = "Unexpected end of expression";
            return nullptr;
        }

        error = "Unexpected '" + t.text + "' at position " + std::to_string(t.pos);
        return nullptr;
    }
};

//*
//* Evaluator
//*

double evalNode(const Node &n, double x, double y, double v, bool &ok)
{
    if (!ok)
        return std::numeric_limits<double>::quiet_NaN();

    switch (n.kind)
    {
    case Node::Num:
        if (n.imag != 0.0)
        {
            ok = false; // complex value in a real-domain evaluation
            return std::numeric_limits<double>::quiet_NaN();
        }
        return n.num;
    case Node::Var:
        return x;
    case Node::VarY:
        return y;
    case Node::VarV:
        return v;
    case Node::Add:
        return evalNode(*n.lhs, x, y, v, ok) + evalNode(*n.rhs, x, y, v, ok);
    case Node::Sub:
        return evalNode(*n.lhs, x, y, v, ok) - evalNode(*n.rhs, x, y, v, ok);
    case Node::Mul:
        return evalNode(*n.lhs, x, y, v, ok) * evalNode(*n.rhs, x, y, v, ok);
    case Node::Div:
        return evalNode(*n.lhs, x, y, v, ok) / evalNode(*n.rhs, x, y, v, ok);
    case Node::Mod:
        return std::fmod(evalNode(*n.lhs, x, y, v, ok), evalNode(*n.rhs, x, y, v, ok));
    case Node::Pow:
        return std::pow(evalNode(*n.lhs, x, y, v, ok), evalNode(*n.rhs, x, y, v, ok));
    case Node::Neg:
        return -evalNode(*n.lhs, x, y, v, ok);
    case Node::Call:
    {
        const auto &unary = unaryFunctions();
        auto it = unary.find(n.name);
        if (it != unary.end())
            return it->second(evalNode(*n.args[0], x, y, v, ok));

        std::vector<double> a;
        a.reserve(n.args.size());
        for (const auto &argp : n.args)
            a.push_back(evalNode(*argp, x, y, v, ok));
        return applyVariadic(n.name, a);
    }
    }
    ok = false;
    return std::numeric_limits<double>::quiet_NaN();
}

//*
//* Symbolic differentiation (d/dx) with constant folding + basic identities
//*

bool containsX(const Node *n)
{
    if (!n)
        return false;
    switch (n->kind)
    {
    case Node::Var:
        return true;
    case Node::Num:
    case Node::VarY:
    case Node::VarV:
        return false;
    case Node::Neg:
        return containsX(n->lhs.get());
    case Node::Add:
    case Node::Sub:
    case Node::Mul:
    case Node::Div:
    case Node::Mod:
    case Node::Pow:
        return containsX(n->lhs.get()) || containsX(n->rhs.get());
    case Node::Call:
        for (const auto &a : n->args)
            if (containsX(a.get()))
                return true;
        return false;
    }
    return false;
}

std::unique_ptr<Node> cloneNode(const Node *n)
{
    auto c = std::make_unique<Node>();
    c->kind = n->kind;
    c->num = n->num;
    c->name = n->name;
    if (n->lhs)
        c->lhs = cloneNode(n->lhs.get());
    if (n->rhs)
        c->rhs = cloneNode(n->rhs.get());
    for (const auto &a : n->args)
        c->args.push_back(cloneNode(a.get()));
    return c;
}

bool isNumOf(const Node *n, double v)
{
    return n && n->kind == Node::Num && n->num == v;
}

// Build a node, folding constants and applying identity rules so the
// differentiated tree stays readable.
std::unique_ptr<Node> mkNum(double v)
{
    auto n = std::make_unique<Node>();
    n->kind = Node::Num;
    n->num = v;
    return n;
}

std::unique_ptr<Node> mkCall(const std::string &name, std::unique_ptr<Node> arg)
{
    auto n = std::make_unique<Node>();
    n->kind = Node::Call;
    n->name = name;
    n->args.push_back(std::move(arg));
    return n;
}

std::unique_ptr<Node> mkNeg(std::unique_ptr<Node> a)
{
    if (a->kind == Node::Num)
        return mkNum(-a->num);
    if (a->kind == Node::Neg)
        return std::move(a->lhs); // double negation cancels: -( -b ) = b
    auto n = std::make_unique<Node>();
    n->kind = Node::Neg;
    n->lhs = std::move(a);
    return n;
}

std::unique_ptr<Node> mkBin(Node::Kind k, std::unique_ptr<Node> a, std::unique_ptr<Node> b)
{
    const double av = a->kind == Node::Num ? a->num : 0.0;
    const double bv = b->kind == Node::Num ? b->num : 0.0;
    const bool an = a->kind == Node::Num;
    const bool bn = b->kind == Node::Num;

    switch (k)
    {
    case Node::Add:
        if (an && bn)
            return mkNum(av + bv);
        if (isNumOf(a.get(), 0.0))
            return b;
        if (isNumOf(b.get(), 0.0))
            return a;
        break;
    case Node::Sub:
        if (an && bn)
            return mkNum(av - bv);
        if (isNumOf(b.get(), 0.0))
            return a;
        if (isNumOf(a.get(), 0.0))
            return mkNeg(std::move(b));
        break;
    case Node::Mul:
        if (an && bn)
            return mkNum(av * bv);
        if (isNumOf(a.get(), 0.0) || isNumOf(b.get(), 0.0))
            return mkNum(0.0);
        if (isNumOf(a.get(), 1.0))
            return b;
        if (isNumOf(b.get(), 1.0))
            return a;
        if (isNumOf(a.get(), -1.0))
            return mkNeg(std::move(b));
        break;
    case Node::Div:
        if (an && bn)
            return mkNum(av / bv); // runtime division, inf/NaN ok
        if (isNumOf(a.get(), 0.0))
            return mkNum(0.0);
        if (isNumOf(b.get(), 1.0))
            return a;
        break;
    case Node::Pow:
        if (an && bn)
            return mkNum(std::pow(av, bv)); // runtime pow
        if (isNumOf(b.get(), 1.0))
            return a;
        if (isNumOf(b.get(), 0.0))
            return mkNum(1.0);
        break;
    case Node::Mod:
        if (an && bn)
            return mkNum(std::fmod(av, bv));
        break;
    default:
        break;
    }

    auto n = std::make_unique<Node>();
    n->kind = k;
    n->lhs = std::move(a);
    n->rhs = std::move(b);
    return n;
}

std::unique_ptr<Node> mulOf(std::unique_ptr<Node> a, std::unique_ptr<Node> b)
{
    return mkBin(Node::Mul, std::move(a), std::move(b));
}

// d(arg)/dx rules for one-argument calls; nullptr + message when unknown.
std::unique_ptr<Node> diffCall(const Node *n, std::unique_ptr<Node> du,
                               std::string &err)
{
    const Node *u = n->args[0].get();
    auto uC = cloneNode(u);

    auto overU = [&](std::unique_ptr<Node> num) {
        return mkBin(Node::Div, std::move(num), std::move(uC));
    };

    if (n->name == "sin")
        return mulOf(mkCall("cos", std::move(uC)), std::move(du));
    if (n->name == "cos")
        return mulOf(mkNeg(mkCall("sin", std::move(uC))), std::move(du));
    if (n->name == "tan")
        return mkBin(Node::Div, std::move(du),
                     mulOf(mkCall("cos", cloneNode(u)), mkCall("cos", cloneNode(u))));
    if (n->name == "cot")
        return mkNeg(mkBin(Node::Div, std::move(du),
                           mulOf(mkCall("sin", cloneNode(u)), mkCall("sin", cloneNode(u)))));
    if (n->name == "sec")
        return mulOf(mulOf(mkCall("sec", cloneNode(u)), mkCall("tan", std::move(uC))),
                     std::move(du));
    if (n->name == "csc")
        return mkNeg(mulOf(mulOf(mkCall("csc", cloneNode(u)), mkCall("cot", std::move(uC))),
                           std::move(du)));
    if (n->name == "atan")
        return mkBin(Node::Div, std::move(du),
                     mkBin(Node::Add, mkNum(1.0), mulOf(cloneNode(u), cloneNode(u))));
    if (n->name == "sinh")
        return mulOf(mkCall("cosh", std::move(uC)), std::move(du));
    if (n->name == "cosh")
        return mulOf(mkCall("sinh", std::move(uC)), std::move(du));
    if (n->name == "tanh")
        return mkBin(Node::Div, std::move(du),
                     mulOf(mkCall("cosh", cloneNode(u)), mkCall("cosh", cloneNode(u))));
    if (n->name == "exp")
        return mulOf(mkCall("exp", std::move(uC)), std::move(du));
    if (n->name == "ln")
        return overU(std::move(du));
    if (n->name == "sqrt")
        return mkBin(Node::Div, std::move(du),
                     mulOf(mkNum(2.0), mkCall("sqrt", std::move(uC))));
    if (n->name == "cbrt")
        return mkBin(Node::Div, std::move(du),
                     mulOf(mkNum(3.0),
                           mulOf(mkCall("cbrt", cloneNode(u)), mkCall("cbrt", cloneNode(u)))));

    // Denominator-sqrt cases handled with fresh copies below.
    if (n->name == "acos")
        return mkNeg(mkBin(Node::Div, std::move(du),
                           mkCall("sqrt", mkBin(Node::Sub, mkNum(1.0),
                                                mulOf(cloneNode(u), cloneNode(u))))));
    if (n->name == "acosh")
        return mkBin(Node::Div, std::move(du),
                     mkCall("sqrt", mkBin(Node::Sub, mulOf(cloneNode(u), cloneNode(u)), mkNum(1.0))));
    if (n->name == "asinh")
        return mkBin(Node::Div, std::move(du),
                     mkCall("sqrt", mkBin(Node::Add, mulOf(cloneNode(u), cloneNode(u)), mkNum(1.0))));
    if (n->name == "atanh")
        return mkBin(Node::Div, std::move(du),
                     mkBin(Node::Sub, mkNum(1.0), mulOf(cloneNode(u), cloneNode(u))));
    if (n->name == "log10" || n->name == "log")
        return mkBin(Node::Div, std::move(du),
                     mulOf(std::move(uC), mkNum(2.302585092994046)));
    if (n->name == "log2")
        return mkBin(Node::Div, std::move(du),
                     mulOf(std::move(uC), mkNum(0.6931471805599453)));

    err = "cannot differentiate '" + n->name + "' symbolically yet";
    return nullptr;
}

// Forward decls used by the diff tracer.
std::string latexNode(const Node &n);
std::unique_ptr<Node> diffNodeRaw(const Node *n, std::string &err);

// Optional trace sink used by Expression::differentiateSteps: while non-null,
// every diffNode call records {rule label, from-latex, to-latex}. Single-
// threaded use only (GUI console / CLI). Children are recorded first
// (post-order), i.e. leaf rules apply before composite ones.
std::vector<DiffStep> *g_diffTrace = nullptr;
int g_diffDepth = 0; // nesting level inside diffNode recursion

std::string diffRuleLabel(const Node &n)
{
    switch (n.kind)
    {
    case Node::Num:    return "constant";
    case Node::Var:    return "d/dx x = 1";
    case Node::VarY:
    case Node::VarV:   return "constant (not x)";
    case Node::Add:    return "sum rule";
    case Node::Sub:    return "difference rule";
    case Node::Mul:    return "product rule";
    case Node::Div:    return "quotient rule";
    case Node::Neg:    return "constant multiple";
    case Node::Pow:
        return containsX(n.lhs.get()) ? "power rule" : "chain rule";
    case Node::Call:   return n.name + " rule (chain)";
    default:           return "rule";
    }
}

std::unique_ptr<Node> diffNode(const Node *n, std::string &err)
{
    // Trivial rewrites (differentiating a bare x or a literal) are internal
    // machinery of the named rules (power/chain/product): show them only when
    // they ARE the whole expression, otherwise the trace is noisy.
    bool trivial = n && (n->kind == Node::Num || n->kind == Node::Var ||
                         n->kind == Node::VarY || n->kind == Node::VarV);
    ++g_diffDepth;
    auto r = diffNodeRaw(n, err);
    --g_diffDepth;
    if (g_diffTrace && r && n && !(trivial && g_diffDepth > 0))
        g_diffTrace->push_back({diffRuleLabel(*n), latexNode(*n), latexNode(*r)});
    return r;
}

std::unique_ptr<Node> diffNodeRaw(const Node *n, std::string &err)
{
    if (!n)
        return nullptr;

    switch (n->kind)
    {
    case Node::Num:
        return mkNum(0.0);
    case Node::Var:
        return mkNum(1.0);
    case Node::VarY:
    case Node::VarV:
        return mkNum(0.0); // other free variables act as constants
    case Node::Neg:
    {
        auto d = diffNode(n->lhs.get(), err);
        if (!d)
            return nullptr;
        return mkNeg(std::move(d));
    }
    case Node::Add:
    case Node::Sub:
    {
        auto dl = diffNode(n->lhs.get(), err);
        auto dr = diffNode(n->rhs.get(), err);
        if (!dl || !dr)
            return nullptr;
        return mkBin(n->kind, std::move(dl), std::move(dr));
    }
    case Node::Mul:
    {
        auto dl = diffNode(n->lhs.get(), err);
        auto dr = diffNode(n->rhs.get(), err);
        if (!dl || !dr)
            return nullptr;
        return mkBin(Node::Add,
                     mulOf(std::move(dl), cloneNode(n->rhs.get())),
                     mulOf(cloneNode(n->lhs.get()), std::move(dr)));
    }
    case Node::Div:
    {
        auto dl = diffNode(n->lhs.get(), err);
        auto dr = diffNode(n->rhs.get(), err);
        if (!dl || !dr)
            return nullptr;
        // (l'r - l r') / r^2; when l is a constant this collapses to -l r'/r^2.
        if (!containsX(n->lhs.get()))
        {
            return mkBin(Node::Div,
                         mkNeg(mulOf(cloneNode(n->lhs.get()), std::move(dr))),
                         mulOf(cloneNode(n->rhs.get()), cloneNode(n->rhs.get())));
        }
        return mkBin(Node::Div,
                     mkBin(Node::Sub,
                           mulOf(std::move(dl), cloneNode(n->rhs.get())),
                           mulOf(cloneNode(n->lhs.get()), std::move(dr))),
                     mulOf(cloneNode(n->rhs.get()), cloneNode(n->rhs.get())));
    }
    case Node::Mod:
        err = "cannot differentiate '%' symbolically";
        return nullptr;
    case Node::Pow:
    {
        const bool uHasX = containsX(n->lhs.get());
        const bool vHasX = containsX(n->rhs.get());
        if (!vHasX)
        {
            // power rule: d(u^v) = v * u^(v-1) * u'
            auto du = diffNode(n->lhs.get(), err);
            if (!du)
                return nullptr;
            return mulOf(mulOf(cloneNode(n->rhs.get()),
                               mkBin(Node::Pow, cloneNode(n->lhs.get()),
                                     mkBin(Node::Sub, cloneNode(n->rhs.get()), mkNum(1.0)))),
                         std::move(du));
        }
        if (!uHasX)
        {
            // exponential rule: d(a^v) = a^v * ln(a) * v'
            auto dv = diffNode(n->rhs.get(), err);
            if (!dv)
                return nullptr;
            return mulOf(mulOf(mkBin(Node::Pow, cloneNode(n->lhs.get()), cloneNode(n->rhs.get())),
                               mkCall("ln", cloneNode(n->lhs.get()))),
                         std::move(dv));
        }
        // general: u^v * (v' ln u + v u'/u)
        auto du = diffNode(n->lhs.get(), err);
        auto dv = diffNode(n->rhs.get(), err);
        if (!du || !dv)
            return nullptr;
        return mulOf(mkBin(Node::Pow, cloneNode(n->lhs.get()), cloneNode(n->rhs.get())),
                     mkBin(Node::Add,
                           mulOf(std::move(dv), mkCall("ln", cloneNode(n->lhs.get()))),
                           mulOf(cloneNode(n->rhs.get()),
                                 mkBin(Node::Div, std::move(du), cloneNode(n->lhs.get())))));
    }
    case Node::Call:
    {
        if (n->name == "pow" && n->args.size() == 2)
        {
            // Rewrap as a Pow node and differentiate that.
            auto fake = std::make_unique<Node>();
            fake->kind = Node::Pow;
            fake->lhs = cloneNode(n->args[0].get());
            fake->rhs = cloneNode(n->args[1].get());
            return diffNode(fake.get(), err);
        }
        if (n->args.size() != 1)
        {
            err = "cannot differentiate '" + n->name + "' symbolically yet";
            return nullptr;
        }
        auto du = diffNode(n->args[0].get(), err);
        if (!du)
            return nullptr;
        if (n->name == "asin")
        {
            return mkBin(Node::Div, std::move(du),
                         mkCall("sqrt", mkBin(Node::Sub, mkNum(1.0),
                                              mulOf(cloneNode(n->args[0].get()),
                                                    cloneNode(n->args[0].get())))));
        }
        return diffCall(n, std::move(du), err);
    }
    }
    err = "cannot differentiate this expression yet";
    return nullptr;
}

//*
//* Pretty-printer (renders an AST back to engine-parseable source)
//*

int nodePrec(const Node &n)
{
    switch (n.kind)
    {
    case Node::Add:
    case Node::Sub:
        return 1;
    case Node::Mul:
    case Node::Div:
    case Node::Mod:
        return 2;
    case Node::Neg:
        return 3;
    case Node::Pow:
        return 4;
    default:
        return 5;
    }
}

std::string printNode(const Node &n)
{
    auto wrap = [&](std::string s, const Node *child, bool right, int parentPrec) {
        if (!child)
            return s;
        const bool negativeNum = child->kind == Node::Num && child->num < 0.0;
        if (nodePrec(*child) < parentPrec || (negativeNum && parentPrec >= 2))
            return "(" + s + ")";
        if (nodePrec(*child) == parentPrec && right)
            return "(" + s + ")";
        return s;
    };

    switch (n.kind)
    {
    case Node::Num:
        return formatNumber(n.num);
    case Node::Var:
        return "x";
    case Node::VarY:
        return "y";
    case Node::VarV:
        return "v";
    case Node::Neg:
        return "-" + printNode(*n.lhs);
    case Node::Add:
        return printNode(*n.lhs) + " + " + wrap(printNode(*n.rhs), n.rhs.get(), true, 1);
    case Node::Sub:
        return printNode(*n.lhs) + " - " + wrap(printNode(*n.rhs), n.rhs.get(), true, 1);
    case Node::Mul:
        return wrap(printNode(*n.lhs), n.lhs.get(), false, 2) + " * " +
               wrap(printNode(*n.rhs), n.rhs.get(), false, 2);
    case Node::Div:
        return wrap(printNode(*n.lhs), n.lhs.get(), false, 2) + " / " +
               wrap(printNode(*n.rhs), n.rhs.get(), true, 2);
    case Node::Mod:
        return wrap(printNode(*n.lhs), n.lhs.get(), false, 2) + " % " +
               wrap(printNode(*n.rhs), n.rhs.get(), false, 2);
    case Node::Pow:
        return wrap(printNode(*n.lhs), n.lhs.get(), true, 4) + "^" +
               printNode(*n.rhs);
    case Node::Call:
    {
        std::string s = n.name + "(";
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            if (i)
                s += ", ";
            s += printNode(*n.args[i]);
        }
        return s + ")";
    }
    }
    return "?";
}

// LaTeX rendering of the AST: the single typesetting pipeline (console,
// --tex/--texexpr, GUI :tex, daemon consumers). MicroTeX understands this
// subset: \frac \sqrt ^{} \cdot \bmod and the standard function names.
std::string latexNode(const Node &n)
{
    auto precOf = [](const Node &m) {
        switch (m.kind)
        {
        case Node::Add: case Node::Sub: return 1;
        case Node::Mul: case Node::Div: case Node::Mod: return 2;
        case Node::Neg: return 3;
        case Node::Pow: return 4;
        default: return 5;
        }
    };
    auto wrap = [&](const Node *child, int parentPrec, bool right) -> std::string {
        if (!child)
            return {};
        const bool negativeNum = child->kind == Node::Num &&
            (child->num < 0.0 || child->imag != 0.0);
        if (precOf(*child) < parentPrec || (negativeNum && parentPrec >= 2))
            return "\\left(" + latexNode(*child) + "\\right)";
        if (precOf(*child) == parentPrec && right)
            return "\\left(" + latexNode(*child) + "\\right)";
        return latexNode(*child);
    };
    auto isAtomic = [](const Node &m) {
        return m.kind == Node::Var || m.kind == Node::VarY || m.kind == Node::VarV ||
               (m.kind == Node::Num && m.num >= 0.0 && m.imag == 0.0);
    };

    switch (n.kind)
    {
    case Node::Num:
        if (n.imag != 0.0)
            return formatComplex(n.num, n.imag);
        return formatNumber(n.num);
    case Node::Var:
        if (n.name.empty() || n.name == "x")
            return "x";
        return n.name.size() == 1 ? n.name : "\\mathit{" + n.name + "}";
    case Node::VarY:
        return "y";
    case Node::VarV:
        return "v";
    case Node::Neg:
        return isAtomic(*n.lhs) ? "-" + latexNode(*n.lhs)
                                : "-\\left(" + latexNode(*n.lhs) + "\\right)";
    case Node::Add:
        return latexNode(*n.lhs) + " + " + wrap(n.rhs.get(), 1, true);
    case Node::Sub:
        return latexNode(*n.lhs) + " - " + wrap(n.rhs.get(), 1, true);
    case Node::Mul:
        return wrap(n.lhs.get(), 2, false) + " \\cdot " + wrap(n.rhs.get(), 2, false);
    case Node::Div:
        return "\\frac{" + latexNode(*n.lhs) + "}{" + latexNode(*n.rhs) + "}";
    case Node::Mod:
        return wrap(n.lhs.get(), 2, false) + " \\bmod " + wrap(n.rhs.get(), 2, false);
    case Node::Pow:
    {
        std::string base = isAtomic(*n.lhs) ? latexNode(*n.lhs)
                                            : "\\left(" + latexNode(*n.lhs) + "\\right)";
        // ^ exponents: braces group anything structurally safe (atoms and
        // nested powers); sums/products get explicit parens for legibility.
        std::string ex = (isAtomic(*n.rhs) || n.rhs->kind == Node::Pow)
                             ? "{" + latexNode(*n.rhs) + "}"
                             : "\\left(" + latexNode(*n.rhs) + "\\right)";
        return base + "^" + ex;
    }
    case Node::Call:
    {
        static const std::set<std::string> funcs = {
            "sin", "cos", "tan", "asin", "acos", "atan", "sinh", "cosh", "tanh",
            "sec", "csc", "cot", "ln", "log", "log10", "exp"};
        if (n.name == "sqr" && n.args.size() == 1)
        {
            const Node &a = *n.args[0];
            std::string base = isAtomic(a) ? latexNode(a)
                                                : "\\left(" + latexNode(a) + "\\right)";
            return base + "^{2}";
        }
        if (n.name == "sqrt" && n.args.size() == 1)
            return "\\sqrt{" + latexNode(*n.args[0]) + "}";
        if (n.name == "abs" && n.args.size() == 1)
            return "\\left|" + latexNode(*n.args[0]) + "\\right|";
        if (n.args.size() == 1 && funcs.count(n.name))
        {
            const Node &a = *n.args[0];
            std::string arg = (precOf(a) >= 2) ? latexNode(a)
                                               : "\\left(" + latexNode(a) + "\\right)";
            return "\\" + n.name + " " + arg;
        }
        std::string s = n.name + "\\left(";
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            if (i)
                s += ",\\,";
            s += latexNode(*n.args[i]);
        }
        return s + "\\right)";
    }
    }
    return "?";
}

} // anonymous namespace
// Public name pool for UI autocompletion (functions + constants, sorted).
std::vector<std::string> knownNames()
{
    std::vector<std::string> pool;
    for (const auto &kv : unaryFunctions())
        pool.push_back(kv.first);
    for (const auto &kv : constants())
        pool.push_back(kv.first);
    for (const char *v : {"min", "max", "pow", "atan2"})
        pool.emplace_back(v);
    std::sort(pool.begin(), pool.end());
    pool.erase(std::unique(pool.begin(), pool.end()), pool.end());
    return pool;
}


//*
//* Public API
//*

Expression::Expression() = default;
Expression::~Expression() = default;

void Expression::clear()
{
    root_.reset();
    source_.clear();
}

bool Expression::compile(const std::string &source, bool allowX, std::string &error)
{
    return compile(source, allowX, nullptr, error);
}

bool Expression::compile(const std::string &source, bool allowX,
                         const std::map<std::string, double> *vars, std::string &error)
{
    return compile(source, allowX, false, vars, error);
}

bool Expression::compile(const std::string &source, bool allowX, bool allowV,
                         const std::map<std::string, double> *vars, std::string &error)
{
    return compile(source, allowX, allowV, vars, nullptr, error);
}

bool Expression::compile(const std::string &source, bool allowX, bool allowV,
                         const std::map<std::string, double> *vars,
                         const std::map<std::string, std::complex<double>> *cvars,
                         std::string &error)
{
    clear();

    std::vector<Token> tokens = tokenize(source, error);
    if (tokens.empty())
        return false;

    Parser parser(tokens, allowX, vars, allowV, cvars);
    root_ = parser.parse(error);
    if (!root_)
        return false;

    source_ = source;
    return true;
}

//*
//* Complex-domain evaluator: 'i' and complex variables (console one-shots).
//*

namespace
{

bool treeHasComplex(const Node &n)
{
    if (n.kind == Node::Num && n.imag != 0.0)
        return true;
    if (n.lhs && treeHasComplex(*n.lhs))
        return true;
    if (n.rhs && treeHasComplex(*n.rhs))
        return true;
    for (const auto &a : n.args)
        if (treeHasComplex(*a))
            return true;
    return false;
}

using CNumber = std::complex<double>;

const CNumber &cNaN()
{
    static const CNumber v{std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::quiet_NaN()};
    return v;
}

// Signed zero (-0.0 imaginary parts from unary minus / real products)
// would select the wrong branch cut for sqrt/log: normalize to +0.
CNumber norm0(const CNumber &z)
{
    return CNumber(z.real(), z.imag() == 0.0 ? 0.0 : z.imag());
}

bool cNeedsReal(const CNumber &z, const char *what, std::string &err)
{
    if (z.imag() != 0.0)
    {
        err = std::string(what) + " is not defined for complex values";
        return false;
    }
    return true;
}

CNumber evalComplex(const Node &n, std::string &err)
{
    if (!err.empty())
        return cNaN();

    switch (n.kind)
    {
    case Node::Num:
        return norm0(CNumber(n.num, n.imag));
    case Node::Var:
    case Node::VarY:
    case Node::VarV:
        err = "x, y and v are not available in complex expressions";
        return cNaN();
    case Node::Add:
        return norm0(evalComplex(*n.lhs, err) + evalComplex(*n.rhs, err));
    case Node::Sub:
        return norm0(evalComplex(*n.lhs, err) - evalComplex(*n.rhs, err));
    case Node::Mul:
        return norm0(evalComplex(*n.lhs, err) * evalComplex(*n.rhs, err));
    case Node::Div:
        return norm0(evalComplex(*n.lhs, err) / evalComplex(*n.rhs, err));
    case Node::Pow:
        return norm0(std::pow(evalComplex(*n.lhs, err), evalComplex(*n.rhs, err)));
    case Node::Mod:
    {
        CNumber a = evalComplex(*n.lhs, err);
        CNumber b = evalComplex(*n.rhs, err);
        if (!err.empty())
            return cNaN();
        if (!cNeedsReal(a, "'%'", err) || !cNeedsReal(b, "'%'", err))
            return cNaN();
        return CNumber(std::fmod(a.real(), b.real()), 0.0);
    }
    case Node::Neg:
        return norm0(-evalComplex(*n.lhs, err));
    case Node::Call:
    {
        if (isVariadic(n.name))
        {
            std::vector<CNumber> a;
            a.reserve(n.args.size());
            for (const auto &argp : n.args)
                a.push_back(evalComplex(*argp, err));
            if (!err.empty())
                return cNaN();
            if (n.name == "pow")
                return std::pow(a[0], a[1]);
            if (n.name == "atan2")
            {
                if (!cNeedsReal(a[0], "atan2()", err) || !cNeedsReal(a[1], "atan2()", err))
                    return cNaN();
                return CNumber(std::atan2(a[0].real(), a[1].real()), 0.0);
            }
            // min/max: order only defined for real values.
            for (const CNumber &z : a)
                if (!cNeedsReal(z, "min()/max()", err))
                    return cNaN();
            double acc = a[0].real();
            for (size_t i = 1; i < a.size(); ++i)
                acc = (n.name == "min") ? std::min(acc, a[i].real()) : std::max(acc, a[i].real());
            return CNumber(acc, 0.0);
        }

        CNumber z = evalComplex(*n.args[0], err);
        if (!err.empty())
            return cNaN();

        if (n.name == "sqrt")
            return std::sqrt(z);
        if (n.name == "exp")
            return std::exp(z);
        if (n.name == "ln" || n.name == "log")
            return std::log(z);
        if (n.name == "log10")
            return std::log(z) / std::log(10.0);
        if (n.name == "log2")
            return std::log(z) / std::log(2.0);
        if (n.name == "log1p")
            return std::log(CNumber(1.0, 0.0) + z);
        if (n.name == "cbrt")
            return std::pow(z, CNumber(1.0 / 3.0, 0.0));
        if (n.name == "sin")
            return std::sin(z);
        if (n.name == "cos")
            return std::cos(z);
        if (n.name == "tan")
            return std::tan(z);
        if (n.name == "asin")
            return std::asin(z);
        if (n.name == "acos")
            return std::acos(z);
        if (n.name == "atan")
            return std::atan(z);
        if (n.name == "sinh")
            return std::sinh(z);
        if (n.name == "cosh")
            return std::cosh(z);
        if (n.name == "tanh")
            return std::tanh(z);
        if (n.name == "asinh")
            return std::asinh(z);
        if (n.name == "acosh")
            return std::acosh(z);
        if (n.name == "atanh")
            return std::atanh(z);
        if (n.name == "sec")
            return CNumber(1.0, 0.0) / std::cos(z);
        if (n.name == "csc")
            return CNumber(1.0, 0.0) / std::sin(z);
        if (n.name == "cot")
            return CNumber(1.0, 0.0) / std::tan(z);
        if (n.name == "abs")
            return CNumber(std::abs(z), 0.0); // modulus
        if (n.name == "arg")
            return CNumber(std::arg(z), 0.0);
        if (n.name == "re")
            return CNumber(z.real(), 0.0);
        if (n.name == "im")
            return CNumber(z.imag(), 0.0);
        if (n.name == "conj")
            return std::conj(z);
        if (n.name == "floor" || n.name == "ceil" || n.name == "round" || n.name == "sign")
        {
            if (!cNeedsReal(z, n.name.c_str(), err))
                return cNaN();
            const double r = z.real();
            double out = n.name == "floor" ? std::floor(r)
                     : n.name == "ceil"   ? std::ceil(r)
                     : n.name == "round"  ? std::round(r)
                                          : ((r > 0) - (r < 0));
            return CNumber(out, 0.0);
        }
        err = "function '" + n.name + "' is not available for complex numbers";
        return cNaN();
    }
    }
    err = "cannot evaluate this expression in the complex domain";
    return cNaN();
}

} // anonymous namespace

bool Expression::usesComplexValues() const
{
    return root_ && treeHasComplex(*root_);
}

std::string Expression::toLatex() const
{
    if (!root_)
        return {};
    return latexNode(*root_);
}

namespace
{

std::unique_ptr<Node> cloneNode(const Node &k)
{
    auto n = std::make_unique<Node>();
    n->kind = k.kind;
    n->num = k.num;
    n->imag = k.imag;
    n->name = k.name;
    if (k.lhs)
        n->lhs = cloneNode(*k.lhs);
    if (k.rhs)
        n->rhs = cloneNode(*k.rhs);
    for (const auto &a : k.args)
        n->args.push_back(cloneNode(*a));
    return n;
}

bool isNumNode(const std::unique_ptr<Node> &n)
{
    // Real (imag-free) numbers fold; complex nodes stay put.
    return n && n->kind == Node::Num && n->imag == 0.0;
}

// Fold THIS node if all its numeric inputs allow it; replaces it with a Num.
bool foldNode(std::unique_ptr<Node> &n, std::string &rule, std::string &error)
{
    auto repl = [](std::unique_ptr<Node> &slot, double v) {
        auto m = std::make_unique<Node>();
        m->kind = Node::Num;
        m->num = v;
        slot = std::move(m);
    };
    Node &k = *n;
    const bool lb = isNumNode(k.lhs);
    const bool rb = isNumNode(k.rhs);
    switch (k.kind)
    {
    case Node::Add:
        if (lb && rb) { repl(n, k.lhs->num + k.rhs->num); rule = "addition"; return true; }
        break;
    case Node::Sub:
        if (lb && rb) { repl(n, k.lhs->num - k.rhs->num); rule = "subtraction"; return true; }
        break;
    case Node::Mul:
        if (lb && rb) { repl(n, k.lhs->num * k.rhs->num); rule = "multiplication"; return true; }
        break;
    case Node::Div:
        if (lb && rb)
        {
            if (k.rhs->num == 0.0) { error = "division by zero"; return false; }
            repl(n, k.lhs->num / k.rhs->num); rule = "division"; return true;
        }
        break;
    case Node::Mod:
        if (lb && rb)
        {
            if (k.rhs->num == 0.0) { error = "division by zero"; return false; }
            repl(n, std::fmod(k.lhs->num, k.rhs->num)); rule = "modulo"; return true;
        }
        break;
    case Node::Pow:
        if (lb && rb)
        {
            double v = std::pow(k.lhs->num, k.rhs->num);
            if (!std::isfinite(v)) { error = "power is not a real number"; return false; }
            repl(n, v); rule = "power"; return true;
        }
        break;
    case Node::Neg:
        if (isNumNode(k.lhs)) { repl(n, -k.lhs->num); rule = "negate"; return true; }
        break;
    case Node::Call:
    {
        auto it = unaryFunctions().find(k.name);
        if (it != unaryFunctions().end() && k.args.size() == 1 && isNumNode(k.args[0]))
        {
            double v = it->second(k.args[0]->num);
            if (!std::isfinite(v) && std::isfinite(k.args[0]->num))
            {
                error = "'" + k.name + "' is undefined for this value";
                return false;
            }
            rule = k.name;  // BEFORE repl: repl destroys *n, k aliases it
            repl(n, v);
            return true;
        }
        if (isVariadic(k.name) && k.args.size() >= 1)
        {
            bool allNum = true;
            for (const auto &a : k.args)
                if (!isNumNode(a)) allNum = false;
            if (allNum)
            {
                double v = 0.0;
                if (k.name == "min" || k.name == "max")
                {
                    v = k.args[0]->num;
                    for (size_t i = 1; i < k.args.size(); ++i)
                        v = k.name == "min" ? std::min(v, k.args[i]->num) : std::max(v, k.args[i]->num);
                }
                else if (k.args.size() == 2 && k.name == "pow")
                    v = std::pow(k.args[0]->num, k.args[1]->num);
                else if (k.args.size() == 2 && k.name == "atan2")
                    v = std::atan2(k.args[0]->num, k.args[1]->num);
                else
                    break;
                rule = k.name;  // BEFORE repl: repl destroys *n, k aliases it
                repl(n, v);
                return true;
            }
        }
        break;
    }
    default:
        break;
    }
    return false;
}

// Depth-first, left-to-right: reduce the innermost-leftmost pending operation.
bool reduceOnce(std::unique_ptr<Node> &np, std::string &rule, std::string &error)
{
    if (!error.empty())
        return false;
    Node &k = *np;
    if (k.lhs && reduceOnce(k.lhs, rule, error))
        return true;
    if (k.rhs && reduceOnce(k.rhs, rule, error))
        return true;
    for (auto &a : k.args)
        if (reduceOnce(a, rule, error))
            return true;
    return foldNode(np, rule, error);
}

} // anonymous namespace

bool Expression::steps(std::vector<EvalStep> &out, std::string &error) const
{
    out.clear();
    error.clear();
    if (!root_)
    {
        error = "no compiled expression";
        return false;
    }
    auto tree = cloneNode(*root_);
    out.push_back({"start", latexNode(*tree)});
    for (int guard = 0; guard < 200; ++guard)
    {
        std::string rule;
        if (!reduceOnce(tree, rule, error))
            break;
        out.push_back({rule, latexNode(*tree)});
    }
    return error.empty();
}

bool Expression::compileSymbolic(const std::string &source, std::string &error)
{
    clear();
    auto tokens = tokenize(source, error);
    if (!error.empty())
        return false;
    Parser parser(tokens, true, nullptr, true, nullptr, /*symbolic=*/true);
    root_ = parser.parse(error);
    if (!root_)
        return false;
    source_ = source;
    return true;
}

std::pair<double, double> Expression::evaluateComplexValue(std::string &error) const
{
    error.clear();
    if (!root_)
    {
        error = "no compiled expression";
        return {0.0, 0.0};
    }
    CNumber z = evalComplex(*root_, error);
    if (!error.empty())
        return {0.0, 0.0};
    // Snap representation noise (i^2 -> -1 + 1.2e-16i) back to exact zeros.
    const double scale = std::max(1.0, std::max(std::fabs(z.real()), std::fabs(z.imag())));
    const double re = std::fabs(z.real()) <= 1e-9 * scale ? 0.0 : z.real();
    const double im = std::fabs(z.imag()) <= 1e-9 * scale ? 0.0 : z.imag();
    return {re, im};
}

double Expression::evaluate(double x, bool &ok) const
{
    return evaluate(x, 0.0, ok);
}

double Expression::evaluate(double x, double y, bool &ok) const
{
    ok = root_ != nullptr;
    if (!root_)
        return std::numeric_limits<double>::quiet_NaN();
    return evalNode(*root_, x, y, 0.0, ok);
}

double Expression::evaluate(double x, double y, double v, bool &ok) const
{
    ok = root_ != nullptr;
    if (!root_)
        return std::numeric_limits<double>::quiet_NaN();
    return evalNode(*root_, x, y, v, ok);
}

// One differentiation per rule, recorded bottom-up: leaf rules first, the
// root's rule last. Needs a symbolic compile (x = the free variable).
bool Expression::differentiateSteps(std::vector<DiffStep> &out, std::string &error) const
{
    out.clear();
    error.clear();
    if (!root_)
    {
        error = "no compiled expression to differentiate";
        return false;
    }
    g_diffTrace = &out;
    std::unique_ptr<Node> d = diffNode(root_.get(), error);
    g_diffTrace = nullptr;
    return d != nullptr && error.empty();
}

Expression Expression::differentiate(std::string &error) const
{
    Expression out;
    if (!root_)
    {
        error = "no compiled expression to differentiate";
        return out;
    }
    std::unique_ptr<Node> d = diffNode(root_.get(), error);
    if (!d)
        return out;
    out.root_ = std::move(d);
    out.source_ = out.sourceText();
    return out;
}

std::string Expression::sourceText() const
{
    if (!root_)
        return "";
    return printNode(*root_);
}

bool Expression::quotientParts(std::string &numSrc, std::string &denSrc) const
{
    if (!root_ || root_->kind != Node::Div)
        return false;
    numSrc = printNode(*root_->lhs);
    denSrc = printNode(*root_->rhs);
    return true;
}

std::string formatNumber(double v)
{
    if (std::isnan(v))
        return "nan";
    if (std::isinf(v))
        return v > 0 ? "inf" : "-inf";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.10g", v);
    return buf;
}

Value evaluateExpression(const std::string &source)
{
    return evaluateExpression(source, std::map<std::string, double>{});
}

Value evaluateExpression(const std::string &source, const std::map<std::string, double> &vars)
{
    Value result;
    if (source.empty())
    {
        result.error = "Empty expression";
        return result;
    }

    std::string error;
    Expression expr;
    if (!expr.compile(source, false, &vars, error))
    {
        result.error = error;
        return result;
    }

    if (expr.usesComplexValues())
    {
        std::string cerr;
        const auto z = expr.evaluateComplexValue(cerr);
        if (!cerr.empty())
        {
            result.error = cerr;
            return result;
        }
        result.ok = true;
        result.number = z.first;
        result.imag = z.second;
        return result;
    }

    bool ok = false;
    double v = expr.evaluate(0.0, ok);
    if (!ok)
    {
        result.error = "Evaluation error";
        return result;
    }
    if (std::isnan(v))
    {
        // Hidden complex roots: sqrt(-4) -> 2i even without an explicit 'i'.
        std::string cerr;
        const auto z = expr.evaluateComplexValue(cerr);
        if (cerr.empty() && !std::isnan(z.second) && z.second != 0.0)
        {
            result.ok = true;
            result.number = z.first;
            result.imag = z.second;
            return result;
        }
    }
    result.ok = true;
    result.number = v;
    return result;
}

Value evaluateExpression(const std::string &source,
                         const std::map<std::string, std::complex<double>> &cvars)
{
    Value result;
    if (source.empty())
    {
        result.error = "Empty expression";
        return result;
    }

    std::string error;
    Expression expr;
    static const std::map<std::string, double> noRealVars;
    if (!expr.compile(source, false, false, &noRealVars, &cvars, error))
    {
        result.error = error;
        return result;
    }

    if (!expr.usesComplexValues())
    {
        // All baked values are real: keep IEEE real semantics (1/0 = inf).
        bool ok = false;
        double v = expr.evaluate(0.0, ok);
        if (!ok)
        {
            result.error = "Evaluation error";
            return result;
        }
        if (std::isnan(v))
        {
            std::string cerr;
            const auto z = expr.evaluateComplexValue(cerr);
            if (cerr.empty() && !std::isnan(z.second) && z.second != 0.0)
            {
                result.ok = true;
                result.number = z.first;
                result.imag = z.second;
                return result;
            }
        }
        result.ok = true;
        result.number = v;
        return result;
    }

    std::string cerr;
    const auto z = expr.evaluateComplexValue(cerr);
    if (!cerr.empty())
    {
        result.error = cerr;
        return result;
    }
    result.ok = true;
    result.number = z.first;
    result.imag = z.second;
    return result;
}

std::string formatComplex(double re, double im)
{
    // Treat tiny parts as exact zeros so results print cleanly.
    const double scale = std::max(1.0, std::max(std::fabs(re), std::fabs(im)));
    if (std::fabs(im) <= 1e-9 * scale)
        im = 0.0;
    if (std::fabs(re) <= 1e-12 && im != 0.0)
        re = 0.0;

    if (im == 0.0)
        return formatNumber(re);

    std::string out;
    if (re != 0.0)
    {
        out += formatNumber(re);
        out += im < 0.0 ? " - " : " + ";
        im = std::fabs(im);
        if (im != 1.0)
            out += formatNumber(im);
    }
    else
    {
        if (im == 1.0)
            out += "";
        else if (im == -1.0)
            out += "-";
        else
            out += formatNumber(im);
    }
    out += "i";
    return out;
}

} // namespace math
