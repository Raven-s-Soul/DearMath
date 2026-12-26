// Headless tests for the UI-free guided-form model.
#include "../src/guided.h"
#include "../src/expression.h"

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
