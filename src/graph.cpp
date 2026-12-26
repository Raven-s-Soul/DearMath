#include "graph.h"
#include "plotpng.h"

#include <fstream>

#include <algorithm>
#include <cstdio>
#include <limits>
#include <numeric>
#include <cmath>

bool Graph::compileNow()
{
    compiled_.clear();
    compileError_.clear();
    if (exprText_.empty())
        return true;
    if (!compiled_.compile(exprText_, true,
                           vars_ ? &vars_->values() : nullptr, compileError_))
        return false;
    varsVersion_ = vars_ ? vars_->version() : 0;
    return true;
}

bool Graph::setExpression(const std::string &expr, std::string &error)
{
    exprText_ = expr;
    trigMode_ = expr.find("sin") != std::string::npos || expr.find("cos") != std::string::npos ||
                expr.find("tan") != std::string::npos;
    extra_.clear(); // a fresh function drops overlays and :hold curves
    inputDirty_ = true;
    if (!compileNow())
    {
        error = compileError_;
        return false;
    }
    return true;
}

ImVec4 Graph::paletteColor(size_t i)
{
    // Fixed cycle, chosen to stay readable on the dark canvas.
    static const ImVec4 pal[] = {
        ImVec4(0.35f, 0.85f, 1.00f, 1.00f), // cyan
        ImVec4(1.00f, 0.50f, 0.85f, 1.00f), // pink
        ImVec4(1.00f, 0.85f, 0.30f, 1.00f), // yellow
        ImVec4(0.45f, 1.00f, 0.55f, 1.00f), // green
        ImVec4(0.75f, 0.55f, 1.00f, 1.00f), // violet
        ImVec4(1.00f, 0.60f, 0.20f, 1.00f), // orange
    };
    return pal[i % (sizeof(pal) / sizeof(pal[0]))];
}

void Graph::addPointSeries(const std::vector<std::pair<double, double>> &points,
                           const std::string &label)
{
    Series s;
    s.pts = points;
    s.color = paletteColor(extra_.size());
    s.label = label;
    extra_.push_back(std::move(s));
}

bool Graph::addFunctionSeries(const std::string &expr, std::string &error)
{
    math::Expression e;
    if (!e.compile(expr, true, vars_ ? &vars_->values() : nullptr, error))
        return false;
    // Sample one point per half pixel column of the current view; NaN
    // values become line breaks, mirroring how the live curve is drawn.
    const int count = 600;
    Series s;
    s.color = paletteColor(extra_.size());
    s.label = "y = " + expr;
    s.pts.reserve(count);
    for (int i = 0; i < count; ++i)
    {
        double x = xMin_ + (xMax_ - xMin_) * (double(i) + 0.5) / count;
        bool ok = false;
        double y = e.evaluate(x, ok);
        s.pts.emplace_back(x, ok && std::isfinite(y) ? y : std::nan(""));
    }
    extra_.push_back(std::move(s));
    return true;
}

void Graph::resetView()
{
    xMin_ = -10.0;
    xMax_ = 10.0;
    yMin_ = -10.0;
    yMax_ = 10.0;
    autoFitY_ = true;
}

// step = pi * num/den from a fixed family; pick the member closest (in log)
// to range/targetLines. Labels divide by gcd so 2*(pi/4) prints as pi/2.
Graph::PiStep Graph::piStep(double range, int targetLines)
{
    static const PiStep fam[] = {{1, 12}, {1, 6}, {1, 4}, {1, 3}, {1, 2}, {1, 1},
                                 {2, 1}, {4, 1}, {8, 1}, {16, 1}, {32, 1}, {64, 1}};
    const double want = range / (targetLines > 0 ? targetLines : 1);
    PiStep best = fam[0];
    double bestErr = 1e30;
    for (const PiStep &p : fam)
    {
        const double v = 3.14159265358979323846 * p.num / p.den;
        const double err = std::fabs(std::log(v / want));
        if (err < bestErr)
        {
            bestErr = err;
            best = p;
        }
    }
    return best;
}

std::string Graph::piLabel(long long n, PiStep s)
{
    long long num = n * s.num;
    long long den = s.den;
    if (num == 0)
        return "0";
    long long a = num < 0 ? -num : num;
    long long g = std::gcd(a, den);
    a /= g;
    den /= g;
    std::string sign = num < 0 ? "-" : "";
    if (den == 1)
        return a == 1 ? sign + "pi" : sign + std::to_string(a) + "pi";
    return (a == 1 ? sign + "pi" : sign + std::to_string(a) + "pi") + "/" + std::to_string(den);
}

