#include "expression.h"

#include <cmath>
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
        m.insert({"abs", +[](double v) { return std::fabs(v); }});
        m.insert({"floor", +[](double v) { return std::floor(v); }});
        m.insert({"ceil", +[](double v) { return std::ceil(v); }});
        m.insert({"round", +[](double v) { return std::round(v); }});
        m.insert({"sign", +[](double v) -> double { return (v > 0) - (v < 0); }});
        m.insert({"sec", +[](double v) { return 1.0 / std::cos(v); }});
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
           const std::map<std::string, double> *vars = nullptr)
        : tokens_(tokens), allowX_(allowX), vars_(vars) {}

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
    const std::map<std::string, double> *vars_;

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
                    error = "Unknown function '" + n->name + "' at position " + std::to_string(t.pos);
                    return nullptr;
                }
                return n;
            }

            // Variable
            if (t.text == "x")
            {
                if (!allowX_)
                {
                    error = "Variable 'x' is only allowed in plot expressions (use :plot <expression>)";
                    return nullptr;
                }
                auto n = make(Node::Var);
                return n;
            }
            if (t.text == "y")
            {
                if (!allowX_)
                {
                    error = "Variable 'y' is only allowed in analysis expressions (:solve, :ode, ...)";
                    return nullptr;
                }
                auto n = make(Node::VarY);
                return n;
            }

            // Constant
            auto it = constants().find(t.text);
            if (it != constants().end())
            {
                auto n = make(Node::Num);
                n->num = it->second;
                return n;
            }

            // User-defined variable (value baked in at compile time).
            if (vars_)
            {
                auto vit = vars_->find(t.text);
                if (vit != vars_->end())
                {
                    auto n = make(Node::Num);
                    n->num = vit->second;
                    return n;
                }
            }

            error = "Unknown identifier '" + t.text + "' at position " + std::to_string(t.pos);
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

double evalNode(const Node &n, double x, double y, bool &ok)
{
    if (!ok)
        return std::numeric_limits<double>::quiet_NaN();

    switch (n.kind)
    {
    case Node::Num:
        return n.num;
    case Node::Var:
        return x;
    case Node::VarY:
        return y;
    case Node::Add:
        return evalNode(*n.lhs, x, y, ok) + evalNode(*n.rhs, x, y, ok);
    case Node::Sub:
        return evalNode(*n.lhs, x, y, ok) - evalNode(*n.rhs, x, y, ok);
    case Node::Mul:
        return evalNode(*n.lhs, x, y, ok) * evalNode(*n.rhs, x, y, ok);
    case Node::Div:
        return evalNode(*n.lhs, x, y, ok) / evalNode(*n.rhs, x, y, ok);
    case Node::Mod:
        return std::fmod(evalNode(*n.lhs, x, y, ok), evalNode(*n.rhs, x, y, ok));
    case Node::Pow:
        return std::pow(evalNode(*n.lhs, x, y, ok), evalNode(*n.rhs, x, y, ok));
    case Node::Neg:
        return -evalNode(*n.lhs, x, y, ok);
    case Node::Call:
    {
        const auto &unary = unaryFunctions();
        auto it = unary.find(n.name);
        if (it != unary.end())
            return it->second(evalNode(*n.args[0], x, y, ok));

        std::vector<double> a;
        a.reserve(n.args.size());
        for (const auto &argp : n.args)
            a.push_back(evalNode(*argp, x, y, ok));
        return applyVariadic(n.name, a);
    }
    }
    ok = false;
    return std::numeric_limits<double>::quiet_NaN();
}

} // anonymous namespace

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
    clear();

    std::vector<Token> tokens = tokenize(source, error);
    if (tokens.empty())
        return false;

    Parser parser(tokens, allowX, vars);
    root_ = parser.parse(error);
    if (!root_)
        return false;

    source_ = source;
    return true;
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
    return evalNode(*root_, x, y, ok);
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

    bool ok = false;
    double v = expr.evaluate(0.0, ok);
    if (!ok)
    {
        result.error = "Evaluation error";
        return result;
    }
    result.ok = true;
    result.number = v;
    return result;
}

} // namespace math
