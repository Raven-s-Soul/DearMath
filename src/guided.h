#pragma once

#include <string>

namespace guided
{

enum class Operation
{
    Add,
    Subtract,
    Multiply,
    Divide
};

struct CalculationForm
{
    std::string left;
    Operation operation = Operation::Add;
    std::string right;
};

struct Result
{
    bool ok = false;
    std::string expression;
    std::string error;
};

struct GraphForm
{
    std::string function;
    double xMin = -10.0;
    double xMax = 10.0;
};

struct SumForm
{
    std::string term;
    long long first = 1;
    long long last = 10;
};

struct IntegralForm
{
    std::string expression;
    std::string lower = "0";
    std::string upper = "1";
};

struct SolveForm
{
    std::string expression;
    std::string lower = "0";
    std::string upper = "1";
};

struct DifferentiateForm
{
    std::string expression;
    std::string point; // empty means symbolic differentiation
};

struct SeriesForm
{
    std::string term; // general term a_n, using n as the index
};

struct OdeForm
{
    std::string expression; // y' = f(x, y)
    std::string x0 = "0";
    std::string y0 = "1";
    std::string x1 = "1";
};

// Build a safely grouped expression from the calculator form fields.
Result makeCalculation(const CalculationForm &form);

// Validate the graph fields and return the function expression to plot.
Result makeGraph(const GraphForm &form);

// Validate a finite-sum form; the term uses x as the summation index.
Result makeSum(const SumForm &form);

// Build the shared console command for a finite sum.
std::string sumCommand(const SumForm &form);

// Validate a definite-integral form; bounds may be numbers or inf/-inf.
Result makeIntegral(const IntegralForm &form);

// Build the existing console command used by the integral form.
std::string integralCommand(const IntegralForm &form);

// Validate a root-finding form and build its console command.
Result makeSolve(const SolveForm &form);
std::string solveCommand(const SolveForm &form);

// Validate a differentiation form; an empty point means symbolic d/dx.
Result makeDifferentiate(const DifferentiateForm &form);
std::string differentiateCommand(const DifferentiateForm &form);

// Validate a series convergence form and build its console command.
Result makeSeries(const SeriesForm &form);
std::string seriesCommand(const SeriesForm &form);

// Validate an adaptive ODE form and build its console command.
Result makeOde(const OdeForm &form);
std::string odeCommand(const OdeForm &form);

} // namespace guided
