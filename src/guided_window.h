#pragma once

#include "imgui.h"
#include "console.h"
#include "graph.h"
#include "vars.h"

#include <string>
#include <vector>

// A task-based human interface. It builds expressions with the UI-free guided
// model and delegates evaluation/plotting to the existing Console and Graph.
class GuidedWindow
{
public:
    void draw(Console &console, Graph &graph, bool &showGraph, VarStore &vars,
              bool *p_open);

private:
    void drawSum(Console &console, Graph &graph, bool &showGraph, VarStore &vars);
    void drawSeries(Console &console, Graph &graph, bool &showGraph, VarStore &vars);
    void drawIntegral(Console &console, Graph &graph, bool &showGraph,
                      VarStore &vars);
    void drawSolve(Console &console, Graph &graph, bool &showGraph, VarStore &vars);
    void drawDifferentiate(Console &console, Graph &graph, bool &showGraph,
                           VarStore &vars);
    void drawOde(Console &console, Graph &graph, bool &showGraph, VarStore &vars);
    void drawCalculator(Console &console, Graph &graph, bool &showGraph,
                        VarStore &vars);
    void drawGraphForm(Console &console, Graph &graph, bool &showGraph);
    void runCommand(const std::string &command, Console &console, Graph &graph,
                    bool &showGraph, VarStore &vars);
    void clearFeedback();
    void drawSteps();

    struct StepLine
    {
        std::string text;
        ImVec4 color;
    };

    char sumTerm_[256] = "x^2";
    int sumFirst_ = 1;
    int sumLast_ = 10;
    char seriesTerm_[256] = "1/n^2";
    char integralExpression_[256] = "x^2";
    char integralLower_[64] = "0";
    char integralUpper_[64] = "1";
    char solveExpression_[256] = "x^2-2";
    char solveLower_[64] = "1";
    char solveUpper_[64] = "3";
    char differentiateExpression_[256] = "x^3";
    char differentiatePoint_[64] = "2";
    char odeExpression_[256] = "-y";
    char odeX0_[64] = "0";
    char odeY0_[64] = "1";
    char odeX1_[64] = "1";
    char left_[128] = "";
    char right_[128] = "";
    int operation_ = 0;
    int task_ = 0;
    char function_[256] = "";
    double xMin_ = -10.0;
    double xMax_ = 10.0;
    std::string error_;
    std::string result_;
    std::vector<StepLine> steps_;
};
