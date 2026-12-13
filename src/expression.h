#pragma once

#include <complex>
#include <map>
#include <string>
#include <vector>
#include <memory>

namespace math
{

// Result of evaluating a full expression (console path).
struct Value
{
    bool ok = false;
    double number = 0.0; // real part (the whole value when imag == 0)
    double imag = 0.0;   // != 0 marks a complex result (printed as a + bi)
    std::string error; // empty when ok
};

// AST node; defined in expression.cpp (incomplete here on purpose).
struct Node;

// A compiled expression that can be re-evaluated with different x values.
// Used by the Graph window: compile once, sample per pixel.
// One rewrite in a step-by-step evaluation trace: which rule fired

// and the WHOLE expression's LaTeX after that rewrite.

// One rule application in a symbolic differentiation trace.
struct DiffStep
{
    std::string rule; // e.g. "product rule"
    std::string from; // LaTeX of the node being differentiated
    std::string to;   // LaTeX of its derivative
};

struct EvalStep

{

    std::string rule;

    std::string latex;

};


class Expression
{
public:
    Expression(); // out-of-line ctor/dtor: required around unique_ptr to incomplete Node
    ~Expression();

    // Tree-based type: move-only (unique_ptr root, incomplete Node).
    Expression(Expression &&) = default;
    Expression &operator=(Expression &&) = default;
    Expression(const Expression &) = delete;
    Expression &operator=(const Expression &) = delete;

    // Parse the expression. When allowX is false, the variable 'x' is rejected.
    // On failure, error holds a human-readable message with position info.
    bool compile(const std::string &source, bool allowX, std::string &error);

    // Same, with optional user-defined variables (name -> value). Matching
    // identifiers resolve to their stored values at compile time; a plain
    // re-compile picks up changed values.
    bool compile(const std::string &source, bool allowX,
                 const std::map<std::string, double> *vars, std::string &error);

    // Full form: allowV additionally binds 'v' as a free variable
    // (used by :ode2 for y' = v, v' = f(x, y, v)).
    bool compile(const std::string &source, bool allowX, bool allowV,
                 const std::map<std::string, double> *vars, std::string &error);

    bool isValid() const { return root_ != nullptr; }
    const std::string &source() const { return source_; }
    void clear();

    // Evaluate at x. ok is set to false on domain errors (not NaN-only:
    // math errors like sqrt(-1) return NaN with ok=true, callers decide).
    double evaluate(double x, bool &ok) const;

    // Evaluate with both free variables: 'x' and 'y' (analysis layer:
    // :ode compiles f(x, y) and re-evaluates per RK4 stage).
    double evaluate(double x, double y, bool &ok) const;

    // Evaluate with x, y and 'v' (the :ode2 derivative state).
    double evaluate(double x, double y, double v, bool &ok) const;

    // Full compile with both variable worlds: real vars bake as Num nodes,
    // complex-valued names bake as Num nodes carrying an imaginary part.
    bool compile(const std::string &source, bool allowX, bool allowV,
                 const std::map<std::string, double> *vars,
                 const std::map<std::string, std::complex<double>> *cvars,
                 std::string &error);

    // True when the compiled tree involves the imaginary unit 'i' or a
    // complex-valued variable (console routes those through the complex
    // evaluator; plots stay strictly real).
    bool usesComplexValues() const;

    // LaTeX rendering of the compiled AST (single typesetting pipeline:
    // --tex/--texexpr, GUI :tex, --json consumers).
    std::string toLatex() const;
    // Evaluation trace on the compiled tree: repeatedly fold the innermost

    // numeric operation, capturing the LaTeX state after each rewrite.

    // Needs a symbolic compile (compileSymbolic) to keep unknown identifiers.

    bool steps(std::vector<EvalStep> &out, std::string &error) const;

    // Parse for typesetting: unknown identifiers stay symbolic (never
    // evaluate the result — LaTeX/display use only).
    bool compileSymbolic(const std::string &source, std::string &error);

    // Complex-domain evaluation: returns {re, im}; error set for operations
    // undefined on complex numbers (% floor min ... with complex operands).
    std::pair<double, double> evaluateComplexValue(std::string &error) const;

    // Symbolic derivative d/dx of the compiled tree: returns a new compiled
    // Expression (constant-folded + identity-simplified). error is set when
    // the tree contains something not differentiable symbolically.
    Expression differentiate(std::string &error) const;
    // Same differentiation, but recorded rule by rule (see DiffStep).

    bool differentiateSteps(std::vector<DiffStep> &out, std::string &error) const;

    // Renders the compiled tree back to engine-parseable source text.
    std::string sourceText() const;

    // If the whole tree is a division, fill numSrc/denSrc with parseable
    // source for the numerator and denominator subtrees (exact limit
    // methods split the fraction this way). False when the root is not /.
    bool quotientParts(std::string &numSrc, std::string &denSrc) const;

private:
    std::unique_ptr<Node> root_;
    std::string source_;
};

// One-shot evaluation for the console (variable 'x' is not allowed).
Value evaluateExpression(const std::string &source);

// One-shot evaluation with user-defined variables available.
Value evaluateExpression(const std::string &source, const std::map<std::string, double> &vars);

// Same with complex-valued variables (superset: real vars can be baked in
// as complex numbers with imag 0). Results with imag != 0 are complex.
Value evaluateExpression(const std::string &source,
                         const std::map<std::string, std::complex<double>> &cvars);

// "3 + 4i"-style rendering (im == 0 falls back to formatNumber).
std::string formatComplex(double re, double im);

// Compact number formatting shared by console and graph labels.
std::string formatNumber(double v);

// All function and constant names, sorted (for UI autocompletion).
std::vector<std::string> knownNames();

} // namespace math

