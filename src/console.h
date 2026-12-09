#pragma once

#include "imgui.h"
#include "components.h"
#include "graph.h"
#include "logger.h"
#include "vars.h"
#include "../daemon/client.h"
#include <chrono>
#include <string>
#include <vector>

#define ANSWERS "-> "
#define TextSize 256

static char text[TextSize] = "";

class Console
{
public:
    Console()
    {
        logger = Logger();
    }

    // graph + showGraph let console commands (:plot, :range) drive the Graph window.
    // vars is the shared variable store, also shown by the Variables window.
    void draw(bool &isLoggerOn, Graph &graph, bool &showGraph, VarStore &vars);

    Logger getLogger()
    {
        return logger;
    }

    // Direct access for other windows that want to echo into the same log.
    Logger &loggerRef()
    {
        return logger;
    }

    int TextEditCallback(ImGuiInputTextCallbackData *data);

    // Connect to a daemon if DEARMATH_DAEMON=<port> is set (agent entry point).
    void autoConnectFromEnv(VarStore &vars);

    // Shared execution path for typed AND agent-injected console lines.
    void executeLine(const std::string &input, Graph &graph, bool &showGraph, VarStore &vars);

private:
    Logger logger;

    std::vector<std::string> history;
    int historyPos = -1; // -1: fresh line, 0..history.size()-1 browsing history.

    // TAB completion: candidates for the word being typed, cycled by repeated
    // TAB presses (sin -> sinh -> sqrt ...). Pointer to the store currently
    // passed to draw(), so the completion callback can see variable names.
    std::vector<std::string> completions_;
    std::string completionWord_; // word at the first TAB of a cycle
    size_t completionIdx = 0;
    VarStore *curVars = nullptr;
    // Minimal paper view window (toggled by :note, closed by its X button).
    bool notebookOn_ = false;
    bool hold_ = false; // :hold on -> :plot/:ode stack curves instead of replacing
    std::vector<std::string> candidatesFor(const std::string &word) const;

    void commandEnter(Graph &graph, bool &showGraph, VarStore &vars);
    void handleCommand(const std::string &input, Graph &graph, bool &showGraph, VarStore &vars);
    // "a = 1+2" style assignment; returns true when the line was an assignment
    // (logged either way), false when it should go to the evaluator instead.
    bool tryAssignment(const std::string &input, VarStore &vars);

    // Optional shared store: ":daemon <port>" connects to a DearMathDaemon;
    // user assignments are then mirrored to it and the daemon's current
    // keys are pulled back in (generated vars like 'ans' stay local).
    dmd::Client daemon_;
    std::chrono::steady_clock::time_point m_daemonPollAt{}; // live daemon refresh throttle



    // :tex <expr> — typeset the expression's LaTeX (AST -> LaTeX -> MicroTeX

    // software raster) and show it in a small Formula window as a GL texture.

    unsigned int m_formulaTex = 0; // GL texture id (0 = none)

    int m_formulaW = 0, m_formulaH = 0;
    float m_formulaScale = 1.f; // supersample factor (display at 1/scale)

    bool m_showFormula = false;

    bool texTypeset(const std::string &expr, std::string &latexOut, std::string &errOut);

    void drawFormulaWindow();
    // Pulls the daemon store into vars; returns the keys that changed

    // (for the live-update banner).

    std::vector<std::string> daemonPull(VarStore &vars);
    void daemonPush(const std::string &name, VarStore &vars);
};
