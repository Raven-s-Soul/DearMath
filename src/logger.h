#pragma once

#include "imgui.h"
#include "components.h"
#include <vector>

#define LOG_SIZE 2048
#define LogFileName "ConsoleLog.txt"

struct LogMessage
{
    std::string message;
    ImVec4 color;

    // Optional "rich" payload for math result lines (empty on plain lines).
    // [TeX] toggles the inline typeset render of `latex`; [plot] asks the
    // console to plot `expr` (the original input line). The texture is
    // uploaded lazily on first toggle and cached here.
    std::string latex;
    std::string expr;
    bool showTex = false;
    float texScale = 1.f; // supersample factor of the cached textures
    unsigned int tex = 0;
    // Dark-ink render used by the minimal Notebook window (lazy, cached).
    unsigned int ink = 0;
    int inkW = 0, inkH = 0;
    float inkScale = 1.f;
    int texW = 0, texH = 0;

    LogMessage(const std::string &msg, const ImVec4 &col)
        : message(msg), color(col) {}
};

class Logger
{
public:
    Logger()
    {
        logMessages.push_back(LogMessage(getCurrentDateTime() + "\n", ImVec4(1.0f, 0.0f, 0.0f, 1.0f)));
    }

    ~Logger()
    {
        logMessages.clear(); // no GL here: context is gone at shutdown
        // Hystory.clear();
    }

    void log(const std::string &message, const ImVec4 &color = ImVec4(1.0f, 1.0f, 1.0f, 1.0f))
    {
        // Hystory.push_back(message);
        logMessages.push_back(LogMessage(message, color));
        scrollToBottom = true;
        scrollNote = true;
    }

    // Result line with a LaTeX/plot payload: draws [TeX] and [plot] buttons.
    void logMath(const std::string &message, const std::string &latex,
                 const std::string &expr, const ImVec4 &color)
    {
        logMessages.push_back(LogMessage(message, color));
        logMessages.back().latex = latex;
        logMessages.back().expr = expr;
        scrollToBottom = true;
    }

    // Set by a [plot] click; consumed by the console (it owns the Graph).
    const std::vector<LogMessage> &messages() const { return logMessages; }

    std::string takePlotRequest()
    {
        std::string s = plotRequest_;
        plotRequest_.clear();
        return s;
    }

    void log_message(const char *message)
    {
        std::string result(message);
        result += " \n";
        // Safely append the message to logs
        log(result, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        // strncat(logs, result.c_str(), LOG_SIZE - strlen(logs) - 1);
    }

private:
    void freeTextures(); // glDeleteTextures for cached inline renders
    void typesetInto(LogMessage &m); // lazy LaTeX -> GL texture
    void typesetInk(LogMessage &m); // lazy LaTeX -> dark-ink texture
public:
    void clearLogs()
    {
        freeTextures();
        logMessages.clear();
    }

    void draw(bool *p_open);

    void LogToFile();

    void Copy_to_clipboard();

    bool scrollToBottom = false;

    // Minimal "paper" view: black ink on white, no buttons. Notebook draws
    // each rich line as its typeset formula; plain lines as plain text.
    void drawNotebook(bool *p_open);
    bool scrollNote = false;

    // void HystoryClear()
    // {
    //     Hystory.clear();
    // }

    // const char *getHystory()
    // {
    //     if (HystoryScroll <= 0 || Hystory.empty() || Hystory.size() < HystoryScroll)
    //         return "";
    //     // LOG((Hystory.at(Hystory.size() - HystoryScroll) + "\0"))
    //     // return Hystory.at(Hystory.size() - HystoryScroll).c_str();
    //     return Hystory[Hystory.size() - HystoryScroll].c_str();
    // }

    // void incHystory()
    // {
    //     if (Hystory.size() > HystoryScroll)
    //         HystoryScroll++;
    //     // LOG(HystoryScroll)
    // }

    // void decHystory()
    // {
    //     if (HystoryScroll <= 0)
    //         return;
    //     HystoryScroll--;
    //     // LOG(HystoryScroll)
    // }

private:
    std::vector<LogMessage> logMessages;
    std::string plotRequest_;
    // std::vector<std::string> Hystory;
    // int HystoryScroll = 0;
    //  TODO ImVector<char *> Items;
    //  TODO ImVector<const char *> Commands;
    //  ImVector<std::string> Hystory;

    void MenuLogger();
};