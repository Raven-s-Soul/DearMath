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
        if (ImGui::BeginTabItem("Calculator"))
        {
            drawCalculator(console, graph, showGraph, vars);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Graph"))
        {
            drawGraphForm(console, graph, showGraph);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Spacing();
    drawStatus(error_, result_);
    ImGui::PopStyleVar(3);
    ImGui::End();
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