double Graph::niceStep(double range, int targetLines)
{
    if (range <= 0.0 || !std::isfinite(range))
        return 1.0;
    double rough = range / double(targetLines);
    double pow10 = std::pow(10.0, std::floor(std::log10(rough)));
    double frac = rough / pow10;
    double mult = 10.0;
    if (frac <= 1.0)
        mult = 1.0;
    else if (frac <= 2.0)
        mult = 2.0;
    else if (frac <= 5.0)
        mult = 5.0;
    return mult * pow10;
}

void Graph::draw(bool *p_open)
{
    ImGui::SetNextWindowSize(ImVec2(640, 480), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Graph", p_open, ImGuiWindowFlags_MenuBar))
    {
        ImGui::End();
        return;
    }

    drawMenu();

    // Variable edits re-bake values at compile time: silently recompile
    // whenever the shared store changed since our last compile.
    if (vars_ && !exprText_.empty() && vars_->version() != varsVersion_)
        compileNow();

    // Expression input; recompile on change (parsing is cheap).
    static char exprBuf[512];
    if (firstFrame_ || inputDirty_)
    {
        snprintf(exprBuf, sizeof(exprBuf), "%s", exprText_.c_str());
        inputDirty_ = false;
        firstFrame_ = false;
    }

    ImGui::AlignTextToFramePadding();
    ImGui::Text("y =");
    ImGui::SameLine();
    ImGui::PushItemWidth(-1);
    if (ImGui::InputText("##expr", exprBuf, sizeof(exprBuf)))
    {
        exprText_ = exprBuf;
        compileNow();
    }
    ImGui::PopItemWidth();

    if (!exprText_.empty() && !compileError_.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", compileError_.c_str());
    if (!exportMsg_.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", exportMsg_.c_str());
        exportMsg_.clear();
    }

    drawCanvas(ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail());

    ImGui::End();
}

void Graph::drawMenu()
{
    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("View"))
        {
            ImGui::Checkbox("Auto-fit Y", &autoFitY_);
            ImGui::Checkbox("Show f'(x)", &showDeriv_);
            if (seriesCount() > 0)
            {
                char lbl[64];
                std::snprintf(lbl, sizeof(lbl), "Clear stacked curves (%zu)", seriesCount());
                if (ImGui::MenuItem(lbl))
                    clearSeries();
            }
            if (ImGui::MenuItem("Reset view"))
                resetView();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Export"))
        {
            if (ImGui::MenuItem("Save PNG"))
                exportPng();
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
}

void Graph::exportPng()
{
    if (!compiled_.isValid())
    {
        exportMsg_ = "nothing plotted to export";
        return;
    }
    plot::Range r;
    r.trig = trigMode_;
    r.xmin = xMin_;
    r.xmax = xMax_;
    std::string err;
    const bool ok = plot::saveCurvePng(
        "dearmath_plot.png",
        [&](double x) {
            bool eok = false;
            double y = compiled_.evaluate(x, eok);
            return eok ? y : std::numeric_limits<double>::quiet_NaN();
        },
        r, err);
    exportMsg_ = ok ? "saved dearmath_plot.png" : ("export failed: " + err);
}

void Graph::handleInteraction(const ImVec2 &canvasPos, const ImVec2 &canvasSize)
{
    const ImGuiIO &io = ImGui::GetIO();

    if (ImGui::IsWindowHovered())
    {
        // Wheel zoom centered on cursor.
        if (io.MouseWheel != 0.0f)
        {
            double fx = (io.MousePos.x - canvasPos.x) / canvasSize.x;
            double fy = (io.MousePos.y - canvasPos.y) / canvasSize.y;
            double cx = xMin_ + fx * (xMax_ - xMin_);
            double cy = yMax_ - fy * (yMax_ - yMin_);

            double f = std::pow(1.15, double(io.MouseWheel)); // >1 zoom in
            xMin_ = cx - (cx - xMin_) / f;
            xMax_ = cx + (xMax_ - cx) / f;
            if (!autoFitY_)
            {
                yMin_ = cy - (cy - yMin_) / f;
                yMax_ = cy + (yMax_ - cy) / f;
            }
        }

        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            resetView();
    }

    // Drag pan (keep dragging even when the cursor leaves the canvas).
    static bool panning = false;
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        panning = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        panning = false;

    if (panning && io.MouseDelta.x != 0.0f)
    {
        double gx = (xMax_ - xMin_) / double(canvasSize.x);
        xMin_ -= io.MouseDelta.x * gx;
        xMax_ -= io.MouseDelta.x * gx;
    }
    if (panning && io.MouseDelta.y != 0.0f && !autoFitY_)
    {
        double gy = (yMax_ - yMin_) / double(canvasSize.y);
        yMin_ += io.MouseDelta.y * gy;
        yMax_ += io.MouseDelta.y * gy;
    }
}

void Graph::drawCanvas(const ImVec2 &canvasPos, const ImVec2 &canvasSize)
{
    ImGui::BeginChild("##canvas", canvasSize, true);
    handleInteraction(canvasPos, canvasSize);

    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float w = canvasSize.x;
    const float h = canvasSize.y;
    if (w >= 2.0f && h >= 2.0f)
    {
        // Sample the curve once per pixel column.
        size_t count = static_cast<size_t>(w);
        samples_.assign(count, std::nan(""));
        if (compiled_.isValid())
        {
            double gx = (xMax_ - xMin_) / w;
            for (size_t i = 0; i < count; ++i)
            {
                bool ok = false;
                double x = xMin_ + (double(i) + 0.5) * gx;
                double y = compiled_.evaluate(x, ok);
                samples_[i] = ok ? y : std::nan("");
            }
        }

        // Optional Y auto-fit from the visible samples.
        if (autoFitY_ && compiled_.isValid())
        {
            double lo = std::numeric_limits<double>::quiet_NaN(), hi = std::numeric_limits<double>::quiet_NaN();
            for (double s : samples_)
            {
                if (!std::isfinite(s))
                    continue;
                if (!std::isfinite(lo) || s < lo)
                    lo = s;
                if (!std::isfinite(hi) || s > hi)
                    hi = s;
            }
            if (std::isfinite(lo) && std::isfinite(hi))
            {
                if (hi - lo < 1e-9)
                {
                    lo -= 1.0;
                    hi += 1.0;
                }
                double pad = (hi - lo) * 0.08;
                yMin_ = lo - pad;
                yMax_ = hi + pad;
            }
        }

        const double gx = (xMax_ - xMin_) / w;
        const double gy = (yMax_ - yMin_) / h;
        auto toScreenX = [&](double x) { return canvasPos.x + float((x - xMin_) / gx); };
        auto toScreenY = [&](double y) { return canvasPos.y + float((yMax_ - y) / gy); };

        dl->PushClipRect(canvasPos, ImVec2(canvasPos.x + w, canvasPos.y + h), true);

        // Grid lines with labels.
        double stepX = niceStep(xMax_ - xMin_, 6);
        double stepY = niceStep(yMax_ - yMin_, 5);
        const float fontSize = ImGui::GetFontSize();
        const float labelSize = fontSize * 1.35f;
        const ImColor labelColor(1.0f, 1.0f, 1.0f, 0.82f);

        // Trig plots live on multiples of pi: exact labels, not 1.5708.
        PiStep pis{0, 1};
        if (trigMode_)
        {
            pis = piStep(xMax_ - xMin_, 6);
            stepX = 3.14159265358979323846 * pis.num / pis.den;
        }

        for (double x = std::ceil(xMin_ / stepX) * stepX; x <= xMax_; x += stepX)
        {
            float sx = toScreenX(x);
            bool axis = std::fabs(x) < stepX * 0.5;
            dl->AddLine(ImVec2(sx, canvasPos.y), ImVec2(sx, canvasPos.y + h),
                        axis ? ImColor(1.0f, 1.0f, 1.0f, 0.35f) : ImColor(1.0f, 1.0f, 1.0f, 0.08f), axis ? 1.5f : 1.0f);
            if (!axis)
            {
                std::string label = trigMode_
                    ? piLabel(std::llround(x / stepX), pis)
                    : math::formatNumber(x);
                dl->AddText(ImGui::GetFont(), labelSize,
                            ImVec2(sx + 3.0f, canvasPos.y + h - labelSize - 2.0f),
                            labelColor, label.c_str());
            }
        }
        for (double y = std::ceil(yMin_ / stepY) * stepY; y <= yMax_; y += stepY)
        {
            float sy = toScreenY(y);
            bool axis = std::fabs(y) < stepY * 0.5;
            dl->AddLine(ImVec2(canvasPos.x, sy), ImVec2(canvasPos.x + w, sy),
                        axis ? ImColor(1.0f, 1.0f, 1.0f, 0.35f) : ImColor(1.0f, 1.0f, 1.0f, 0.08f), axis ? 1.5f : 1.0f);
            if (!axis && std::fabs(y) > stepY * 0.01)
                dl->AddText(ImGui::GetFont(), labelSize, ImVec2(canvasPos.x + 3.0f, sy + 2.0f),
                            labelColor, math::formatNumber(y).c_str());
        }

        // Curve: break the path at NaN and at asymptote-sized jumps.
        // A jump breaks when it spans more than a full panel with the two
        // neighbours on opposite outside edges (asymptote signature), or is
        // simply enormous (>3 panels): steep-but-continuous runs stay joined.
        const double winY = yMax_ - yMin_;
        auto breaksPath = [&](double y, double prevY)
        {
            double jump = std::fabs(y - prevY);
            if (jump > winY * 3.0)
                return true;
            if (jump > winY * 1.0)
            {
                bool yAbove = y > yMax_, yBelow = y < yMin_;
                bool pAbove = prevY > yMax_, pBelow = prevY < yMin_;
                if ((yAbove && pBelow) || (yBelow && pAbove))
                    return true;
            }
            return false;
        };
        auto drawPolyline = [&](const std::vector<double> &vals, const ImColor &col, float thick)
        {
            bool drawing = false;
            double prevY = 0.0;
            for (size_t i = 0; i < count; ++i)
            {
                double y = vals[i];
                if (!std::isfinite(y) || (drawing && breaksPath(y, prevY)))
                {
                    if (drawing)
                    {
                        dl->PathStroke(col, ImDrawFlags_None, thick);
                        drawing = false;
                    }
                    continue;
                }
                ImVec2 p(toScreenX(xMin_ + (double(i) + 0.5) * gx), toScreenY(y));
                dl->PathLineTo(p); // first point on an empty path acts as move-to
                drawing = true;
                prevY = y;
            }
            if (drawing)
                dl->PathStroke(col, ImDrawFlags_None, thick);
        };
        if (compiled_.isValid())
            drawPolyline(samples_, ImColor(0.20f, 0.70f, 1.00f, 1.00f), 1.5f);

        // Optional derivative curve f'(x): central differences on the same
        // column grid, dimmer green, same break logic.
        if (showDeriv_ && compiled_.isValid())
        {
            const double hd = std::max((xMax_ - xMin_) * 1e-4, 1e-9);
            std::vector<double> deriv(count, std::nan(""));
            for (size_t i = 0; i < count; ++i)
            {
                double x = xMin_ + (double(i) + 0.5) * gx;
                bool a = false, b = false;
                double y1 = compiled_.evaluate(x - hd, a);
                double y2 = compiled_.evaluate(x + hd, b);
                if (a && b && std::isfinite(y1) && std::isfinite(y2))
                    deriv[i] = (y2 - y1) / (2.0 * hd);
            }
            drawPolyline(deriv, ImColor(0.45f, 0.85f, 0.45f, 0.80f), 1.2f);
        }

        // Legend (top-left inside the canvas).
        if (compiled_.isValid())
        {
            float lx = canvasPos.x + 8.0f, ly = canvasPos.y + 6.0f;
            auto legendRow = [&](const ImVec4 &col, const char *label)
            {
                dl->AddLine(ImVec2(lx, ly + fontSize * 0.5f), ImVec2(lx + 22.0f, ly + fontSize * 0.5f),
                            ImColor(col.x, col.y, col.z, col.w), 2.0f);
                dl->AddText(ImVec2(lx + 28.0f, ly), ImColor(1.0f, 1.0f, 1.0f, 0.80f), label);
                ly += fontSize + 4.0f;
            };
            legendRow(ImVec4(0.20f, 0.70f, 1.00f, 1.0f), "y = f(x)");
            if (showDeriv_)
                legendRow(ImVec4(0.45f, 0.85f, 0.45f, 0.8f), "f'(x)");
            for (const auto &s : extra_)
                legendRow(s.color, s.label.empty() ? "series" : s.label.c_str());
        }

        // Extra polylines: the :ode overlay and :hold on stacked curves,
        // each stroked in its own colour; non-finite points break the line.
        for (const auto &s : extra_)
        {
            const ImColor col(s.color.x, s.color.y, s.color.z, s.color.w);
            bool drawing = false;
            for (const auto &pt : s.pts)
            {
                if (!std::isfinite(pt.first) || !std::isfinite(pt.second))
                {
                    if (drawing)
                    {
                        dl->PathStroke(col, ImDrawFlags_None, 2.0f);
                        drawing = false;
                    }
                    continue;
                }
                dl->PathLineTo(ImVec2(toScreenX(pt.first), toScreenY(pt.second)));
                drawing = true;
            }
            if (drawing)
                dl->PathStroke(col, ImDrawFlags_None, 2.0f);
        }

        dl->PopClipRect();
    }

    ImGui::EndChild();
}
