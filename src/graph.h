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

    // Change only the horizontal window, preserving the current Y view.
    void setXRange(double x0, double x1)
    {
        xMin_ = x0;
        xMax_ = x1;
    }

    // Point at the shared variable store: values used by the plotted
    // expression are re-baked automatically whenever the store changes.
    void setVarStore(VarStore *store) { vars_ = store; }

    // Extra static polylines drawn alongside the live curve: the :ode
    // overlay and every curve stacked by :hold on. Each carries its own
    // colour and legend label; the next plain :plot replaces the graph.
    struct Series
    {
        std::vector<std::pair<double, double>> pts;
        ImVec4 color;
        std::string label;
    };

    // Legacy single-overlay path (:ode): replaces everything extra with
    // one orange series, exactly as before.
    void setSeries(std::vector<std::pair<double, double>> points)
    {
        Series s;
        s.pts = std::move(points);
        s.color = ImVec4(1.00f, 0.60f, 0.20f, 1.00f);
        s.label = ":ode series";
        extra_.push_back(std::move(s));
    }
    bool hasSeries() const { return !extra_.empty(); }
    size_t seriesCount() const { return extra_.size(); }
    void clearSeries() { extra_.clear(); }

    // :hold on paths: append a computed point series, or sample the given
    // y = f(x) expression across the current view and append it. Colour is
    // picked from a fixed palette by insertion order.
    void addPointSeries(const std::vector<std::pair<double, double>> &points,
                        const std::string &label);
    bool addFunctionSeries(const std::string &expr, std::string &error);
    static ImVec4 paletteColor(size_t i);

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

    // Extra polylines (computed overlays + :hold on stacked curves).
    std::vector<Series> extra_;

    // View window in graph coordinates.
    double xMin_ = -10.0, xMax_ = 10.0;
    double yMin_ = -10.0, yMax_ = 10.0;
    bool autoFitY_ = true;
    bool firstFrame_ = true;

    // Cached samples for the current canvas size (index = pixel column).
    std::vector<double> samples_;
};
