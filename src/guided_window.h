#pragma once

#include "imgui.h"
#include "console.h"
#include "graph.h"
#include "vars.h"

#include <string>

// A task-based human interface. It builds expressions with the UI-free guided
// model and delegates evaluation/plotting to the existing Console and Graph.
class GuidedWindow
{
public:
    void draw(Console &console, Graph &graph, bool &showGraph, VarStore &vars,
              bool *p_open);

private:
    void drawCalculator(Console &console, Graph &graph, bool &showGraph,
                        VarStore &vars);
    void drawGraphForm(Console &console, Graph &graph, bool &showGraph);

    char left_[128] = "";
    char right_[128] = "";
    int operation_ = 0;
    char function_[256] = "";
    double xMin_ = -10.0;
    double xMax_ = 10.0;
    std::string error_;
    std::string result_;
};
