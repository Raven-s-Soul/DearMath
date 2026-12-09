#include "logger.h"

#include "texmath.h"
#include "imgui_impl_opengl3_loader.h" // stripped GL loader (defs live in the imgui backend TU)

#include <cstdint>

// The stripped loader lacks these wrap enums (same fallbacks as console.cpp).
#ifndef GL_TEXTURE_WRAP_S
#define GL_TEXTURE_WRAP_S 0x2802
#endif
#ifndef GL_TEXTURE_WRAP_T
#define GL_TEXTURE_WRAP_T 0x2803
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

void Logger::freeTextures()
{
    for (auto &m : logMessages)
    {
        if (m.tex)
        {
            glDeleteTextures(1, &m.tex);
            m.tex = 0;
        }
        if (m.ink)
        {
            glDeleteTextures(1, &m.ink);
            m.ink = 0;
        }
    }
}

void Logger::draw(bool *p_open)
{
    ImGui::SetNextWindowSize(ImVec2(520, 600), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Logs", p_open, ImGuiWindowFlags_MenuBar))
    {
        ImGui::End();
        return;
    }
    MenuLogger();
    ImGui::Text("System: ");

    // ImGui::Separator();

    ImGui::BeginChild("LogChild", ImVec2(0, 0), p_open, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_HorizontalScrollbar);

    for (auto &log : logMessages)
    {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 620.0f);
        ImGui::TextColored(log.color, "%s", log.message.c_str());
        ImGui::PopTextWrapPos();
        if (log.latex.empty())
            continue;

        // Rich math line: inline actions on the same row.
        ImGui::SameLine();
        if (ImGui::SmallButton(("TeX##" + std::to_string(&log - logMessages.data())).c_str()))
            log.showTex = !log.showTex;
        if (!log.expr.empty())
        {
            ImGui::SameLine();
            if (ImGui::SmallButton(("plot##" + std::to_string(&log - logMessages.data())).c_str()))
                plotRequest_ = log.expr;
        }
        if (log.showTex)
        {
            if (!log.tex)
                typesetInto(log);
            if (log.tex)
            {
                const float maxW = 560.0f;
                const float baseW = log.texW / log.texScale;
                float sc = baseW > maxW ? maxW / baseW : 1.0f;
                ImGui::Image((ImTextureID)(intptr_t)log.tex,
                             ImVec2(baseW * sc, log.texH * sc / log.texScale));
            }
            else
                ImGui::TextDisabled("(could not typeset this line)");
        }
    }

    if (scrollToBottom)
    {
        ImGui::SetScrollHereY(1.0f);
        scrollToBottom = false;
    }
    ImGui::EndChild();

    ImGui::End();
}

// Render the line's LaTeX (single pipeline: engine -> LaTeX -> texmath
// software raster) into a cached GL texture.
// Sharp text policy: the stripped GL loader has no mipmaps, so minification
// below 1/2 would alias. Render at 2x the final display size (bilinear then
// averages exact 2x2 blocks): formulas wider than maxW are typeset smaller
// instead of scaled down at draw time.
static bool uploadTex(const std::string &latex, float size, unsigned inkColor,
                      float maxW, unsigned &tex, int &w, int &h, float &scaleOut)
{
    if (!texmath::init("fonts"))
        return false;
    constexpr float ss = 2.0f;
    texmath::Image im = texmath::render(latex, size, inkColor, ss);
    if (im.rgba.empty())
        return false;
    if (im.width > 2.05f * maxW) // refit: smaller font, still 2x the clamp
    {
        float fit = (2.0f * maxW) / (float)im.width;
        im = texmath::render(latex, size * fit, inkColor, ss);
        if (im.rgba.empty())
            return false;
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.width, im.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data());
    w = im.width;
    h = im.height;
    scaleOut = im.displayScale;
    return true;
}

void Logger::typesetInto(LogMessage &log)
{
    uploadTex(log.latex, 24.0f, 0xFFE8D4A0u, 560.0f, log.tex, log.texW, log.texH,
              log.texScale);
}

// Notebook palette: near-black ink for the white "paper" window.
void Logger::typesetInk(LogMessage &log)
{
    uploadTex(log.latex, 30.0f, 0xFF1A1A1Eu, 600.0f, log.ink, log.inkW, log.inkH,
              log.inkScale);
}

// Minimal paper view: one line per log entry, formulas typeset by default,
// no buttons and no colors. The readable counterpart of the rich log.
void Logger::drawNotebook(bool *p_open)
{
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.97f, 0.97f, 0.95f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.10f, 0.12f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(640, 640), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Notebook", p_open))
    {
        ImGui::BeginChild("NoteChild", ImVec2(0, 0));
        for (auto &log : logMessages)
        {
            if (!log.latex.empty())
            {
                if (!log.ink)
                    typesetInk(log);
                if (log.ink)
                {
                    const float maxW = 600.0f;
                    const float baseW = log.inkW / log.inkScale;
                    float sc = baseW > maxW ? maxW / baseW : 1.0f;
                    ImGui::Image((ImTextureID)(intptr_t)log.ink,
                                 ImVec2(baseW * sc, log.inkH * sc / log.inkScale));
                    ImGui::Spacing();
                    continue;
                }
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 610.0f);
            ImGui::TextWrapped("%s", log.message.c_str());
            ImGui::PopTextWrapPos();
        }
        if (scrollNote)
        {
            ImGui::SetScrollHereY(1.0f);
            scrollNote = false;
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
}

void Logger::LogToFile()
{
    std::string str;
    for (LogMessage i : logMessages)
        str += i.message;
    ImGui::LogToFile(-1, LogFileName);
    ImGui::LogText("%s", str.c_str());
    ImGui::LogFinish();
}

void Logger::Copy_to_clipboard()
{
    std::string str;
    for (LogMessage i : logMessages)
        str += i.message + " \n";
    ImGui::LogToClipboard();
    ImGui::LogText("%s", str.c_str());
    ImGui::LogFinish();
}

void Logger::MenuLogger()
{
    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("Logger Options"))
        {
            if (ImGui::MenuItem("Copy to clipboard", NULL))
            {
                Copy_to_clipboard();
            }
            if (ImGui::MenuItem("Log to file", NULL))
            {
                LogToFile();
            }
            if (ImGui::MenuItem("Clear file logs", NULL))
            {
                delete_file(LogFileName);
            }
            if (ImGui::MenuItem("Clear logs", NULL))
            {
                clearLogs();
            }

            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
}
