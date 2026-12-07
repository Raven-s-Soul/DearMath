#include "console.h"
#include "calculus.h"
#include "expression.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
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
    return s == "x" || s == "y" || s == "v" || s == "i" || s == "pi" || s == "e" || s == "tau" || s == "phi";
}

// Split "<expr> a b c": takes exactly 'count' whitespace-separated numbers
// from the end; whatever is left (kept verbatim, spaces rejoined) is the
// expression. Fails if any of the trailing tokens is not a plain number.
bool splitTrailingNumbers(const std::string &line, size_t count,
                          std::string &expr, std::vector<double> &nums)
{
    std::vector<std::string> toks;
    std::istringstream iss(line);
    std::string tok;
    while (iss >> tok)
        toks.push_back(tok);
    if (toks.size() < count + 1)
        return false;

    nums.clear();
    for (size_t i = toks.size() - count; i < toks.size(); ++i)
    {
        char *end = nullptr;
        double v = std::strtod(toks[i].c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v))
            return false;
        nums.push_back(v);
    }

    expr.clear();
    for (size_t i = 0; i + count < toks.size(); ++i)
    {
        if (!expr.empty())
            expr += " ";
        expr += toks[i];
    }
    return !expr.empty();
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
        math::Value v = math::evaluateExpression(input, vars.complexes());
        std::string out(ANSWERS);
        if (v.ok)
        {
            // Every plain evaluation also lands in the generated 'ans'
            // variable, so the latest result is always reusable.
            vars.set("ans", std::complex<double>(v.number, v.imag), true);
            out += "= " + (v.imag != 0.0 ? math::formatComplex(v.number, v.imag)
                                         : math::formatNumber(v.number)) + " \n";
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

    math::Value v = math::evaluateExpression(rhs, vars.complexes());
    if (!v.ok)
    {
        out += v.error + " \n";
        logger.log(out, colError);
        return true;
    }

    vars.set(name, std::complex<double>(v.number, v.imag), false);
            out += name + " = " + (v.imag != 0.0 ? math::formatComplex(v.number, v.imag)
                                              : math::formatNumber(v.number)) + "  (stored) \n";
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
        logger.log(out + "Matrix math:  2*v  m*m  det(m)  dot(a,b)  tr(m)  norm(v)  cross(a,b) \n", colInfo);
        logger.log(out + "             inv(m)  eye(3)  solve(m,b)  element(row,col,m) \n", colInfo);
        logger.log(out + "Complex:  i = sqrt(-1)   (3+4i)*(1-i)   abs(3+4i)  conj(3+4i)  arg(3+4i) \n", colInfo);
        logger.log(out + "Each result is also stored in the auto variable 'ans' \n", colInfo);
        logger.log(out + ":help            show this help \n", colInfo);
        logger.log(out + ":clear           clear the log panel \n", colInfo);
        logger.log(out + ":vars            list all variables \n", colInfo);
        logger.log(out + ":forget <name>   delete a variable ('all' to clear) \n", colInfo);
        logger.log(out + ":plot <expr>     plot y = <expr> with variable x \n", colInfo);
        logger.log(out + ":solve <f> a b   root of f(x)=0 in [a,b] \n", colInfo);
        logger.log(out + ":int <f> a b     definite integral of f \n", colInfo);
        logger.log(out + ":diff <f> x0     derivative of f at x0 \n", colInfo);
        logger.log(out + ":diff <f>        symbolic d/dx (simplified + plotted) \n", colInfo);
        logger.log(out + ":ode <f> x0 y0 x1 h   solve y'=f(x,y) (RK4, plots curve) \n", colInfo);
        logger.log(out + ":ode2 <f> x0 y0 v0 x1 h   solve y''=f(x,y,y') (RK4) \n", colInfo);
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
                     : kv.second.kind == VarStore::Kind::Complex
                           ? math::formatComplex(kv.second.cvalue.real(), kv.second.cvalue.imag())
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

    // Analysis commands: root, integral, derivative, ODE.
    if (cmd == ":solve" || cmd == ":int" || cmd == ":diff" || cmd == ":ode")
    {
        size_t need = (cmd == ":diff") ? 1 : (cmd == ":ode") ? 4 : 2;
        std::string expr;
        std::vector<double> p;
        if (!splitTrailingNumbers(trim(input.substr(cmd.size())), need, expr, p))
        {
            if (cmd == ":solve")
                out += "Usage: :solve <expr(x)> <a> <b>   (root of expr in [a,b]) \n";
            else if (cmd == ":int")
                out += "Usage: :int <expr(x)> <a> <b>   (definite integral) \n";
            else if (cmd == ":diff")
            {
                // :diff without a trailing x0 is symbolic:
                // print d/dx and plot the derivative.
                std::string symExpr = trim(input.substr(cmd.size()));
                math::Expression se;
                std::string serr;
                if (se.compile(symExpr, true, &vars.values(), serr))
                {
                    std::string derr;
                    math::Expression d = se.differentiate(derr);
                    if (d.isValid())
                    {
                        std::string text = d.sourceText();
                        logger.log(out + "d/dx ( " + symExpr + " ) = " + text + " \n", colResult);
                        if (graph.setExpression(text, serr))
                        {
                            showGraph = true;
                            logger.log(out + "plotting the derivative \n", colInfo);
                        }
                    }
                    else
                    {
                        out += derr + " \n";
                        logger.log(out, colError);
                    }
                }
                else
                {
                    out += "Usage: :diff <expr(x)> <x0>   (numeric) or :diff <expr(x)>   (symbolic) \n";
                    out += serr + " \n";
                    logger.log(out, colError);
                }
                return;
            }
            else
                out += "Usage: :ode <expr(x,y)> <x0> <y0> <x1> <h>   (y' = expr, RK4) \n";
            logger.log(out, colError);
            return;
        }

        math::Expression e;
        std::string error;
        if (!e.compile(expr, true, &vars.values(), error))
        {
            out += error + " \n";
            logger.log(out, colError);
            return;
        }

        if (cmd == ":solve")
        {
            calc::Result r = calc::findRoot(
                [&](double x) { bool ok = true; return e.evaluate(x, ok); }, p[0], p[1]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "root x = " + math::formatNumber(r.value) + "   (stored in ans) \n";
                logger.log(out, colResult);
            }
            else
            {
                out += r.error + " \n";
                logger.log(out, colError);
            }
            return;
        }

        if (cmd == ":int")
        {
            calc::Result r = calc::integrate(
                [&](double x) { bool ok = true; return e.evaluate(x, ok); }, p[0], p[1]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "integral = " + math::formatNumber(r.value) + "   (stored in ans) \n";
                logger.log(out, colResult);
            }
            else
            {
                out += r.error + " \n";
                logger.log(out, colError);
            }
            return;
        }

        if (cmd == ":diff")
        {
            calc::Result r = calc::derivative(
                [&](double x) { bool ok = true; return e.evaluate(x, ok); }, p[0]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "f'(" + math::formatNumber(p[0]) + ") = " + math::formatNumber(r.value) +
                       "   (stored in ans) \n";
                logger.log(out, colResult);
            }
            else
            {
                out += r.error + " \n";
                logger.log(out, colError);
            }
            return;
        }

        // :ode expr x0 y0 x1 h
        calc::OdeResult o = calc::solveOde(
            [&](double x, double y) { bool ok = true; return e.evaluate(x, y, ok); },
            p[0], p[1], p[2], p[3]);
        if (!o.ok)
        {
            out += o.error + " \n";
            logger.log(out, colError);
            return;
        }
        vars.set("ans", o.points.back().second, true);
        out += "y(" + math::formatNumber(p[2]) + ") = " +
               math::formatNumber(o.points.back().second) + "   (stored in ans) \n";
        logger.log(out, colResult);

        // Frame the graph on the trajectory and draw it as an overlay.
        double ylo = o.points.front().second, yhi = ylo;
        for (const auto &pt : o.points)
        {
            ylo = std::min(ylo, pt.second);
            yhi = std::max(yhi, pt.second);
        }
        double pad = (yhi - ylo) * 0.1 + 1e-9;
        double xlo = std::min(p[0], p[2]), xhi = std::max(p[0], p[2]);
        double xpad = (xhi - xlo) * 0.05 + 1e-9;
        graph.setSeries(o.points);
        graph.setRange(xlo - xpad, xhi + xpad, ylo - pad, yhi + pad);
        showGraph = true;
        logger.log(out + "plotted " + std::to_string(o.points.size()) +
                       " solution points (orange) \n",
                   colInfo);
        return;
    }

    // Second-order IVP: :ode2 <f(x,y,v)> x0 y0 v0 x1 h   (y'' = f)
    if (cmd == ":ode2")
    {
        std::string expr;
        std::vector<double> p;
        if (!splitTrailingNumbers(trim(input.substr(cmd.size())), 5, expr, p))
        {
            out += "Usage: :ode2 <expr(x,y,v)> <x0> <y0> <v0> <x1> <h>   (y'' = expr, RK4) \n";
            logger.log(out, colError);
            return;
        }

        math::Expression e;
        std::string error;
        if (!e.compile(expr, true, true, &vars.values(), error))
        {
            out += error + " \n";
            logger.log(out, colError);
            return;
        }

        double finalV = 0.0;
        calc::OdeResult o = calc::solveOde2(
            [&](double x, double y, double v) { bool ok = true; return e.evaluate(x, y, v, ok); },
            p[0], p[1], p[2], p[3], p[4], finalV);
        if (!o.ok)
        {
            out += o.error + " \n";
            logger.log(out, colError);
            return;
        }
        vars.set("ans", o.value, true);
        out += "y(" + math::formatNumber(p[3]) + ") = " + math::formatNumber(o.value) +
               ",  y'(" + math::formatNumber(p[3]) + ") = " + math::formatNumber(finalV) +
               "   (y stored in ans) \n";
        logger.log(out, colResult);

        double ylo = o.points.front().second, yhi = ylo;
        for (const auto &pt : o.points)
        {
            ylo = std::min(ylo, pt.second);
            yhi = std::max(yhi, pt.second);
        }
        double pad = (yhi - ylo) * 0.1 + 1e-9;
        double xlo = std::min(p[0], p[3]), xhi = std::max(p[0], p[3]);
        double xpad = (xhi - xlo) * 0.05 + 1e-9;
        graph.setSeries(o.points);
        graph.setRange(xlo - xpad, xhi + xpad, ylo - pad, yhi + pad);
        showGraph = true;
        logger.log(out + "plotted " + std::to_string(o.points.size()) +
                       " solution points (orange) \n",
                   colInfo);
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