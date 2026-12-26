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

Result makeSum(const SumForm &form)
{
    Result result;
    if (form.term.empty())
    {
        result.error = "Enter a term for the sum.";
        return result;
    }
    if (form.first > form.last)
    {
        result.error = "The first index must not be greater than the last index.";
        return result;
    }
    result.ok = true;
    result.expression = form.term;
    return result;
}

std::string sumCommand(const SumForm &form)
{
    return ":sum " + form.term + " " + std::to_string(form.first) + " " +
           std::to_string(form.last);
}

Result makeIntegral(const IntegralForm &form)
{
    Result result;
    if (form.expression.empty())
    {
        result.error = "Enter an expression to integrate.";
        return result;
    }
    if (form.lower.empty() || form.upper.empty())
    {
        result.error = "Enter both integral bounds; use inf or -inf when needed.";
        return result;
    }
    result.ok = true;
    result.expression = form.expression;
    return result;
}

std::string integralCommand(const IntegralForm &form)
{
    return ":int " + form.expression + " " + form.lower + " " + form.upper;
}

Result makeSolve(const SolveForm &form)
{
    Result result;
    if (form.expression.empty())
    {
        result.error = "Enter an expression to solve.";
        return result;
    }
    if (form.lower.empty() || form.upper.empty())
    {
        result.error = "Enter both bounds for the root search.";
        return result;
    }
    result.ok = true;
    result.expression = form.expression;
    return result;
}

std::string solveCommand(const SolveForm &form)
{
    return ":solve " + form.expression + " " + form.lower + " " + form.upper;
}

Result makeDifferentiate(const DifferentiateForm &form)
{
    Result result;
    if (form.expression.empty())
    {
        result.error = "Enter an expression to differentiate.";
        return result;
    }
    result.ok = true;
    result.expression = form.expression;
    return result;
}

std::string differentiateCommand(const DifferentiateForm &form)
{
    std::string command = ":diff " + form.expression;
    if (!form.point.empty())
        command += " " + form.point;
    return command;
}

Result makeSeries(const SeriesForm &form)
{
    Result result;
    if (form.term.empty())
    {
        result.error = "Enter a general term for the series.";
        return result;
    }
    result.ok = true;
    result.expression = form.term;
    return result;
}

std::string seriesCommand(const SeriesForm &form)
{
    return ":series " + form.term;
}

Result makeOde(const OdeForm &form)
{
    Result result;
    if (form.expression.empty())
    {
        result.error = "Enter an expression for y' = f(x, y).";
        return result;
    }
    if (form.x0.empty() || form.y0.empty() || form.x1.empty())
    {
        result.error = "Enter x0, y0 and the final x1.";
        return result;
    }
    result.ok = true;
    result.expression = form.expression;
    return result;
}

std::string odeCommand(const OdeForm &form)
{
    return ":ode45 " + form.expression + " " + form.x0 + " " + form.y0 + " " +
           form.x1;
}

} // namespace guided
