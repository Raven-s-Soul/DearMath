#include "guided_window.h"

#include "expression.h"
#include "guided.h"

#include <string>

namespace
{
const ImVec4 guidedAccent(0.30f, 0.65f, 0.95f, 1.00f);
const ImVec4 guidedError(1.00f, 0.40f, 0.35f, 1.00f);
const ImVec4 guidedSuccess(0.45f, 0.85f, 0.60f, 1.00f);

bool isErrorColor(const ImVec4 &color)
{
    return color.x > 0.90f && color.y < 0.50f && color.z < 0.50f;
}

std::string displayLine(std::string text)
{
    while (!text.empty() &&
           (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ||
            text.back() == '\t'))
        text.pop_back();
    return text;
}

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
    ImGui::SetNextWindowSize(ImVec2(460, 700), ImGuiCond_FirstUseEver);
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

    ImGui::TextUnformatted("Calculation blocks");
    ImGui::TextDisabled("Choose a block. The form and steps stay in this panel.");
    const float columnWidth =
        (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const char *labels[] = {"Sum", "Series", "Integral", "Solve",
                            "Differentiate", "ODE", "Graph", "Block calculator"};
    for (int i = 0; i < 8; ++i)
    {
        ImGui::PushID(i);
        if (task_ == i)
            ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
        const bool selected = ImGui::Button(labels[i], ImVec2(columnWidth, 30.0f));
        if (task_ == i)
            ImGui::PopStyleColor();
        if (selected && task_ != i)
        {
            task_ = i;
            clearFeedback();
        }
        ImGui::PopID();
        if (i % 2 == 0)
            ImGui::SameLine();
    }
    ImGui::Separator();

    switch (task_)
    {
    case 0:
        drawSum(console, graph, showGraph, vars);
        break;
    case 1:
        drawSeries(console, graph, showGraph, vars);
        break;
    case 2:
        drawIntegral(console, graph, showGraph, vars);
        break;
    case 3:
        drawSolve(console, graph, showGraph, vars);
        break;
    case 4:
        drawDifferentiate(console, graph, showGraph, vars);
        break;
    case 5:
        drawOde(console, graph, showGraph, vars);
        break;
    case 6:
        drawGraphForm(console, graph, showGraph);
        break;
    case 7:
        drawCalculator(console, graph, showGraph, vars);
        break;
    default:
        task_ = 0;
        drawSum(console, graph, showGraph, vars);
        break;
    }
    drawStatus(error_, result_);
    drawSteps();

    ImGui::PopStyleVar(3);
    ImGui::End();
}

void GuidedWindow::clearFeedback()
{
    error_.clear();
    result_.clear();
    steps_.clear();
}

void GuidedWindow::runCommand(const std::string &command, Console &console,
                              Graph &graph, bool &showGraph, VarStore &vars)
{
    clearFeedback();
    const auto &messages = console.loggerRef().messages();
    const size_t first = messages.size();
    console.executeLine(command, graph, showGraph, vars);

    bool failed = false;
    for (size_t i = first; i < messages.size(); ++i)
    {
        const LogMessage &message = messages[i];
        const std::string text = displayLine(message.message);
        if (text.empty())
            continue;
        steps_.push_back({text, message.color});
        failed = failed || isErrorColor(message.color);
    }

    if (failed)
        error_ = "Command failed; see the result and steps below.";
    else if (steps_.empty())
        result_ = "Command completed; see Console for details.";
    else
        result_ = "Completed; result and steps are shown below.";
}

void GuidedWindow::drawSteps()
{
    if (steps_.empty())
        return;
    ImGui::Separator();
    ImGui::TextUnformatted("Last result and steps");
    for (const StepLine &step : steps_)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, step.color);
        ImGui::TextWrapped("%s", step.text.c_str());
        ImGui::PopStyleColor();
    }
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
    const bool firstEnter = ImGui::InputInt(
        "##guided-sum-first", &sumFirst_, 1, 100, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool lastEnter = ImGui::InputInt(
        "##guided-sum-last", &sumLast_, 1, 100, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("x is the summation index.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: sum of %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculateSum = [&]() {
        if (!preview.ok)
        {
            clearFeedback();
            error_ = preview.error;
            return;
        }
        const std::string command = guided::sumCommand(form);
        runCommand(command, console, graph, showGraph, vars);
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate sum", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (termEnter || firstEnter || lastEnter || clicked)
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
            clearFeedback();
            error_ = preview.error;
            return;
        }
        runCommand(guided::seriesCommand(form), console, graph, showGraph, vars);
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
    const bool lowerEnter = ImGui::InputTextWithHint(
        "##guided-integral-lower", "0 or -inf", integralLower_, IM_ARRAYSIZE(integralLower_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool upperEnter = ImGui::InputTextWithHint(
        "##guided-integral-upper", "1 or inf", integralUpper_, IM_ARRAYSIZE(integralUpper_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("Use inf or -inf for improper integrals.");

    if (preview.ok)
        ImGui::TextDisabled("Preview: integral of %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculateIntegral = [&]() {
        if (!preview.ok)
        {
            clearFeedback();
            error_ = preview.error;
            return;
        }
        const std::string command = guided::integralCommand(form);
        runCommand(command, console, graph, showGraph, vars);
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate integral", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || lowerEnter || upperEnter || clicked)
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
    const bool lowerEnter = ImGui::InputTextWithHint(
        "##guided-solve-lower", "lower bound", solveLower_, IM_ARRAYSIZE(solveLower_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool upperEnter = ImGui::InputTextWithHint(
        "##guided-solve-upper", "upper bound", solveUpper_, IM_ARRAYSIZE(solveUpper_),
        ImGuiInputTextFlags_EnterReturnsTrue);

    if (preview.ok)
        ImGui::TextDisabled("Preview: %s = 0 on [%s, %s]", preview.expression.c_str(),
                            form.lower.c_str(), form.upper.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto solve = [&]() {
        if (!preview.ok)
        {
            clearFeedback();
            error_ = preview.error;
            return;
        }
        runCommand(guided::solveCommand(form), console, graph, showGraph, vars);
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Find root", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (expressionEnter || lowerEnter || upperEnter || clicked)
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
            clearFeedback();
            error_ = preview.error;
            return;
        }
        runCommand(guided::differentiateCommand(form), console, graph, showGraph, vars);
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
            clearFeedback();
            error_ = preview.error;
            return;
        }
        runCommand(guided::odeCommand(form), console, graph, showGraph, vars);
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

    ImGui::TextUnformatted("Block calculator");
    ImGui::TextDisabled("Build A -> operation -> B without typing a command.");
    ImGui::TextUnformatted("BLOCK 1  Left value (A)");
    ImGui::BeginChild("##guided-left-block", ImVec2(0.0f, 58.0f), true);
    const bool leftEnter = ImGui::InputTextWithHint(
        "##guided-left", "e.g. 2 or 1+2", left_, IM_ARRAYSIZE(left_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::EndChild();
    ImGui::TextUnformatted("BLOCK 2  Operation");
    ImGui::BeginChild("##guided-operation-block", ImVec2(0.0f, 58.0f), true);
    const char *operations[] = {"Add (+)", "Subtract (-)", "Multiply (*)", "Divide (/)"};
    ImGui::Combo("##guided-operation", &operation_, operations, 4);
    ImGui::EndChild();
    ImGui::TextUnformatted("BLOCK 3  Right value (B)");
    ImGui::BeginChild("##guided-right-block", ImVec2(0.0f, 58.0f), true);
    const bool rightEnter = ImGui::InputTextWithHint(
        "##guided-right", "e.g. 3 or 2*4", right_, IM_ARRAYSIZE(right_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::EndChild();
    ImGui::TextDisabled("Output = A operation B");

    if (preview.ok)
        ImGui::TextDisabled("Preview: %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto calculate = [&]() {
        if (!preview.ok)
        {
            clearFeedback();
            error_ = preview.error;
            return;
        }
        math::Value value = math::evaluateExpression(preview.expression, vars.complexes());
        if (!value.ok)
        {
            clearFeedback();
            error_ = value.error;
            return;
        }
        // Use the normal console path as well, so ans, logs and daemon state
        // behave exactly as they do for a typed expression.
        runCommand(preview.expression, console, graph, showGraph, vars);
        if (!error_.empty())
        {
            result_.clear();
            return;
        }
        result_ = "Result: " + math::formatComplex(value.number, value.imag);
    };

    ImGui::BeginDisabled(!preview.ok);
    ImGui::PushStyleColor(ImGuiCol_Button, guidedAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.75f, 1.00f, 1.00f));
    const bool clicked = ImGui::Button("Calculate", ImVec2(-1.0f, 0.0f));
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    if (leftEnter || rightEnter || clicked)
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
    const bool xMinEnter = ImGui::InputDouble(
        "##guided-xmin", &xMin_, 0.1, 1.0, "%.6g", ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool xMaxEnter = ImGui::InputDouble(
        "##guided-xmax", &xMax_, 0.1, 1.0, "%.6g", ImGuiInputTextFlags_EnterReturnsTrue);

    if (preview.ok)
        ImGui::TextDisabled("Preview: y = %s", preview.expression.c_str());
    else
        ImGui::TextDisabled("%s", preview.error.c_str());

    auto plot = [&]() {
        if (!preview.ok)
        {
            clearFeedback();
            error_ = preview.error;
            return;
        }
        std::string graphError;
        if (!graph.setExpression(preview.expression, graphError))
        {
            clearFeedback();
            error_ = graphError;
            return;
        }
        clearFeedback();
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
    if (functionEnter || xMinEnter || xMaxEnter || clicked)
        plot();
}
