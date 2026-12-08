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
        if (m.tex)
        {
            glDeleteTextures(1, &m.tex);
            m.tex = 0;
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
                float sc = log.texW > maxW ? maxW / (float)log.texW : 1.0f;
                ImGui::Image((ImTextureID)(intptr_t)log.tex,
                             ImVec2(log.texW * sc, log.texH * sc));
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
void Logger::typesetInto(LogMessage &log)
{
    if (!texmath::init("fonts"))
        return;
    texmath::Image im = texmath::render(log.latex, 24.0f, 0xFFE8D4A0u);
    if (im.rgba.empty())
        return;
    glGenTextures(1, &log.tex);
    glBindTexture(GL_TEXTURE_2D, log.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.width, im.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data());
    log.texW = im.width;
    log.texH = im.height;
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
