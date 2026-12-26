#include "guided.h"

#include <cmath>
#include <cstdlib>

namespace guided
{

namespace
{
bool parseNumericToken(const std::string &text, double &value, bool allowInfinity)
{
    if (text.empty())
        return false;
    char *end = nullptr;
    value = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || end != text.c_str() + text.size() || std::isnan(value))
        return false;
    return allowInfinity || std::isfinite(value);
}

bool isInfiniteBound(const std::string &text)
{
    double value = 0.0;
    return parseNumericToken(text, value, true) && std::isinf(value);
}

} // anonymous namespace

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
    double lower = 0.0;
    double upper = 0.0;
    if (!parseNumericToken(form.lower, lower, true) ||
        !parseNumericToken(form.upper, upper, true))
    {
        result.error = "Integral bounds must be finite numbers, inf or -inf.";
        return result;
    }
    result.ok = true;
    result.expression = form.expression;
    return result;
}

std::string integralCommand(const IntegralForm &form)
{
    if (isInfiniteBound(form.lower) || isInfiniteBound(form.upper))
        return ":improper " + form.lower + " " + form.upper + " " + form.expression;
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
    double lower = 0.0;
    double upper = 0.0;
    if (!parseNumericToken(form.lower, lower, false) ||
        !parseNumericToken(form.upper, upper, false))
    {
        result.error = "Root-search bounds must be finite numbers.";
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
    if (!form.point.empty())
    {
        double point = 0.0;
        if (!parseNumericToken(form.point, point, false))
        {
            result.error = "The differentiation point must be a finite number.";
            return result;
        }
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
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    if (!parseNumericToken(form.x0, x0, false) ||
        !parseNumericToken(form.y0, y0, false) ||
        !parseNumericToken(form.x1, x1, false))
    {
        result.error = "ODE initial and final points must be finite numbers.";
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
