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

bool isName(const std::string &s)
{
    if (s.empty() || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '_'))
            return false;
    return true;
}

// Names owned by the engine: assigning to them would only shadow confusingly.
bool isReservedName(const std::string &s)
{
    return s == "x" || s == "pi" || s == "e" || s == "tau" || s == "phi";
}

} // anonymous namespace

//
//* Console
//

void Console::commandEnter(Graph &graph, bool &showGraph, VarStore &vars)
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
        handleCommand(input, graph, showGraph, vars);
    else if (tryAssignment(input, vars))
    {
        // Assignment: tryAssignment already echoed the outcome.
    }
    else if (math::referencesMatrix(input, vars.matrices()))
    {
        // The line uses vectors/matrices: go through the matrix layer.
        std::string out(ANSWERS);
        math::MatResult r = math::matEval(input, vars.matrices());
        if (r.ok)
        {
            if (r.isMatrix)
            {
                vars.set("ans", r.matrix, true);
                out += "= " + math::formatMatrix(r.matrix) + " \n";
            }
            else
            {
                vars.set("ans", r.number, true);
                out += "= " + math::formatNumber(r.number) + " \n";
            }
            logger.log(out, colResult);
        }
        else
        {
            out += r.error + " \n";
            logger.log(out, colError);
        }
    }
    else
    {
        math::Value v = math::evaluateExpression(input, vars.values());
        std::string out(ANSWERS);
        if (v.ok)
        {
            // Every plain evaluation also lands in the generated 'ans'
            // variable, so the latest result is always reusable.
            vars.set("ans", v.number, true);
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

bool Console::tryAssignment(const std::string &input, VarStore &vars)
{
    size_t eq = input.find('=');
    if (eq == std::string::npos)
        return false;

    std::string name = trim(input.substr(0, eq));
    if (name.empty() || !isName(name))
        return false; // left side is not a name: let the evaluator try

    std::string out(ANSWERS);
    if (isReservedName(name))
    {
        out += "'" + name + "' is reserved and cannot be assigned \n";
        logger.log(out, colError);
        return true;
    }

    std::string rhs = trim(input.substr(eq + 1));
    if (math::referencesMatrix(rhs, vars.matrices()))
    {
        // Right side uses vectors/matrices (stored ones or literals).
        math::MatResult r = math::matEval(rhs, vars.matrices());
        if (!r.ok)
        {
            out += r.error + " \n";
            logger.log(out, colError);
            return true;
        }
        if (r.isMatrix)
        {
            vars.set(name, r.matrix, false);
            out += name + " = " + math::formatMatrix(r.matrix) + "  (stored) \n";
        }
        else
        {
            vars.set(name, r.number, false);
            out += name + " = " + math::formatNumber(r.number) + "  (stored) \n";
        }
        logger.log(out, colInfo);
        return true;
    }

    math::Value v = math::evaluateExpression(rhs, vars.values());
    if (!v.ok)
    {
        out += v.error + " \n";
        logger.log(out, colError);
        return true;
    }

    vars.set(name, v.number, false);
    out += name + " = " + math::formatNumber(v.number) + "  (stored) \n";
    logger.log(out, colInfo);
    return true;
}

void Console::handleCommand(const std::string &input, Graph &graph, bool &showGraph, VarStore &vars)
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
        logger.log(out + "Assign a variable:  a = 1 + 2*3  (reusable later) \n", colInfo);
        logger.log(out + "Vectors/matrices:  v = [1, 2, 3]   m = [[1,2],[3,4]] \n", colInfo);
        logger.log(out + "Matrix math:  2*v   m*m   det(m)   dot(a, b)   tr(m) \n", colInfo);
        logger.log(out + "Each result is also stored in the auto variable 'ans' \n", colInfo);
        logger.log(out + ":help            show this help \n", colInfo);
        logger.log(out + ":clear           clear the log panel \n", colInfo);
        logger.log(out + ":vars            list all variables \n", colInfo);
        logger.log(out + ":forget <name>   delete a variable ('all' to clear) \n", colInfo);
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

    if (cmd == ":vars")
    {
        if (vars.size() == 0)
        {
            out += "No variables stored (assign with: a = 1+2) \n";
            logger.log(out, colInfo);
            return;
        }
        for (const auto &kv : vars.all())
        {
            std::string line = "  " + kv.first + " = " +
                (kv.second.kind == VarStore::Kind::Matrix
                     ? math::formatMatrix(kv.second.matrix)
                     : math::formatNumber(kv.second.value));
            if (vars.isGenerated(kv.first))
                line += "  (auto)";
            logger.log(line + " \n", colInfo);
        }
        return;
    }

    if (cmd == ":forget")
    {
        std::string name;
        iss >> name;
        if (name.empty())
        {
            out += "Usage: :forget <name>  ('all' to clear the store) \n";
            logger.log(out, colError);
            return;
        }
        if (name == "all")
        {
            vars.clear();
            out += "All variables deleted \n";
            logger.log(out, colInfo);
        }
        else if (!vars.erase(name))
        {
            out += "No variable named '" + name + "' \n";
            logger.log(out, colError);
        }
        else
        {
            out += "Deleted " + name + " \n";
            logger.log(out, colInfo);
        }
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

void Console::draw(bool &isLoggerOn, Graph &graph, bool &showGraph, VarStore &vars)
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
            commandEnter(graph, showGraph, vars);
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