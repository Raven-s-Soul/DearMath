#include "graph.h"
#include "plotpng.h"

#include <fstream>

#include <algorithm>
#include <limits>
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
    series_.clear(); // a fresh function drops the old :ode overlay
    inputDirty_ = true;
    if (!compileNow())
    {
        error = compileError_;
        return false;
    }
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
        double stepX = niceStep(xMax_ - xMin_, 10);
        double stepY = niceStep(yMax_ - yMin_, 8);
        const float fontSize = ImGui::GetFontSize();

        for (double x = std::ceil(xMin_ / stepX) * stepX; x <= xMax_; x += stepX)
        {
            float sx = toScreenX(x);
            bool axis = std::fabs(x) < stepX * 0.5;
            dl->AddLine(ImVec2(sx, canvasPos.y), ImVec2(sx, canvasPos.y + h),
                        axis ? ImColor(1.0f, 1.0f, 1.0f, 0.35f) : ImColor(1.0f, 1.0f, 1.0f, 0.08f), axis ? 1.5f : 1.0f);
            if (!axis)
                dl->AddText(ImVec2(sx + 3.0f, canvasPos.y + h - fontSize - 2.0f),
                            ImColor(1.0f, 1.0f, 1.0f, 0.45f), math::formatNumber(x).c_str());
        }
        for (double y = std::ceil(yMin_ / stepY) * stepY; y <= yMax_; y += stepY)
        {
            float sy = toScreenY(y);
            bool axis = std::fabs(y) < stepY * 0.5;
            dl->AddLine(ImVec2(canvasPos.x, sy), ImVec2(canvasPos.x + w, sy),
                        axis ? ImColor(1.0f, 1.0f, 1.0f, 0.35f) : ImColor(1.0f, 1.0f, 1.0f, 0.08f), axis ? 1.5f : 1.0f);
            if (!axis && std::fabs(y) > stepY * 0.01)
                dl->AddText(ImVec2(canvasPos.x + 3.0f, sy + 2.0f),
                            ImColor(1.0f, 1.0f, 1.0f, 0.45f), math::formatNumber(y).c_str());
        }

        // Curve: break the path at NaN and at asymptote-sized jumps.
        if (compiled_.isValid())
        {
            const ImColor curveCol(0.20f, 0.70f, 1.00f, 1.00f);
            bool drawing = false;
            double prevY = 0.0;
            for (size_t i = 0; i < count; ++i)
            {
                double y = samples_[i];
                if (!std::isfinite(y) ||
                    (drawing && std::fabs(y - prevY) > (yMax_ - yMin_) * 2.0))
                {
                    if (drawing)
                    {
                        dl->PathStroke(curveCol, ImDrawFlags_None, 1.5f);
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
                dl->PathStroke(curveCol, ImDrawFlags_None, 1.5f);
        }

        // Overlay: computed point series (:ode solutions), orange.
        if (!series_.empty())
        {
            const ImColor seriesCol(1.00f, 0.60f, 0.20f, 1.00f);
            bool drawing = false;
            for (const auto &pt : series_)
            {
                if (!std::isfinite(pt.first) || !std::isfinite(pt.second))
                {
                    if (drawing)
                    {
                        dl->PathStroke(seriesCol, ImDrawFlags_None, 2.0f);
                        drawing = false;
                    }
                    continue;
                }
                dl->PathLineTo(ImVec2(toScreenX(pt.first), toScreenY(pt.second)));
                drawing = true;
            }
            if (drawing)
                dl->PathStroke(seriesCol, ImDrawFlags_None, 2.0f);
        }

        dl->PopClipRect();
    }

    ImGui::EndChild();
}
