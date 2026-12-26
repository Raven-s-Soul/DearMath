#include "guided.h"

#include <cmath>

namespace guided
{

Result makeCalculation(const CalculationForm &form)
{
    Result result;
    if (form.left.empty() || form.right.empty())
    {
        result.error = "Enter both values.";
        return result;
    }

    const char *op = nullptr;
    switch (form.operation)
    {
    case Operation::Add:
        op = "+";
        break;
    case Operation::Subtract:
        op = "-";
        break;
    case Operation::Multiply:
        op = "*";
        break;
    case Operation::Divide:
        op = "/";
        break;
    default:
        result.error = "Choose a valid operation.";
        return result;
    }

    result.expression = "(" + form.left + ")" + op + "(" + form.right + ")";
    result.ok = true;
    return result;
}

Result makeGraph(const GraphForm &form)
{
    Result result;
    if (form.function.empty())
    {
        result.error = "Enter a function.";
        return result;
    }
    if (!std::isfinite(form.xMin) || !std::isfinite(form.xMax) || form.xMin >= form.xMax)
    {
        result.error = "Enter a valid x range.";
        return result;
    }
    result.expression = form.function;
    result.ok = true;
    return result;
}

} // namespace guided
