#pragma once

#include "imgui.h"
#include "expression.h"
#include "vars.h"

#include <string>
#include <vector>

// Graph window: plots y = f(x) with grid, axes, wheel zoom and drag pan.
class Graph
{
public:
    // Draw the window. p_open follows the menu toggle state.
    void draw(bool *p_open);

    // Compile and load a new expression; returns false and fills error on failure.
    bool setExpression(const std::string &expr, std::string &error);

    // Set the view window directly (console :range command).
    void setRange(double x0, double x1, double y0, double y1)
    {
        xMin_ = x0;
        xMax_ = x1;
        yMin_ = y0;
        yMax_ = y1;
        autoFitY_ = false;
    }

    // Point at the shared variable store: values used by the plotted
    // expression are re-baked automatically whenever the store changes.
    void setVarStore(VarStore *store) { vars_ = store; }

    // Point series overlay (e.g. the curve computed by :ode), drawn in
    // orange on top of the function curve. Cleared by the next :plot.
    void setSeries(std::vector<std::pair<double, double>> points)
    {
        series_ = std::move(points);
    }
    bool hasSeries() const { return !series_.empty(); }

    const std::string &expressionText() const { return exprText_; }

private:
    void drawMenu();
    void exportPng(); // View menu -> save current expression/view as PNG
    std::string exportMsg_;
    void drawCanvas(const ImVec2 &canvasPos, const ImVec2 &canvasSize);
    void handleInteraction(const ImVec2 &canvasPos, const ImVec2 &canvasSize);
    void resetView();
    // Recompile exprText_ with the current variable values baked in.
    bool compileNow();
    static double niceStep(double range, int targetLines);

    // Pi-family x-axis steps (pi/12 .. 64pi) used when the plotted
    // expression contains trig functions; ticks are then labeled as exact
    // multiples of pi (pi/2, 3pi/4, -2pi...).
    struct PiStep { int num; int den; };
    static PiStep piStep(double range, int targetLines);
    static std::string piLabel(long long n, PiStep s);
    bool trigMode_ = false;

    std::string exprText_;
    math::Expression compiled_;
    std::string compileError_;
    bool inputDirty_ = false;
    bool showDeriv_ = false; // View menu: overlay f'(x) (numerical)

    VarStore *vars_ = nullptr;
    unsigned long long varsVersion_ = 0; // store version at last compile

    // Optional polyline overlay from computed results (:ode).
    std::vector<std::pair<double, double>> series_;

    // View window in graph coordinates.
    double xMin_ = -10.0, xMax_ = 10.0;
    double yMin_ = -10.0, yMax_ = 10.0;
    bool autoFitY_ = true;
    bool firstFrame_ = true;

    // Cached samples for the current canvas size (index = pixel column).
    std::vector<double> samples_;
};
