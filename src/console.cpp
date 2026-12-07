#include "console.h"
#include "expression.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace
{

const ImVec4 colInput(1.00f, 1.00f, 1.00f, 1.0f); // what the user typed
const ImVec4 colResult(0.30f, 1.00f, 0.50f, 1.0f); // successful evaluation
const ImVec4 colError(1.00f, 0.35f, 0.35f, 1.0f);  // parse/eval/command errors
const ImVec4 colInfo(0.40f, 0.80f, 1.00f, 1.0f);   // command feedback

std::string trim(const std::string &s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

} // anonymous namespace

//
//* Console
//

void Console::commandEnter(Graph &graph, bool &showGraph)
{
    //? Enter pressed and window focused
    std::string input = trim(text);

    //? Clear input after logging
    text[0] = '\0';
    ImGui::SetKeyboardFocusHere(0);

    if (input.empty())
        return;

    //* Log to File
    {
        ImGui::LogToFile(-1, LogFileName);
        ImGui::LogText("%s\n", input.c_str());
        ImGui::LogFinish();
    }

    //* Echo the input line and push it into the history
    std::string echoed = input + " \n";
    logger.log(echoed, colInput);
    history.push_back(input);
    if (history.size() > 256)
        history.erase(history.begin());
    historyPos = -1;

    //! Command analysis
    if (input[0] == ':')
        handleCommand(input, graph, showGraph);
    else
    {
        math::Value v = math::evaluateExpression(input);
        std::string out(ANSWERS);
        if (v.ok)
        {
            out += "= " + math::formatNumber(v.number) + " \n";
            logger.log(out, colResult);
        }
        else
        {
            out += v.error + " \n";
            logger.log(out, colError);
        }
    }
}

void Console::handleCommand(const std::string &input, Graph &graph, bool &showGraph)
{
    std::istringstream iss(input);
    std::string cmd;
    iss >> cmd;
    std::transform(cmd.begin(), cmd.end(), cmd.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });

    std::string out(ANSWERS);

    if (cmd == ":help")
    {
        out.clear();
        logger.log(out + "Type an expression to evaluate it (e.g. 2+3*sin(pi/4)). \n", colInfo);
        logger.log(out + ":help            show this help \n", colInfo);
        logger.log(out + ":clear           clear the log panel \n", colInfo);
        logger.log(out + ":plot <expr>     plot y = <expr> with variable x \n", colInfo);
        logger.log(out + ":range a b c d   set graph range xmin xmax ymin ymax \n", colInfo);
        return;
    }

    if (cmd == ":clear")
    {
        logger.clearLogs();
        out += "Log cleared \n";
        logger.log(out, colInfo);
        return;
    }

    if (cmd == ":plot")
    {
        std::string expr = trim(input.substr(cmd.size()));
        if (expr.empty())
        {
            out += "Usage: :plot <expression with x> (e.g. :plot sin(x)/x) \n";
            logger.log(out, colError);
            return;
        }
        std::string error;
        if (!graph.setExpression(expr, error))
        {
            out += error + " \n";
            logger.log(out, colError);
            return;
        }
        showGraph = true;
        out += "Plotting y = " + expr + " \n";
        logger.log(out, colInfo);
        return;
    }

    if (cmd == ":range")
    {
        double x0, x1, y0, y1;
        iss >> x0 >> x1 >> y0 >> y1;
        if (iss.fail() || !(x0 < x1) || !(y0 < y1))
        {
            out += "Usage: :range xmin xmax ymin ymax (e.g. :range -10 10 -5 5) \n";
            logger.log(out, colError);
            return;
        }
        graph.setRange(x0, x1, y0, y1);
        showGraph = true;
        out += "Graph range: x [" + math::formatNumber(x0) + ", " + math::formatNumber(x1) +
               "], y [" + math::formatNumber(y0) + ", " + math::formatNumber(y1) + "] \n";
        logger.log(out, colInfo);
        return;
    }

    out += "Unknown command '" + cmd + "' - type :help \n";
    logger.log(out, colError);
}

int Console::TextEditCallback(ImGuiInputTextCallbackData *data)
{
    if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory)
        return 0;
    if (data->EventKey != ImGuiKey_UpArrow && data->EventKey != ImGuiKey_DownArrow)
        return 0;

    const std::string *entry = nullptr;
    static const std::string empty;

    if (data->EventKey == ImGuiKey_UpArrow)
    {
        if (history.empty())
            return 0;
        if (historyPos == -1)
            historyPos = int(history.size()) - 1;
        else if (historyPos > 0)
            --historyPos;
        entry = &history[size_t(historyPos)];
    }
    else // DownArrow
    {
        if (historyPos == -1)
            return 0;
        ++historyPos;
        if (historyPos >= int(history.size()))
        {
            historyPos = -1;
            entry = &empty;
        }
        else
        {
            entry = &history[size_t(historyPos)];
        }
    }

    int len = int(entry->size());
    std::memcpy(data->Buf, entry->c_str(), size_t(len) + 1);
    data->BufTextLen = len;
    data->CursorPos = data->SelectionStart = data->SelectionEnd = len;
    data->BufDirty = true;
    return 0;
}

void Console::draw(bool &isLoggerOn, Graph &graph, bool &showGraph)
{
    static bool log = true;

    ImGui::Begin("Console");

    if (log && isLoggerOn)
    {
        logger.draw(&log);
    }

    //*
    //* Logic
    //*

    if (ImGui::IsWindowFocused())
    {
        if (ImGui::IsKeyReleased(ImGuiKey_Enter) || ImGui::IsKeyReleased(ImGuiKey_KeypadEnter))
            commandEnter(graph, showGraph);
    }

    //*
    //* Input
    //*

    ImGui::InputTextWithHint(
        "Console", "...", text, IM_ARRAYSIZE(text),
        ImGuiInputTextFlags_CallbackHistory,
        [](ImGuiInputTextCallbackData *d) {
            return static_cast<Console *>(d->UserData)->TextEditCallback(d);
        },
        this);
    ImGui::SameLine();
    HelpMarker(
        "USER:\n"
        "Type a math expression and press Enter to evaluate it.\n"
        "Type :help for the list of commands.\n"
        "UP/DOWN arrows browse the command history.\n"
        "Hold SHIFT or use mouse to select text.\n"
        "CTRL+Left/Right to word jump.\n"
        "CTRL+A or Double-Click to select all.\n"
        "CTRL+X,CTRL+C,CTRL+V clipboard.\n"
        "CTRL+Z,CTRL+Y undo/redo.\n"
        "ESCAPE to revert.\n");

    ImGui::End();
}