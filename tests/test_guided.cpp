// Headless tests for the UI-free guided-form model.
#include "../src/guided.h"
#include "../src/expression.h"
#include "../src/calculus.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int failures = 0;

void check(bool condition, const char *name)
{
    if (condition)
    {
        std::printf("ok    %s\n", name);
        return;
    }
    std::printf("FAIL  %s\n", name);
    ++failures;
}
}

int main()
{
    guided::CalculationForm form;
    form.left = "1+2";
    form.operation = guided::Operation::Multiply;
    form.right = "3*4";

    guided::Result result = guided::makeCalculation(form);
    check(result.ok, "calculation accepts complete fields");
    check(result.expression == "(1+2)*(3*4)", "calculation preserves operand grouping");

    math::Value value = math::evaluateExpression(result.expression);
    check(value.ok && std::fabs(value.number - 36.0) < 1e-9,
          "generated calculation evaluates through the engine");

    form.left.clear();
    result = guided::makeCalculation(form);
    check(!result.ok && !result.error.empty(), "empty operand returns a useful error");

    calc::SumResult sum = calc::summation([](double x) { return x * x; }, 1, 4);
    check(sum.ok && std::fabs(sum.value - 30.0) < 1e-9,
          "finite sum evaluates the term over inclusive bounds");
    sum = calc::summation([](double x) { return x; }, 4, 1);
    check(!sum.ok && !sum.error.empty(), "reversed sum bounds return an error");
    sum = calc::summation([](double x) { return x; }, 1, 4, 2);
    check(!sum.ok && !sum.error.empty(), "sum term cap returns an error");

    guided::SumForm sumForm;
    sumForm.term = "x^2";
    sumForm.first = 1;
    sumForm.last = 4;
    guided::Result sumPreview = guided::makeSum(sumForm);
    check(sumPreview.ok && sumPreview.expression == "x^2",
          "sum form accepts a term and inclusive bounds");
    check(guided::sumCommand(sumForm) == ":sum x^2 1 4",
          "sum form builds the shared console command");
    sumForm.term.clear();
    sumPreview = guided::makeSum(sumForm);
    check(!sumPreview.ok && !sumPreview.error.empty(),
          "empty sum term returns a useful error");
    sumForm.term = "x";
    sumForm.first = 4;
    sumForm.last = 1;
    sumPreview = guided::makeSum(sumForm);
    check(!sumPreview.ok && !sumPreview.error.empty(),
          "reversed sum form bounds return a useful error");

    guided::IntegralForm integralForm;
    integralForm.expression = "x^2";
    integralForm.lower = "0";
    integralForm.upper = "1";
    guided::Result integralPreview = guided::makeIntegral(integralForm);
    check(integralPreview.ok && integralPreview.expression == "x^2",
          "integral form accepts an expression and both bounds");
    check(guided::integralCommand(integralForm) == ":int x^2 0 1",
          "integral form builds the existing console command");
    integralForm.expression = "1/x^2";
    integralForm.lower = "1";
    integralForm.upper = "inf";
    check(guided::integralCommand(integralForm) == ":improper 1 inf 1/x^2",
          "infinite integral bounds use the step-by-step improper solver");
    integralForm.expression.clear();
    integralPreview = guided::makeIntegral(integralForm);
    check(!integralPreview.ok && !integralPreview.error.empty(),
          "empty integral expression returns a useful error");
    integralForm.expression = "x";
    integralForm.lower.clear();
    integralPreview = guided::makeIntegral(integralForm);
    check(!integralPreview.ok && !integralPreview.error.empty(),
          "empty integral lower bound returns a useful error");
    integralForm.expression = "x";
    integralForm.lower = "abc";
    integralForm.upper = "1";
    integralPreview = guided::makeIntegral(integralForm);
    check(!integralPreview.ok && !integralPreview.error.empty(),
          "non-numeric integral bounds return a useful error");

    guided::SolveForm solveForm;
    solveForm.expression = "x^2-2";
    solveForm.lower = "1";
    solveForm.upper = "3";
    guided::Result solvePreview = guided::makeSolve(solveForm);
    check(solvePreview.ok && guided::solveCommand(solveForm) == ":solve x^2-2 1 3",
          "solve form builds the existing root command");
    solveForm.lower.clear();
    solvePreview = guided::makeSolve(solveForm);
    check(!solvePreview.ok && !solvePreview.error.empty(),
          "empty solve lower bound returns a useful error");
    solveForm.lower = "abc";
    solvePreview = guided::makeSolve(solveForm);
    check(!solvePreview.ok && !solvePreview.error.empty(),
          "non-numeric solve bounds return a useful error");

    guided::DifferentiateForm differentiateForm;
    differentiateForm.expression = "x^3";
    differentiateForm.point = "2";
    guided::Result differentiatePreview = guided::makeDifferentiate(differentiateForm);
    check(differentiatePreview.ok &&
              guided::differentiateCommand(differentiateForm) == ":diff x^3 2",
          "differentiate form builds a numeric derivative command");
    differentiateForm.point = "abc";
    differentiatePreview = guided::makeDifferentiate(differentiateForm);
    check(!differentiatePreview.ok && !differentiatePreview.error.empty(),
          "non-numeric derivative point returns a useful error");
    differentiateForm.point.clear();
    check(guided::differentiateCommand(differentiateForm) == ":diff x^3",
          "empty differentiate point selects the symbolic command");
    differentiateForm.expression.clear();
    differentiatePreview = guided::makeDifferentiate(differentiateForm);
    check(!differentiatePreview.ok && !differentiatePreview.error.empty(),
          "empty differentiate expression returns a useful error");

    guided::SeriesForm seriesForm;
    seriesForm.term = "1/n^2";
    guided::Result seriesPreview = guided::makeSeries(seriesForm);
    check(seriesPreview.ok && seriesPreview.expression == "1/n^2",
          "series form accepts a general term in n");
    check(guided::seriesCommand(seriesForm) == ":series 1/n^2",
          "series form builds the existing convergence command");
    seriesForm.term.clear();
    seriesPreview = guided::makeSeries(seriesForm);
    check(!seriesPreview.ok && !seriesPreview.error.empty(),
          "empty series term returns a useful error");

    guided::OdeForm odeForm;
    odeForm.expression = "-y";
    odeForm.x0 = "0";
    odeForm.y0 = "1";
    odeForm.x1 = "1";
    guided::Result odePreview = guided::makeOde(odeForm);
    check(odePreview.ok && odePreview.expression == "-y",
          "ODE form accepts an expression and initial/final points");
    check(guided::odeCommand(odeForm) == ":ode45 -y 0 1 1",
          "ODE form builds the adaptive RK45 console command");
    odeForm.expression.clear();
    odePreview = guided::makeOde(odeForm);
    check(!odePreview.ok && !odePreview.error.empty(),
          "empty ODE expression returns a useful error");
    odeForm.expression = "-y";
    odeForm.x1.clear();
    odePreview = guided::makeOde(odeForm);
    check(!odePreview.ok && !odePreview.error.empty(),
          "empty ODE final point returns a useful error");
    odeForm.x1 = "1";
    odeForm.x0 = "abc";
    odePreview = guided::makeOde(odeForm);
    check(!odePreview.ok && !odePreview.error.empty(),
          "non-numeric ODE point returns a useful error");

    integralForm.expression = "x";
    integralForm.lower = "1x";
    integralForm.upper = "1";
    integralPreview = guided::makeIntegral(integralForm);
    check(!integralPreview.ok && !integralPreview.error.empty(),
          "integral bounds reject trailing junk");
    integralForm.lower = "-inf";
    check(guided::makeIntegral(integralForm).ok &&
              guided::integralCommand(integralForm) == ":improper -inf 1 x",
          "negative infinite integral bounds use the improper solver");

    solveForm.expression = "x^2-2";
    solveForm.lower = "inf";
    solveForm.upper = "3";
    solvePreview = guided::makeSolve(solveForm);
    check(!solvePreview.ok && !solvePreview.error.empty(),
          "solve bounds reject infinite values");

    differentiateForm.expression = "x^3";
    differentiateForm.point = "nan";
    differentiatePreview = guided::makeDifferentiate(differentiateForm);
    check(!differentiatePreview.ok && !differentiatePreview.error.empty(),
          "derivative point rejects NaN");

    odeForm.expression = "-y";
    odeForm.x0 = "0";
    odeForm.y0 = "2x";
    odeForm.x1 = "1";
    odePreview = guided::makeOde(odeForm);
    check(!odePreview.ok && !odePreview.error.empty(),
          "ODE points reject trailing junk");

    guided::GraphForm graph;
    graph.function = "x^2";
    graph.xMin = -2.0;
    graph.xMax = 3.0;
    guided::Result graphResult = guided::makeGraph(graph);
    check(graphResult.ok && graphResult.expression == "x^2",
          "graph form accepts a function and a valid range");

    graph.function.clear();
    graphResult = guided::makeGraph(graph);
    check(!graphResult.ok && !graphResult.error.empty(),
          "empty graph function returns a useful error");

    graph.function = "x^2";
    graph.xMin = 3.0;
    graph.xMax = -2.0;
    graphResult = guided::makeGraph(graph);
    check(!graphResult.ok && !graphResult.error.empty(),
          "reversed graph range returns a useful error");

    if (failures == 0)
    {
        std::printf("\nAll guided-form tests passed.\n");
        return 0;
    }
    std::printf("\n%d FAILURES\n", failures);
    return 1;
}
