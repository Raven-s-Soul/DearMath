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

// Build a safely grouped expression from the calculator form fields.
Result makeCalculation(const CalculationForm &form);

// Validate the graph fields and return the function expression to plot.
Result makeGraph(const GraphForm &form);

} // namespace guided
