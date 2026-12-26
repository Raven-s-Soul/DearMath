#include "guided_window.h"

#include "expression.h"
#include "guided.h"

#include <string>

namespace
{
const ImVec4 guidedAccent(0.30f, 0.65f, 0.95f, 1.00f);
const ImVec4 guidedError(1.00f, 0.40f, 0.35f, 1.00f);
const ImVec4 guidedSuccess(0.45f, 0.85f, 0.60f, 1.00f);

void drawStatus(const std::string &error, const std::string &result)
{
    if (!error.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, guidedError);
        ImGui::TextWrapped("%s", error.c_str());
        ImGui::PopStyleColor();
    }
    if (!result.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, guidedSuccess);
        ImGui::TextWrapped("%s", result.c_str());
        ImGui::PopStyleColor();
    }
}
}

void GuidedWindow::draw(Console &console, Graph &graph, bool &showGraph,
                        VarStore &vars, bool *p_open)
{
    ImGui::SetNextWindowSize(ImVec2(360, 460), ImGuiCond_FirstUseEver);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 8.0f));
    if (!ImGui::Begin("Guided", p_open))
    {
        ImGui::PopStyleVar(3);
        ImGui::End();
        return;
    }

    ImGui::TextUnformatted("DearMath guided workspace");
    ImGui::TextDisabled("Fill in the fields. No LaTeX needed.");
    ImGui::Separator();

    if (ImGui::BeginTabBar("##guided-tasks"))
    {
        if (ImGui::BeginTabItem("Sum"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawSum(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Series"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawSeries(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Integral"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawIntegral(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Solve"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawSolve(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Differentiate"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawDifferentiate(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("ODE"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawOde(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Graph"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawGraphForm(console, graph, showGraph);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Calculator (advanced)"))
        {
            if (ImGui::IsItemActivated()) { error_.clear(); result_.clear(); }
            drawCalculator(console, graph, showGraph, vars);
            drawStatus(error_, result_);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::PopStyleVar(3);
    ImGui::End();
}

void GuidedWindow::drawSum(Console &console, Graph &graph, bool &showGraph, VarStore &vars)
{
    guided::SumForm form;
    form.term = sumTerm_;
    form.first = sumFirst_;
    form.last = sumLast_;
    guided::Result preview = guided::makeSum(form);

    ImGui::TextUnformatted("Term f(x)");
    const bool termEnter = ImGui::InputTextWithHint(
        "##guided-sum-term", "e.g. 1/x or x^2", sumTerm_, IM_ARRAYSIZE(sumTerm_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Index bounds (inclusive)");
    ImGui::InputInt("##guided-sum-first", &sumFirst_);
    ImGui::SameLine();
    ImGui::InputInt("##guided-sum-last", &sumLast_);
    ImGui::TextDisabled("x is the summation index.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: sum of %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculateSum = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        const std::string command = guided::sumCommand(form);
        console.executeLine(command, graph, showGraph, vars);
        result_ = "Sum requested; see Console for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate sum", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (termEnter || clicked)
        calculateSum();
}

void GuidedWindow::drawSeries(Console &console, Graph &graph, bool &showGraph,
                              VarStore &vars)
{
    guided::SeriesForm form;
    form.term = seriesTerm_;
    guided::Result preview = guided::makeSeries(form);

    ImGui::TextUnformatted("General term a_n (use n as the index)");
    const bool termEnter = ImGui::InputTextWithHint(
        "##guided-series-term", "e.g. 1/n^2 or 1/2^n", seriesTerm_,
        IM_ARRAYSIZE(seriesTerm_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("The series starts at n = 1 and continues to infinity.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: convergence analysis of %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto analyze = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        console.executeLine(guided::seriesCommand(form), graph, showGraph, vars);
        result_ = "Series analysis requested; see Console for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Analyze series", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (termEnter || clicked)
        analyze();
}

void GuidedWindow::drawIntegral(Console &console, Graph &graph, bool &showGraph,
                                VarStore &vars)
{
    guided::IntegralForm form;
    form.expression = integralExpression_;
    form.lower = integralLower_;
    form.upper = integralUpper_;
    guided::Result preview = guided::makeIntegral(form);

    ImGui::TextUnformatted("Expression f(x)");
    const bool expressionEnter = ImGui::InputTextWithHint(
        "##guided-integral-expression", "e.g. x^2 or sin(x)",
        integralExpression_, IM_ARRAYSIZE(integralExpression_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Lower and upper bounds");
    ImGui::InputTextWithHint("##guided-integral-lower", "0 or -inf",
                             integralLower_, IM_ARRAYSIZE(integralLower_),
                             ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::InputTextWithHint("##guided-integral-upper", "1 or inf",
                             integralUpper_, IM_ARRAYSIZE(integralUpper_),
                             ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("Use inf or -inf for improper integrals.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: integral of %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculateIntegral = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        const std::string command = guided::integralCommand(form);
        console.executeLine(command, graph, showGraph, vars);
        result_ = "Integral requested; see Console for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate integral", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || clicked)
        calculateIntegral();
}

void GuidedWindow::drawSolve(Console &console, Graph &graph, bool &showGraph,
                             VarStore &vars)
{
    guided::SolveForm form;
    form.expression = solveExpression_;
    form.lower = solveLower_;
    form.upper = solveUpper_;
    guided::Result preview = guided::makeSolve(form);

    ImGui::TextUnformatted("Expression f(x) = 0");
    const bool expressionEnter = ImGui::InputTextWithHint(
        "##guided-solve-expression", "e.g. x^2-2", solveExpression_,
        IM_ARRAYSIZE(solveExpression_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Search interval");
    ImGui::InputTextWithHint("##guided-solve-lower", "lower bound", solveLower_,
                             IM_ARRAYSIZE(solveLower_));
    ImGui::SameLine();
    ImGui::InputTextWithHint("##guided-solve-upper", "upper bound", solveUpper_,
                             IM_ARRAYSIZE(solveUpper_));

    if (preview.ok)
        ImGui::TextDisabled("Preview: %s = 0 on [%s, %s]", preview.expression.c_str(),
                            form.lower.c_str(), form.upper.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto solve = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        console.executeLine(guided::solveCommand(form), graph, showGraph, vars);
        result_ = "Root search requested; see Console for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Find root", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || clicked)
        solve();
}

void GuidedWindow::drawDifferentiate(Console &console, Graph &graph, bool &showGraph,
                                     VarStore &vars)
{
    guided::DifferentiateForm form;
    form.expression = differentiateExpression_;
    form.point = differentiatePoint_;
    guided::Result preview = guided::makeDifferentiate(form);

    ImGui::TextUnformatted("Expression f(x)");
    const bool expressionEnter = ImGui::InputTextWithHint(
        "##guided-diff-expression", "e.g. x^3 or sin(x)", differentiateExpression_,
        IM_ARRAYSIZE(differentiateExpression_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Point (empty = symbolic derivative)");
    const bool pointEnter = ImGui::InputTextWithHint(
        "##guided-diff-point", "e.g. 2", differentiatePoint_,
        IM_ARRAYSIZE(differentiatePoint_), ImGuiInputTextFlags_EnterReturnsTrue);

    if (preview.ok)
    {
        if (form.point.empty())
            ImGui::TextDisabled("Preview: symbolic d/dx");
        else
            ImGui::TextDisabled("Preview: derivative at x = %s", form.point.c_str());
    }
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto differentiate = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        console.executeLine(guided::differentiateCommand(form), graph, showGraph, vars);
        result_ = "Differentiation requested; see Console for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Differentiate", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || pointEnter || clicked)
        differentiate();
}

void GuidedWindow::drawOde(Console &console, Graph &graph, bool &showGraph,
                           VarStore &vars)
{
    guided::OdeForm form;
    form.expression = odeExpression_;
    form.x0 = odeX0_;
    form.y0 = odeY0_;
    form.x1 = odeX1_;
    guided::Result preview = guided::makeOde(form);

    ImGui::TextUnformatted("Differential equation y' = f(x, y)");
    const bool expressionEnter = ImGui::InputTextWithHint(
        "##guided-ode-expression", "e.g. -y or x-y", odeExpression_,
        IM_ARRAYSIZE(odeExpression_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Initial point (x0, y0)");
    const bool x0Enter = ImGui::InputTextWithHint(
        "##guided-ode-x0", "x0", odeX0_, IM_ARRAYSIZE(odeX0_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool y0Enter = ImGui::InputTextWithHint(
        "##guided-ode-y0", "y0", odeY0_, IM_ARRAYSIZE(odeY0_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Final x value");
    const bool x1Enter = ImGui::InputTextWithHint(
        "##guided-ode-x1", "x1", odeX1_, IM_ARRAYSIZE(odeX1_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("Adaptive RK45; the solution is plotted in Graph.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: y' = %s; y(%s) = %s; solve to x = %s",
                            preview.expression.c_str(), form.x0.c_str(), form.y0.c_str(),
                            form.x1.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto solve = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            result_.clear();
            return;
        }
        console.executeLine(guided::odeCommand(form), graph, showGraph, vars);
        result_ = "ODE solution requested; see Console and Graph for the result.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Solve ODE", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || x0Enter || y0Enter || x1Enter || clicked)
        solve();
}

void GuidedWindow::drawCalculator(Console &console, Graph &graph, bool &showGraph,
                                  VarStore &vars)
{
    guided::CalculationForm form;
    form.left = left_;
    form.operation = static_cast<guided::Operation>(operation_);
    form.right = right_;
    guided::Result preview = guided::makeCalculation(form);

    ImGui::TextUnformatted("First value");
    const bool leftEnter = ImGui::InputTextWithHint(
        "##guided-left", "e.g. 2 or 1+2", left_, IM_ARRAYSIZE(left_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("Operation");
    const char *operations[] = {"Add (+)", "Subtract (-)", "Multiply (*)", "Divide (/)"};
    ImGui::Combo("##guided-operation", &operation_, operations, 4);
    ImGui::TextUnformatted("Second value");
    const bool rightEnter = ImGui::InputTextWithHint(
        "##guided-right", "e.g. 3 or 2*4", right_, IM_ARRAYSIZE(right_),
        ImGuiInputTextFlags_EnterReturnsTrue);

    if (preview.ok)
        ImGui::TextDisabled("Preview: %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculate = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            return;
        }
        math::Value value = math::evaluateExpression(preview.expression, vars.complexes());
        if (!value.ok)
        {
            error_ = value.error;
            result_.clear();
            return;
        }
        // Use the normal console path as well, so ans, logs and daemon state
        // behave exactly as they do for a typed expression.
        console.executeLine(preview.expression, graph, showGraph, vars);
        result_ = "Result: " + math::formatComplex(value.number, value.imag);
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if ((leftEnter || rightEnter || clicked) && preview.ok)
        calculate();
}

void GuidedWindow::drawGraphForm(Console &console, Graph &graph, bool &showGraph)
{
    guided::GraphForm form;
    form.function = function_;
    form.xMin = xMin_;
    form.xMax = xMax_;
    guided::Result preview = guided::makeGraph(form);

    ImGui::TextUnformatted("Function y = f(x)");
    const bool functionEnter = ImGui::InputTextWithHint(
        "##guided-function", "e.g. sin(x) or x^2", function_, IM_ARRAYSIZE(function_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextUnformatted("X range");
    ImGui::InputDouble("##guided-xmin", &xMin_, 0.1, 1.0, "%.6g");
    ImGui::SameLine();
    ImGui::InputDouble("##guided-xmax", &xMax_, 0.1, 1.0, "%.6g");

    if (preview.ok)
        ImGui::TextDisabled("Preview: y = %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto plot = [&]() {
        if (!preview.ok)
        {
            error_ = preview.error;
            return;
        }
        std::string graphError;
        if (!graph.setExpression(preview.expression, graphError))
        {
            error_ = graphError;
            result_.clear();
            return;
        }
        graph.setXRange(form.xMin, form.xMax);
        showGraph = true;
        console.loggerRef().log("guided> :plot " + preview.expression + " \n",
                                ImVec4(0.45f, 0.75f, 1.00f, 1.00f));
        result_ = "Graph updated.";
        error_.clear();
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Plot function", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if ((functionEnter || clicked) && preview.ok)
        plot();
}
