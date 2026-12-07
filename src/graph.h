#pragma once

#include "imgui.h"
#include "expression.h"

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

    const std::string &expressionText() const { return exprText_; }

private:
    void drawMenu();
    void drawCanvas(const ImVec2 &canvasPos, const ImVec2 &canvasSize);
    void handleInteraction(const ImVec2 &canvasPos, const ImVec2 &canvasSize);
    void resetView();
    static double niceStep(double range, int targetLines);

    std::string exprText_;
    math::Expression compiled_;
    std::string compileError_;
    bool inputDirty_ = false;

    // View window in graph coordinates.
    double xMin_ = -10.0, xMax_ = 10.0;
    double yMin_ = -10.0, yMax_ = 10.0;
    bool autoFitY_ = true;
    bool firstFrame_ = true;

    // Cached samples for the current canvas size (index = pixel column).
    std::vector<double> samples_;
};
