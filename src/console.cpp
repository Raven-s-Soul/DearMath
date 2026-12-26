#include "console.h"

#include "texmath.h"

#include "imgui_impl_opengl3_loader.h" // stripped GL loader (defs live in the imgui backend TU)
#include "calculus.h"
#include "expression.h"
#include "poly.h"
#include "numth.h"
#include "limitscan.h"
#include "eigen.h"
#include "series.h"
#include "fcnstudy.h"
#include "improper.h"
#include "ineq.h"
#include "trigeq.h"
#include "limsteps.h"
#include "triineq.h"

#include <algorithm>
#include <limits>
#include <fstream>
#include <iomanip>
#include <cctype>
#include <cmath>
#include <cstdio>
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
    size_t first = 0;
    size_t last = s.size();
    while (first < last && std::isspace(static_cast<unsigned char>(s[first])))
        ++first;
    while (last > first && std::isspace(static_cast<unsigned char>(s[last - 1])))
        --last;
    return s.substr(first, last - first);
}

double evalAnalysis(const math::Expression &expression, double x)
{
    bool ok = false;
    const double value = expression.evaluate(x, ok);
    return ok && std::isfinite(value) ? value : std::numeric_limits<double>::quiet_NaN();
}

double evalAnalysis(const math::Expression &expression, double x, double y)
{
    bool ok = false;
    const double value = expression.evaluate(x, y, ok);
    return ok && std::isfinite(value) ? value : std::numeric_limits<double>::quiet_NaN();
}

double evalAnalysis(const math::Expression &expression, double x, double y, double v)
{
    bool ok = false;
    const double value = expression.evaluate(x, y, v, ok);
    return ok && std::isfinite(value) ? value : std::numeric_limits<double>::quiet_NaN();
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
    // Only 'i' is truly reserved: it is bound at token level (imaginary
    // unit), so shadowing it would break complex literals. Everything else
    // (x/y/v AND the constants pi/e/tau/phi) can be assigned — user values
    // shadow constants — and restored with :forget.
    return s == "i";
}

bool parseNumberToken(const std::string &token, double &value, bool allowInfinity)
{
    if (token.empty())
        return false;
    char *end = nullptr;
    value = std::strtod(token.c_str(), &end);
    if (end == token.c_str() || *end != '\0' || std::isnan(value))
        return false;
    return allowInfinity || std::isfinite(value);
}

// Split "<expr> a b c": takes exactly 'count' whitespace-separated numbers
// from the end; whatever is left (kept verbatim, spaces rejoined) is the
// expression. Fails if any of the trailing tokens is not a plain number.
bool splitTrailingNumbers(const std::string &line, size_t count,
                          std::string &expr, std::vector<double> &nums,
                          bool allowInfinity = false)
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
        double v = 0.0;
        if (!parseNumberToken(toks[i], v, allowInfinity))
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

    executeLine(input, graph, showGraph, vars);
}

// The shared execution path: typed input and agent-injected (daemon EXEC)
// lines both come through here, so agents can drive every command there is.
void Console::executeLine(const std::string &input, Graph &graph, bool &showGraph, VarStore &vars)
{
    if (input.empty())
        return;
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
            // Attach the LaTeX form so the log line gets [TeX]/[plot] buttons.
            {
                math::Expression sym;
                std::string serr;
                std::string latex;
                if (sym.compileSymbolic(input, serr))
                    latex = sym.toLatex();
                logger.logMath(out, latex, input, colResult);
            }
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
        if (daemon_.connected())
            daemonPush(name, vars);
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
    if (daemon_.connected())
        daemonPush(name, vars);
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
        logger.log(out + "Vectors/matrices:  v = [1, 2, 3]   m = [1,2;3,4] = [[1,2],[3,4]] \n", colInfo);
        logger.log(out + "Matrix math:  2*v  m*m  det(m)  dot(a,b)  tr(m)  norm(v)  cross(a,b) \n", colInfo);
        logger.log(out + "             rref(m)  rank(m)  inv(m)  eye(3)  solve(m,b)  element(row,col,m) \n", colInfo);
        logger.log(out + "             inv(m)  eye(3)  solve(m,b)  element(row,col,m) \n", colInfo);
        logger.log(out + "Complex:  i = sqrt(-1)   (3+4i)*(1-i)   abs(3+4i)  conj(3+4i)  arg(3+4i) \n", colInfo);
        logger.log(out + "Each result is also stored in the auto variable 'ans' \n", colInfo);
        logger.log(out + "Up/Down: command history   -   type a prefix first to search it \n", colInfo);
        logger.log(out + ":help            show this help \n", colInfo);
        logger.log(out + ":clear           clear the log panel \n", colInfo);
        logger.log(out + ":vars            list all variables \n", colInfo);
        logger.log(out + ":forget <name>   delete a variable ('all' to clear) \n", colInfo);
        logger.log(out + ":plot <expr>     plot y = <expr> with variable x \n", colInfo);
        logger.log(out + ":hold on|off      stack :plot/:ode curves instead of replacing \n", colInfo);
        logger.log(out + ":solve <f> a b   root of f(x)=0 in [a,b] \n", colInfo);
        logger.log(out + ":int <f> a b     definite integral of f \n", colInfo);
        logger.log(out + ":sum <f> first last   finite sum of f(x), x = first..last \n", colInfo);
        logger.log(out + ":diff <f> x0     derivative of f at x0 \n", colInfo);
        logger.log(out + ":diff <f>        symbolic d/dx (simplified + plotted) \n", colInfo);
        logger.log(out + ":ode <f> x0 y0 x1 h   solve y'=f(x,y) (RK4, plots curve) \n", colInfo);
        logger.log(out + ":ode2 <f> x0 y0 v0 x1 h   solve y''=f(x,y,y') (RK4) \n", colInfo);
        logger.log(out + ":ode45 <f> x0 y0 x1   adaptive RK45 (like MATLAB ode45), auto steps \n", colInfo);
        logger.log(out + ":bdf <f> x0 y0 x1   stiff solver: BDF1/BDF2 + Newton, A-stable \n", colInfo);
        logger.log(out + ":sys f1 ; f2 x0 x1 h y01 y02   first-order system (RK4) \n", colInfo);
        logger.log(out + ":steps <f>       evaluation trace, one line per rule \n", colInfo);
        logger.log(out + ":diffsteps <f>   derivative, one rule per step \n", colInfo);
        logger.log(out + ":solvesteps <f> a b   bisection, one line per iteration \n", colInfo);
        logger.log(out + ":limit <f> a|inf    numeric two-sided limit probe \n", colInfo);
        logger.log(out + ":taylor <f> x0 n    Peano Taylor polynomial with derivative table \n", colInfo);
        logger.log(out + ":taylorerr <f> x0 n x   Lagrange remainder bound vs actual error \n", colInfo);
        logger.log(out + ":powseries <c_n> [x0]  radius of convergence + endpoint verdicts \n");
        logger.log(out +
        ":taylorseries <f> [x0]  Taylor series of f: polynomial, radius, endpoints \n", colInfo);
        logger.log(out + ":eig <A> | :gs <vectors> | :rc <A|b>   eigen, Gram-Schmidt, Rouche-Capelli \n", colInfo);
        logger.log(out + ":series <f(n)>   ratio/root/Leibniz/p tests with sum estimate \n");
        logger.log(out +
        ":study <f(x)>   full function study: domain, asymptotes, extrema, convexity \n"
        ":improper <a> <b> <f(x)>   improper integral: split, cutoffs, p-test (a/b may be inf) \n"
        ":ineq <lhs> > <rhs>   inequality by sign table (zeros, poles, domain) \n"
        ":trigeq <lhs> = <rhs>   trig equation: period, zeros, k-families \n"
        ":limsteps <expr> <a>   limit by hand method (substitution, cancel, dominant power) \n"
        ":triineq <lhs> > <rhs>   trig inequality: one period, sign table, k-shifts \n", colInfo);
        logger.log(out + ":cross <u> <v> | :proj <u> <v> | :angle <u> <v> | :dep <vectors> \n", colInfo);

        logger.log(out + ":factor <polynomial>   factor over Q (Ruffini; approx over R otherwise) \n",
        colInfo);        logger.log(out + ":save <file> / :load <file>   store/restore session variables \n", colInfo);
        logger.log(out + ":gcd :lcm :bezout :modinv :cong :crt :prime   number theory (traced) \n", colInfo);
        logger.log(out + ":fact :choose :perm :distr :crep :pascal :binom   combinatorics (traced) \n", colInfo);
        logger.log(out + ":note            toggle the minimal Notebook view (black ink on white) \n", colInfo);

        logger.log(out + ":tex <expr>                typeset expression as LaTeX (Formula window) \n", colInfo);
        logger.log(out + ":daemon <port>|off|shutdown   share variables with a DearMathDaemon \n", colInfo);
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
            if (daemon_.connected())
                for (const auto &kv : vars.all())
                    if (!vars.isGenerated(kv.first))
                        daemon_.request("DEL " + kv.first);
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
            if (daemon_.connected())
                daemon_.request("DEL " + name);
            out += "Deleted " + name + " \n";
            logger.log(out, colInfo);
        }
        return;
    }

    if (cmd == ":sys")
    {
        // First-order system: ':sys f1 ; f2 ; ... x0 x1 h y01 y02 ...'
        // Expressions may use x and y1..yN (N = number of segments).
        std::string argstr = trim(input.substr(cmd.size()));
        std::vector<std::string> segs;
        std::string seg;
        for (char c : argstr)
        {
            if (c == ';')
            {
                segs.push_back(trim(seg));
                seg.clear();
            }
            else
                seg += c;
        }
        segs.push_back(trim(seg));
        if (segs.size() < 2)
        {
            out += "Usage: :sys f1 ; f2 ; ... x0 x1 h y01 y02 ...\n"
                   "  (each f may use x and y1..yN; one y0 per equation)\n";
            logger.log(out, colError);
            return;
        }
        std::string last = segs.back();
        segs.pop_back();
        std::istringstream nums(last);
        std::vector<double> tail;
        double v = 0.0;
        while (nums >> v)
            tail.push_back(v);
        const size_t n = segs.size();
        if (tail.size() != 3 + n || n > 8)
        {
            out += ":sys needs exactly x0 x1 h and one y0 per equation (" +
                   std::to_string(n) + " equations -> " + std::to_string(3 + n) +
                   " numbers)\n";
            logger.log(out, colError);
            return;
        }
        const double xs0 = tail[0], xs1 = tail[1], hs = tail[2];
        std::vector<double> ys0(tail.begin() + 3, tail.end());

        // Each stage re-bakes y1..yN into fresh compiles (the engine binds
        // user variables at compile time; parsing small exprs is cheap).
        std::vector<std::function<double(double, const std::vector<double> &)>> sysFns;
        for (size_t i = 0; i < n; ++i)
        {
            const std::string segText = segs[i];
            sysFns.push_back([segText](double x, const std::vector<double> &ys) {
                std::map<std::string, double> varsMap;
                for (size_t j = 0; j < ys.size(); ++j)
                    varsMap["y" + std::to_string(j + 1)] = ys[j];
                math::Expression e;
                std::string eerr;
                if (!e.compile(segText, true, &varsMap, eerr))
                    return std::numeric_limits<double>::quiet_NaN();
                bool ok = false;
                double val = e.evaluate(x, ok);
                return ok ? val : std::numeric_limits<double>::quiet_NaN();
            });
        }
        calc::SysResult sys = calc::solveOdeSystem(sysFns, xs0, ys0, xs1, hs);
        if (!sys.ok)
        {
            out += ":sys: " + sys.error + " \n";
            logger.log(out, colError);
            return;
        }
        out += "System solution at x = " + math::formatNumber(xs1) + ":\n";
        for (size_t i = 0; i < n; ++i)
            out += "  y" + std::to_string(i + 1) + " = " + math::formatNumber(sys.finals[i]) + "\n";
        if (!sys.points.empty())
        {
            graph.setSeries(sys.points[0]); // first component drawn in orange
            std::string gerr;
            (void)gerr;
        }
        logger.log(out, colInfo);
        return;
    }

    if (cmd == ":daemon")
    {
        std::string arg = trim(input.substr(cmd.size()));
        if (arg == "off")
        {
            daemon_.close();
            out += "Daemon store disconnected \n";
            logger.log(out, colInfo);
        }
        else if (arg == "shutdown")
        {
            std::string serr;
            if (!daemon_.connected())
                serr = "not connected to a daemon";
            else if (!daemon_.shutdownDaemon(serr))
            { /* serr set */ }
            if (!serr.empty())
            {
                out += ":daemon shutdown: " + serr + " \n";
                logger.log(out, colError);
            }
            else
            {
                out += "Daemon process stopped \n";
                logger.log(out, colInfo);
            }
        }
        else
        {
            int port = std::atoi(arg.c_str());
            if (port <= 0 || port > 65535)
            {
                out += "Usage: :daemon <port>   (or ':daemon off') \n";
                logger.log(out, colError);
            }
            else
            {
                std::string derr;
                if (!daemon_.connect("127.0.0.1", port, derr))
                {
                    out += "daemon: " + derr + " \n";
                    logger.log(out, colError);
                }
                else
                {
                    daemonPull(vars);
                    out += "Connected to DearMathDaemon on 127.0.0.1:" + std::to_string(port) +
                           "  (assignments now shared) \n";
                    logger.log(out, colInfo);
                }
            }
        }
        return;
    }

    if (cmd == ":hold")
    {
        std::string arg = trim(input.substr(cmd.size()));
        if (arg == "on")
            hold_ = true;
        else if (arg == "off")
            hold_ = false;
        else
            hold_ = !hold_;
        out += std::string("hold ") + (hold_ ? "ON" : "off") + " - ";
        out += hold_ ? ":plot/:ode now STACK curves in the Graph window"
                     : ":plot/:ode replace the graph again";
        out += " \n";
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
        if (hold_)
        {
            // Hold mode: sample f over the current view and stack it as a
            // coloured series instead of replacing the live curve.
            std::string serr;
            if (!graph.addFunctionSeries(expr, serr))
            {
                out += serr + " \n";
                logger.log(out, colError);
                return;
            }
            showGraph = true;
            out += "stacked y = " + expr + "  (" +
                   std::to_string(graph.seriesCount()) + " curves on graph) \n";
            std::string stex;
            {
                math::Expression pe;
                std::string perr;
                if (pe.compile(expr, true, &vars.values(), perr))
                    stex = "y = " + pe.toLatex();
            }
            logger.logMath(out, stex, std::string(), colInfo);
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
        std::string tex;
        {
            math::Expression pe;
            std::string perr;
            if (pe.compile(expr, true, &vars.values(), perr))
                tex = "y = " + pe.toLatex();
        }
        logger.logMath(out, tex, std::string(), colInfo);
        return;
    }

    if (cmd == ":tex")
    {
        std::string expr = trim(input.substr(cmd.size()));
        if (expr.empty())
        {
            out += "Usage: :tex <expression>   (typeset as LaTeX, e.g. :tex (-b+sqrt(b^2-4ac))/(2a)) \n";
            logger.log(out, colError);
            return;
        }
        std::string latex, err;
        if (!texTypeset(expr, latex, err))
        {
            out += err + " \n";
            logger.log(out, colError);
            return;
        }
        m_showFormula = true;
        out += "Typeset: " + latex + " \n";
        const bool raw = expr.find('\\') != std::string::npos;
        logger.logMath(out, latex, raw ? std::string() : expr, colInfo);
        return;
    }

    if (cmd == ":steps")
    {
        std::string expr = trim(input.substr(cmd.size()));
        if (expr.empty())
        {
            out += "Usage: :steps <expression>   (rewrites one operation at a time) \n";
            logger.log(out, colError);
            return;
        }
        math::Expression e;
        std::string err;
        if (!e.compileSymbolic(expr, err))
        {
            out += err + " \n";
            logger.log(out, colError);
            return;
        }
        std::vector<math::EvalStep> st;
        if (!e.steps(st, err))
        {
            out += (err.empty() ? "could not trace steps" : err) + " \n";
            logger.log(out, colError);
            return;
        }
        if (st.size() <= 1)
        {
            out += "Nothing to do: already fully resolved. \n";
            logger.log(out, colInfo);
            return;
        }
        for (size_t i = 0; i < st.size(); ++i)
        {
            std::string line = "step " + std::to_string(i) + " (" + st[i].rule + "): " +
                               st[i].latex + " \n";
            // Attach the LaTeX so every state has its own [TeX] render button.
            logger.logMath(line, st[i].latex, std::string(), colResult);
        }
        return;
    }

    if (cmd == ":diffsteps")
    {
        std::string expr = trim(input.substr(cmd.size()));
        if (expr.empty())
        {
            out += "Usage: :diffsteps <expr>   (differentiation rule by rule) \n";
            logger.log(out, colError);
            return;
        }
        math::Expression e;
        std::string err;
        if (!e.compileSymbolic(expr, err)) // x stays a free variable
        {
            out += err + " \n";
            logger.log(out, colError);
            return;
        }
        std::vector<math::DiffStep> st;
        if (!e.differentiateSteps(st, err))
        {
            out += (err.empty() ? "cannot differentiate this expression" : err) + " \n";
            logger.log(out, colError);
            return;
        }
        for (size_t i = 0; i < st.size(); ++i)
        {
            std::string tex = "\\frac{d}{dx}\\left[" + st[i].from + "\\right] \to " + st[i].to;
            std::string line = "d/dx step " + std::to_string(i) + " (" + st[i].rule + "): " +
                               st[i].from + " -> " + st[i].to + " \n";
            logger.logMath(line, tex, std::string(), colResult);
        }
        return;
    }

    if (cmd == ":note")
    {
        notebookOn_ = !notebookOn_;
        out += notebookOn_ ? "Notebook opened (minimal black-on-white view) \n"
                           : "Notebook closed \n";
        logger.log(out, colInfo);
        return;
    }

    if (cmd == ":save" || cmd == ":load")
    {
        std::string path = trim(input.substr(cmd.size()));
        if (path.empty())
        {
            out += "Usage: :save <file>  /  :load <file>   (session variables) \n";
            logger.log(out, colError);
            return;
        }
        if (cmd == ":save")
        {
            std::ofstream f(path);
            if (!f)
            {
                out += "cannot open " + path + " for writing \n";
                logger.log(out, colError);
                return;
            }
            f << std::setprecision(17);
            size_t n = 0;
            for (const auto &kv : vars.all())
            {
                const auto &e = kv.second;
                if (e.kind == VarStore::Kind::Scalar)
                    f << "s " << kv.first << " " << e.value << "\n";
                else if (e.kind == VarStore::Kind::Complex)
                    f << "c " << kv.first << " " << e.cvalue.real() << " "
                      << e.cvalue.imag() << "\n";
                else
                {
                    f << "m " << kv.first << " " << e.matrix.rows << " "
                      << e.matrix.cols;
                    for (double v : e.matrix.d)
                        f << " " << v;
                    f << "\n";
                }
                ++n;
            }
            out += "saved " + std::to_string(n) + " variables to " + path + " \n";
            logger.log(out, colResult);
            return;
        }

        std::ifstream f(path);
        if (!f)
        {
            out += "cannot open " + path + " \n";
            logger.log(out, colError);
            return;
        }
        std::string tag;
        std::string name;
        size_t n = 0;
        while (f >> tag >> name)
        {
            if (tag == "s")
            {
                double v = 0.0;
                if (!(f >> v))
                    break;
                vars.set(name, v, false);
            }
            else if (tag == "c")
            {
                double re = 0.0, im = 0.0;
                if (!(f >> re >> im))
                    break;
                vars.set(name, std::complex<double>(re, im), false);
            }
            else if (tag == "m")
            {
                int r = 0, k = 0;
                math::Matrix mt;
                if (!(f >> r >> k) || r <= 0 || k <= 0)
                    break;
                mt.rows = r;
                mt.cols = k;
                mt.d.resize(size_t(r) * size_t(k));
                bool bad = false;
                for (auto &v : mt.d)
                    if (!(f >> v))
                        bad = true;
                if (bad)
                    break;
                vars.set(name, mt, false);
            }
            else
                break; // unknown line: stop, keep what loaded so far
            ++n;
        }
        out += "loaded " + std::to_string(n) + " variables from " + path + " \n";
        logger.log(out, colResult);
        return;
    }

    if (cmd == ":solvesteps")
    {
        std::string expr;
        std::vector<double> p;
        std::string ps = trim(input.substr(cmd.size()));
if (!splitTrailingNumbers(ps, 2, expr, p))
{
    p.clear();
    if (!splitTrailingNumbers(ps, 0, expr, p))
    {
        out += "Usage: :solvesteps <expr(x)> [a b]   (exact when polynomial, else bisection) \n";
        logger.log(out, colError);
        return;
    }
}
        math::Expression e;
        std::string error;
        if (!e.compile(expr, true, &vars.values(), error))
        {
            out += error + " \n";
            logger.log(out, colError);
            return;
        }
        // Exact algebra first: polynomial -> rational roots, Ruffini,
        // quadratic formula, Cardano. Bisection only as fallback.
        {
            std::vector<double> cf;
            int deg = 0;
            std::string perr;
            if (poly::coefficients(expr, cf, deg, perr))
            {
                const double lo = p.size() == 2 ? p[0] : 0.0;
                const double hi = p.size() == 2 ? p[1] : lo;
                const poly::SolveResult pr = poly::solve(cf, deg, lo, hi);
                for (const auto &st : pr.steps)
                    logger.logMath(st.text + " ", st.latex, std::string(), colResult);
                if (!pr.roots.empty())
                {
                    double pick = pr.roots.front();
                    if (p.size() == 2)
                        for (double r : pr.roots)
                            if (r >= lo && r <= hi)
                            {
                                pick = r;
                                break;
                            }
                    vars.set("ans", pick, true);
                    std::string all;
                    for (size_t ri = 0; ri < pr.roots.size(); ++ri)
                    {
                        if (ri)
                            all += ", ";
                        all += math::formatNumber(pr.roots[ri]);
                    }
                    out += "roots: " + all + "   (x = " +
                           math::formatNumber(pick) + " stored in ans) \n";
                    logger.log(out, colResult);
                }
                else
                {
                    out += (pr.note.empty() ? "no real roots" : pr.note) + " \n";
                    logger.log(out, colInfo);
                }
                return;
            }
        }
        std::vector<calc::RootStep> tr;
        calc::Result r = calc::findRoot(
            [&](double x) { return evalAnalysis(e, x); }, p[0], p[1], &tr);
        for (size_t si = 0; si < tr.size(); ++si)
{
    // Long bisections: show head + tail so the trace stays readable.
    if (tr.size() > 12 && si >= 8 && si < tr.size() - 2)
    {
        if (si == 8)
        {
            out += "... " + std::to_string(tr.size() - 10) + " more bisections ... \n";
            logger.log(out, colInfo);
        }
        continue;
    }
    const auto &s = tr[si];
    std::string line = "bisect " + std::to_string(s.iter) + ": mid " +
                           math::formatNumber(s.mid) + "  f(mid) = " +
                           math::formatNumber(s.fm) + " \n";
    std::string tex = "\\left[" + math::formatNumber(s.a) + ",\\ " +
                      math::formatNumber(s.b) + "\\right] \\quad m = " +
                      math::formatNumber(s.mid) + ",\\quad f(m) = " +
                      math::formatNumber(s.fm);
    logger.logMath(line, tex, std::string(), colResult);
}
        if (r.ok)
        {
            vars.set("ans", r.value, true);
            out += "root x = " + math::formatNumber(r.value) +
                   "   (" + std::to_string(tr.size()) + " steps, stored in ans) \n";
            logger.log(out, colResult);
        }
        else
        {
            out += r.error + " \n";
            logger.log(out, colError);
        }
        return;
    }

    if (cmd == ":factor")
    {
        const std::string expr = trim(input.substr(cmd.size()));
        std::vector<double> cf;
        int deg = 0;
        std::string perr;
        if (expr.empty() || !poly::coefficients(expr, cf, deg, perr))
        {
            out += (perr.empty() ? "Usage: :factor <polynomial in x>" : perr) + " \n";
            logger.log(out, colError);
            return;
        }
        const poly::FactorResult f = poly::factorize(cf, deg);
        for (const auto &st : f.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!f.note.empty())
        {
            out += f.note + " \n";
            logger.log(out, colInfo);
        }
        if (!f.factored.empty())
            logger.logMath("= " + f.factored + " ", f.factoredTex, expr, colResult);
        return;
    }
    if (cmd == ":gcd" || cmd == ":lcm" || cmd == ":bezout" ||
        cmd == ":modinv" || cmd == ":cong" || cmd == ":crt" ||
        cmd == ":prime" || cmd == ":fact" || cmd == ":choose" ||
        cmd == ":perm" || cmd == ":distr" || cmd == ":crep" ||
        cmd == ":pascal" || cmd == ":binom")
    {
        std::vector<long long> iv;
        std::string ierr;
        if (!numth::parseInts(input.substr(cmd.size()), iv, ierr))
        {
            out += (ierr.empty() ? ("Usage: " + cmd + " <integers>") : ierr) + " \n";
            logger.log(out, colError);
            return;
        }
        numth::Trace t;
        if (cmd == ":gcd" && iv.size() == 2) t = numth::gcdSteps(iv[0], iv[1]);
        else if (cmd == ":lcm" && iv.size() == 2) t = numth::lcmSteps(iv[0], iv[1]);
        else if (cmd == ":bezout" && iv.size() == 2) t = numth::bezoutSteps(iv[0], iv[1]);
        else if (cmd == ":modinv" && iv.size() == 2) t = numth::modInvSteps(iv[0], iv[1]);
        else if (cmd == ":cong" && iv.size() == 3) t = numth::congSteps(iv[0], iv[1], iv[2]);
        else if (cmd == ":prime" && iv.size() == 1) t = numth::factorSteps(iv[0]);
        else if (cmd == ":fact" && iv.size() == 1) t = numth::factSteps(iv[0]);
        else if (cmd == ":choose" && iv.size() == 2) t = numth::chooseSteps(iv[0], iv[1]);
        else if (cmd == ":perm" && iv.size() == 1) t = numth::permSteps(iv[0]);
        else if (cmd == ":distr" && iv.size() == 2) t = numth::arrangementsSteps(iv[0], iv[1]);
        else if (cmd == ":crep" && iv.size() == 2) t = numth::chooseRepSteps(iv[0], iv[1]);
        else if (cmd == ":pascal" && iv.size() == 1) t = numth::pascalSteps(iv[0]);
        else if (cmd == ":binom" && iv.size() == 1) t = numth::binomialSteps(iv[0]);
        else if (cmd == ":crt" && iv.size() >= 4 && iv.size() % 2 == 0)
        {
            std::vector<std::pair<long long, long long>> cs;
            for (size_t k = 0; k + 1 < iv.size(); k += 2)
                cs.push_back({iv[k], iv[k + 1]});
            t = numth::crtSteps(cs);
        }
        else
        {
            out += "Usage: " + cmd + " <integers>   (:cong a b m, :crt a1 m1 a2 m2 ...) \n";
            logger.log(out, colError);
            return;
        }
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    // Series convergence + Euclidean-space methods.
    if (cmd == ":series")
    {
        series::Trace t = series::seriesSteps(trim(input.substr(cmd.size())));
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":study")
    {
        fcn::Trace t = fcn::studySteps(trim(input.substr(cmd.size())));
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":ineq")
    {
        ineq::Trace t = ineq::ineqSteps(trim(input.substr(cmd.size())));
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":triineq")
    {
        tri::Trace t = tri::triIneqSteps(trim(input.substr(cmd.size())));
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":limsteps")
    {
        // '<expr> <a>': the trailing point may be inf/-inf, which
        // splitTrailingNumbers refuses (not finite), so scan tokens first.
        const std::string rest = trim(input.substr(cmd.size()));
        std::string expr;
        double a = 0.0;
        bool got = false;
        {
            std::istringstream is(rest);
            std::string tok, sofar;
            while (is >> tok)
            {
                if (tok == "inf" || tok == "+inf" || tok == "-inf")
                {
                    a = (tok == "-inf") ? -std::numeric_limits<double>::infinity()
                                        : std::numeric_limits<double>::infinity();
                    got = !sofar.empty();
                    break;
                }
                if (!sofar.empty())
                    sofar += " ";
                sofar += tok;
            }
            if (got)
                expr = trim(sofar);
            else
            {
                std::vector<double> p;
                got = splitTrailingNumbers(rest, 1, expr, p);
                if (got)
                    a = p[0];
            }
        }
        if (!got)
        {
            out += "Usage: :limsteps <expr(x)> <a>   (a may be inf / -inf)\n";
            logger.log(out, colError);
            return;
        }
        lim::Trace t = lim::limitSteps(expr, a);
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":trigeq")
    {
        tri::Trace t = tri::trigSteps(trim(input.substr(cmd.size())));
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":improper")
    {
        std::istringstream is(trim(input.substr(cmd.size())));
        std::string ta, tb, rest;
        if (!(is >> ta >> tb) || !std::getline(is, rest) || trim(rest).empty())
        {
            out += ":improper <a> <b> <f(x)>   e.g. :improper 1 inf 1/x^2 \n";
            logger.log(out, colError);
            return;
        }
        double a = 0.0;
        double b = 0.0;
        if (!parseNumberToken(ta, a, true) || !parseNumberToken(tb, b, true))
        {
            out += "Improper integral bounds must be numbers, inf or -inf \n";
            logger.log(out, colError);
            return;
        }
        imp::Trace t = imp::improperSteps(trim(rest), a, b);
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    if (cmd == ":cross" || cmd == ":proj" || cmd == ":angle" || cmd == ":dep")
    {
        std::string rest = trim(input.substr(cmd.size()));
        eigen::Trace t;
        if (cmd == ":dep")
        {
            math::MatResult mr = math::matEval(rest, vars.matrices());
            if (!mr.ok || !mr.isMatrix)
            {
                out += ":dep <rows=vectors>   e.g. :dep [1,2;2,4] \n";
                logger.log(out, colError);
                return;
            }
            t = eigen::depSteps(mr.matrix);
        }
        else
        {
            std::string lhs, rhs;
            if (!eigen::splitTwoLiterals(rest, lhs, rhs))
            {
                out += "need two vectors: " + cmd +
                       " [a1,a2,a3] [b1,b2,b3] \n";
                logger.log(out, colError);
                return;
            }
            math::MatResult ma = math::matEval(lhs, vars.matrices());
            math::MatResult mb = math::matEval(rhs, vars.matrices());
            if (!ma.ok || !mb.ok || !ma.isMatrix || !mb.isMatrix)
            {
                out += "bad vector literal \n";
                logger.log(out, colError);
                return;
            }
            t = cmd == ":cross" ? eigen::crossSteps(ma.matrix, mb.matrix)
                : cmd == ":proj" ? eigen::projSteps(ma.matrix, mb.matrix)
                                 : eigen::angleSteps(ma.matrix, mb.matrix);
        }
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    // Linear algebra homework methods: :eig <A>, :gs <rows=vectors>, :rc <A|b>.
    if (cmd == ":eig" || cmd == ":gs" || cmd == ":rc")
    {
        std::string rest = trim(input.substr(cmd.size()));
        math::MatResult mr = math::matEval(rest, vars.matrices());
        if (!mr.ok || !mr.isMatrix)
        {
            out += (mr.error.empty() ? "need a matrix literal or name"
                                     : mr.error) + " \n";
            logger.log(out, colError);
            return;
        }
        eigen::Trace t = cmd == ":eig" ? eigen::eigenSteps(mr.matrix)
                       : cmd == ":gs"  ? eigen::gramSchmidtSteps(mr.matrix)
                                       : eigen::roucheCapelliSteps(mr.matrix);
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    // Limit and Taylor (Peano) commands: :limit <f> a|inf, :taylor <f> x0 n.
    if (cmd == ":limit" || cmd == ":taylor" || cmd == ":taylorerr" ||
        cmd == ":powseries" || cmd == ":taylorseries")
    {
        std::string rest = trim(input.substr(cmd.size()));
        std::string expr;
        limits::Trace t;
        if (cmd == ":limit")
        {
            std::string low = rest;
            for (auto &ch : low)
                ch = (char)std::tolower((unsigned char)ch);
            double a = 0.0;
            bool atInf = false;
            if (low.size() >= 5 && low.compare(low.size() - 5, 5, " -inf") == 0)
            {
                expr = trim(rest.substr(0, rest.size() - 5));
                atInf = true;
                a = -1.0;
            }
            else if (low.size() >= 4 &&
                     (low.compare(low.size() - 4, 4, " inf") == 0 ||
                      low.compare(low.size() - 4, 4, " +inf") == 0))
            {
                expr = trim(rest.substr(0, rest.size() - 4));
                atInf = true;
                a = 1.0;
            }
            else
            {
                std::vector<double> p;
                if (!splitTrailingNumbers(rest, 1, expr, p))
                {
                    out += ":limit <expr(x)> <a | inf | -inf> \n";
                    logger.log(out, colError);
                    return;
                }
                a = p[0];
            }
            math::Expression e;
            std::string err;
            if (!e.compile(expr, true, err))
            {
                out += "compile: " + err + " \n";
                logger.log(out, colError);
                return;
            }
            t = limits::limitAt(e, a, atInf);
        }
        else if (cmd == ":powseries")
        {
            std::vector<double> p;
            double px0 = 0.0;
            expr = rest;
            if (splitTrailingNumbers(rest, 1, expr, p))
                px0 = p[0];
            t = series::radiusSteps(expr, px0);
            for (const auto &st : t.steps)
                logger.logMath(st.text + " ", st.latex, std::string(), colResult);
            if (!t.ok)
            {
                out += t.error + " \n";
                logger.log(out, colError);
                return;
            }
            logger.logMath(t.result + " ", t.resultTex, input, colResult);
            return;
        }
        else if (cmd == ":taylorseries")
        {
            std::vector<double> p;
            double px0 = 0.0;
            expr = rest;
            if (splitTrailingNumbers(rest, 1, expr, p))
                px0 = p[0];
            t = series::taylorSeriesSteps(expr, px0);
            for (const auto &st : t.steps)
                logger.logMath(st.text + " ", st.latex, std::string(), colResult);
            if (!t.ok)
            {
                out += t.error + " \n";
                logger.log(out, colError);
                return;
            }
            logger.logMath(t.result + " ", t.resultTex, input, colResult);
            return;
        }
        else
        {
            std::vector<double> p;
            const bool te = cmd == ":taylorerr";
            if (!splitTrailingNumbers(rest, te ? 3 : 2, expr, p))
            {
                out += te ? ":taylorerr <expr(x)> <x0> <degree> <x> \n"
                          : ":taylor <expr(x)> <x0> <degree> \n";
                logger.log(out, colError);
                return;
            }
            math::Expression e;
            std::string err;
            if (!e.compile(expr, true, err))
            {
                out += "compile: " + err + " \n";
                logger.log(out, colError);
                return;
            }
            t = te ? limits::taylorErrAt(e, p[0], (int)p[1], p[2])
                   : limits::taylorAt(e, p[0], (int)p[1]);
        }
        for (const auto &st : t.steps)
            logger.logMath(st.text + " ", st.latex, std::string(), colResult);
        if (!t.ok)
        {
            out += t.error + " \n";
            logger.log(out, colError);
            return;
        }
        logger.logMath(t.result + " ", t.resultTex, input, colResult);
        return;
    }
    // Analysis commands: root, integral, derivative, ODE.
    if (cmd == ":solve" || cmd == ":int" || cmd == ":sum" || cmd == ":diff" ||
        cmd == ":ode" || cmd == ":ode45" || cmd == ":bdf")
    {
        size_t need = (cmd == ":diff")   ? 1
                      : (cmd == ":sum")  ? 2
                      : (cmd == ":ode")  ? 4
                      : (cmd == ":ode45") ? 3
                      : (cmd == ":bdf")   ? 3
                                          : 2;
        std::string expr;
        std::vector<double> p;
        if (!splitTrailingNumbers(trim(input.substr(cmd.size())), need, expr, p,
                                  cmd == ":int"))
        {
            if (cmd == ":solve")
                out += "Usage: :solve <expr(x)> <a> <b>   (root of expr in [a,b]) \n";
            else if (cmd == ":int")
                out += "Usage: :int <expr(x)> <a> <b>   (definite integral) \n";
            else if (cmd == ":sum")
                out += "Usage: :sum <expr(x)> <first> <last>   (finite sum) \n";
            else if (cmd == ":ode45")
                out += "Usage: :ode45 <expr(x,y)> <x0> <y0> <x1>   (adaptive RK45) \n";
            else if (cmd == ":bdf")
                out += "Usage: :bdf <expr(x,y)> <x0> <y0> <x1>   (stiff BDF1/BDF2, Newton) \n";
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

        if (cmd == ":int" && (!std::isfinite(p[0]) || !std::isfinite(p[1])))
        {
            auto boundToken = [](double value) -> std::string
            {
                if (std::isinf(value))
                    return value < 0.0 ? "-inf" : "inf";
                return math::formatNumber(value);
            };
            handleCommand(":improper " + boundToken(p[0]) + " " + boundToken(p[1]) +
                              " " + expr,
                          graph, showGraph, vars);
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

        if (cmd == ":sum")
        {
            constexpr double maxSafeInteger = 9007199254740991.0;
            if (std::floor(p[0]) != p[0] || std::floor(p[1]) != p[1] ||
                p[0] < -maxSafeInteger || p[0] > maxSafeInteger ||
                p[1] < -maxSafeInteger || p[1] > maxSafeInteger)
            {
                out += "Sum bounds must be integers in a safe range \n";
                logger.log(out, colError);
                return;
            }
            const long long first = static_cast<long long>(p[0]);
            const long long last = static_cast<long long>(p[1]);
            calc::SumResult r = calc::summation(
                [&](double x) { return evalAnalysis(e, x); }, first, last);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "sum = " + math::formatNumber(r.value) + "   (stored in ans) \n";
                logger.logMath(out,
                               "\\sum_{x=" + math::formatNumber(p[0]) + "}^{" +
                                   math::formatNumber(p[1]) + "} " + e.toLatex() +
                                   " = " + math::formatNumber(r.value),
                               expr, colResult);
            }
            else
            {
                out += r.error + " \n";
                logger.log(out, colError);
            }
            return;
        }

        if (cmd == ":solve")
        {
            calc::Result r = calc::findRoot(
                [&](double x) { return evalAnalysis(e, x); }, p[0], p[1]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "root x = " + math::formatNumber(r.value) + "   (stored in ans) \n";
                logger.logMath(out, "f(x) = 0 \\quad x = " + math::formatNumber(r.value),
                               expr, colResult);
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
                [&](double x) { return evalAnalysis(e, x); }, p[0], p[1]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "integral = " + math::formatNumber(r.value) + "   (stored in ans) \n";
                logger.logMath(out,
                               "\\int_{" + math::formatNumber(p[0]) + "}^{" +
                                   math::formatNumber(p[1]) + "} " + e.toLatex() +
                                   "\\,dx = " + math::formatNumber(r.value),
                               expr, colResult);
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
                [&](double x) { return evalAnalysis(e, x); }, p[0]);
            if (r.ok)
            {
                vars.set("ans", r.value, true);
                out += "f'(" + math::formatNumber(p[0]) + ") = " + math::formatNumber(r.value) +
                       "   (stored in ans) \n";
                logger.logMath(out,
                               "\\frac{d}{dx}\\left[" + e.toLatex() +
                                   "\\right]_{x=" + math::formatNumber(p[0]) +
                                   "} = " + math::formatNumber(r.value),
                               expr, colResult);
            }
            else
            {
                out += r.error + " \n";
                logger.log(out, colError);
            }
            return;
        }

        // :ode expr x0 y0 x1 h  |  :ode45 expr x0 y0 x1 (adaptive RK45)
        auto odeF = [&](double x, double y) { return evalAnalysis(e, x, y); };
        calc::OdeResult o =
            (cmd == ":ode45")
                ? calc::solveOdeRK45(odeF, p[0], p[1], p[2])
                : (cmd == ":bdf")
                ? calc::solveOdeBDF(odeF, p[0], p[1], p[2])
                : calc::solveOde(odeF, p[0], p[1], p[2], p[3]);
        if (!o.ok)
        {
            out += o.error + " \n";
            logger.log(out, colError);
            return;
        }
        vars.set("ans", o.points.back().second, true);
        out += "y(" + math::formatNumber(p[2]) + ") = " +
               math::formatNumber(o.points.back().second) + "   (stored in ans) \n";
        logger.logMath(out,
                       "y' = " + e.toLatex() + "\\quad y(" + math::formatNumber(p[0]) +
                           ") = " + math::formatNumber(p[1]) + ",\\quad y(" +
                           math::formatNumber(p[2]) + ") = " +
                           math::formatNumber(o.points.back().second),
                       std::string(), colResult);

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
        if (hold_)
            graph.addPointSeries(o.points, "ode y' = " + expr);
        else
            graph.setSeries(o.points);
        if (!hold_)
            graph.setRange(xlo - xpad, xhi + xpad, ylo - pad, yhi + pad);
        showGraph = true;
        logger.log(out + "plotted " + std::to_string(o.points.size()) +
                       " solution points" + (hold_ ? " (stacked)" : " (orange)") + " \n",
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
            [&](double x, double y, double v) { return evalAnalysis(e, x, y, v); },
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
        if (hold_)
            graph.addPointSeries(o.points, "ode y' = " + expr);
        else
            graph.setSeries(o.points);
        if (!hold_)
            graph.setRange(xlo - xpad, xhi + xpad, ylo - pad, yhi + pad);
        showGraph = true;
        logger.log(out + "plotted " + std::to_string(o.points.size()) +
                       " solution points" + (hold_ ? " (stacked)" : " (orange)") + " \n",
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

// Case-insensitive prefix test.
static bool iPrefix(const std::string &s, const std::string &prefix)
{
    if (s.size() < prefix.size())
        return false;
    for (size_t i = 0; i < prefix.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i])))
            return false;
    return true;
}

// Candidate pool for a partially typed word: ':' commands, or engine names
// (functions + constants) plus the user's own stored variables.
std::vector<std::string> Console::candidatesFor(const std::string &word) const
{
    std::vector<std::string> pool;
    if (!word.empty() && word[0] == ':')
    {
        for (const char *cmd : {":clear", ":daemon", ":diff", ":diffsteps", ":forget", ":help",
                                ":bdf", ":hold", ":int", ":load", ":note", ":ode", ":ode2", ":ode45", ":plot", ":range", ":save",
                                ":bezout", ":binom", ":choose", ":cong", ":crep", ":factor", ":limit", ":taylor", ":taylorerr", ":powseries", ":taylorseries", ":study", ":improper", ":ineq", ":trigeq", ":limsteps", ":triineq", ":eig", ":gs", ":rc", ":series", ":cross", ":proj", ":angle", ":dep", ":solve", ":solvesteps", ":crt", ":distr", ":fact", ":gcd", ":lcm", ":modinv", ":pascal", ":perm", ":prime", ":steps", ":sys", ":tex", ":vars"})
            pool.emplace_back(cmd);
    }
    else
    {
        pool = math::knownNames();
        if (curVars)
            for (const auto &kv : curVars->all())
                pool.push_back(kv.first);
        std::sort(pool.begin(), pool.end());
        pool.erase(std::unique(pool.begin(), pool.end()), pool.end());
    }
    std::vector<std::string> out;
    for (const auto &n : pool)
        if (iPrefix(n, word) && n != word)
            out.push_back(n);
    return out;
}

int Console::TextEditCallback(ImGuiInputTextCallbackData *data)
{
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion)
    {
        // TAB: complete the identifier right before the cursor. Repeated TAB
        // cycles through the remaining candidates.
        int start = data->CursorPos;
        while (start > 0 && (std::isalnum(static_cast<unsigned char>(data->Buf[start - 1])) ||
                             data->Buf[start - 1] == '_'))
            --start;
        if (start > 0 && data->Buf[start - 1] == ':')
            --start; // include the ':' of a command word
        const std::string word(data->Buf + start, size_t(data->CursorPos - start));
        if (word.empty())
            return 0;

        // tcsh-style cycling: the candidate list is frozen at the first TAB
        // and later TABs rotate through it, wrapping back to the original
        // word. (Rebuilding the list per TAB used to collapse to a
        // single-candidate list, e.g. cos->cosh, and cycle forever on it.)
        const std::string current = completionIdx < completions_.size()
                                        ? completions_[completionIdx]
                                        : completionWord_;
        if (completions_.empty() || word != current)
        {
            completions_ = candidatesFor(word);
            completionWord_ = word;
            completionIdx = 0;
            if (completions_.empty())
                return 0;
        }
        else
        {
            // +1 slot past the list = back to the word the user typed.
            completionIdx = (completionIdx + 1) % (completions_.size() + 1);
        }
        const std::string m = completionIdx < completions_.size()
                                  ? completions_[completionIdx]
                                  : completionWord_;
        data->DeleteChars(start, data->CursorPos - start);
        data->InsertChars(start, m.c_str());
        data->BufDirty = true;
        return 0;
    }

    if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory)
        return 0;
    if (data->EventKey != ImGuiKey_UpArrow && data->EventKey != ImGuiKey_DownArrow)
        return 0;

    const std::string *entry = nullptr;
    static const std::string empty;

    // MATLAB-style: with text already typed, Up/Down jump between history
    // entries starting with that prefix; without text, plain browsing.
    const std::string prefix(data->Buf, size_t(data->BufTextLen));
    const auto startsWith = [&](const std::string &s)
    {
        return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
    };

    if (data->EventKey == ImGuiKey_UpArrow)
    {
        if (history.empty())
            return 0;
        if (!prefix.empty())
        {
            int from = historyPos == -1 ? int(history.size()) - 1 : historyPos - 1;
            for (int i = from; i >= 0; --i)
                if (startsWith(history[size_t(i)]))
                {
                    historyPos = i;
                    entry = &history[size_t(i)];
                    break;
                }
            if (!entry)
                return 0; // keep what the user typed
        }
        else
        {
            if (historyPos == -1)
                historyPos = int(history.size()) - 1;
            else if (historyPos > 0)
                --historyPos;
            entry = &history[size_t(historyPos)];
        }
    }
    else // DownArrow
    {
        if (historyPos == -1)
            return 0;
        if (!prefix.empty())
        {
            for (int i = historyPos + 1; i < int(history.size()); ++i)
                if (startsWith(history[size_t(i)]))
                {
                    historyPos = i;
                    entry = &history[size_t(i)];
                    break;
                }
            if (!entry)
                entry = &empty; // back to a fresh line with nothing matched
        }
        else
        {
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

    // Live agent assist: while :daemon is connected, refresh the shared store
    // a few times a minute so agent-side SETs land without reconnecting, and
    // tell the human what moved.
    if (daemon_.connected())
    {
        auto now = std::chrono::steady_clock::now();
        if (now - m_daemonPollAt >= std::chrono::seconds(3))
        {
            m_daemonPollAt = now;
            auto changed = daemonPull(vars);
            if (!changed.empty())
            {
                std::string list;
                for (size_t i = 0; i < changed.size() && i < 12; ++i)
                {
                    if (i)
                        list += ", ";
                    list += changed[i];
                }
                logger.log("daemon updated: " + list + " \n", colInfo);
            }

            // Agent console injection: drain EXEC lines and run them exactly
            // like typed input, echoed with an 'agent>' marker (own colour).
            auto ex = daemon_.request("EXECPOLL");
            for (const std::string &l : ex.lines)
            {
                logger.log("agent> " + l + " \n", ImVec4(0.45f, 0.75f, 1.0f, 1.0f));
                executeLine(l, graph, showGraph, vars);
            }

            // Mirror the log tail so agents can read results back (LOGGET).
            {
                const auto &msgs = logger.messages();
                size_t start = msgs.size() > 40 ? msgs.size() - 40 : 0;
                std::string esc;
                for (size_t i = start; i < msgs.size(); ++i)
                    for (char ch : msgs[i].message)
                    {
                        if (ch == '\\')
                            esc += "\\\\";
                        else if (ch == '\n')
                            esc += "\\n";
                        else if (ch != '\r')
                            esc += ch;
                    }
                daemon_.request("LOGPOST " + esc);
            }
        }
    }

    if (log && isLoggerOn)
    {
        logger.draw(&log);
    }

    if (notebookOn_)
    {
        logger.drawNotebook(&notebookOn_);
    }

    // A [plot] button on a log line: the console owns the Graph, so it acts.
    if (std::string pexpr = logger.takePlotRequest(); !pexpr.empty())
    {
        std::string perr;
        if (graph.setExpression(pexpr, perr))
        {
            showGraph = true;
            logger.log("Plotting y = " + pexpr + " \n", colInfo);
        }
        else
            logger.log(perr + " \n", colError);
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

    curVars = &vars;
    ImGui::InputTextWithHint(
        "Console", "...", text, IM_ARRAYSIZE(text),
        ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackCompletion,
        [](ImGuiInputTextCallbackData *d) {
            return static_cast<Console *>(d->UserData)->TextEditCallback(d);
        },
        this);
    // Show what TAB would complete to (word = trailing identifier of the line).
    {
        int end = int(std::strlen(text));
        int start = end;
        while (start > 0 && (std::isalnum(static_cast<unsigned char>(text[start - 1])) ||
                             text[start - 1] == '_'))
            --start;
        if (start > 0 && text[start - 1] == ':')
            --start;
        const std::string word(text + start, size_t(end - start));
        auto cands = word.empty() ? std::vector<std::string>{} : candidatesFor(word);
        if (!cands.empty() && ImGui::IsItemFocused())
        {
            std::string preview;
            size_t shown = cands.size() < 6 ? cands.size() : 6;
            for (size_t i = 0; i < shown; ++i)
            {
                if (i)
                    preview += "   ";
                preview += cands[i];
            }
            if (cands.size() > shown)
                preview += "   ...";
            ImGui::TextDisabled("TAB: %s", preview.c_str());
        }
    }

    ImGui::SameLine();

    HelpMarker(

        "USER:\n"
        "Type a math expression and press Enter to evaluate it.\n"
        "Type :help for the list of commands.\n"
        "UP/DOWN arrows browse the command history.\n"
        "TAB autocompletes functions, constants, variables and :commands.\n"
        "Hold SHIFT or use mouse to select text.\n"
        "CTRL+Left/Right to word jump.\n"
        "CTRL+A or Double-Click to select all.\n"
        "CTRL+X,CTRL+C,CTRL+V clipboard.\n"
        "CTRL+Z,CTRL+Y undo/redo.\n"
        "ESCAPE to revert.\n");

    ImGui::End();

    drawFormulaWindow();
}

// ------------------------------------------------- daemon store bridge
namespace
{

std::string daemonScalar(double v)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.17g", v);
    return buf;
}

std::string daemonLiteral(const math::Matrix &m)
{
    std::string out = "[";
    for (int r = 0; r < m.rows; ++r)
    {
        out += r ? ",[" : "[";
        for (int c = 0; c < m.cols; ++c)
        {
            if (c)
                out += ",";
            out += daemonScalar(m.at(r, c));
        }
        out += "]";
    }
    return out + "]";
}

} // namespace

void Console::autoConnectFromEnv(VarStore &vars)
{
    // DEARMATH_DAEMON=<port>: agents can attach to a GUI instance from the
    // moment it starts (otherwise a human types :daemon <port>).
    const char *env = std::getenv("DEARMATH_DAEMON");
    if (!env || !*env)
        return;
    int port = std::atoi(env);
    if (port <= 0 || port > 65535)
        return;
    std::string err;
    if (daemon_.connect("127.0.0.1", port, err))
    {
        m_daemonPollAt = std::chrono::steady_clock::now();
        logger.log("auto-connected to daemon on 127.0.0.1:" + std::to_string(port) + " \n", colInfo);
        daemonPull(vars);
    }
    else
        logger.log("daemon auto-connect failed: " + err + " \n", colError);
}

std::vector<std::string> Console::daemonPull(VarStore &vars)
{
    std::vector<std::string> changed;
    std::string err;
    for (const std::string &key : daemon_.keys(err))
    {
        std::string val;
        if (!daemon_.get(key, val, err))
            continue;
        if (!val.empty() && val[0] == '[')
        {
            math::Matrix m;
            std::string perr;
            if (math::parseArrayLiteral(val, m, perr))
            {
                if (!vars.contains(key))
                    changed.push_back(key);
                vars.set(key, m, false);
            }
        }
        else
        {
            char *end = nullptr;
            double v = std::strtod(val.c_str(), &end);
            if (end != val.c_str() && *end == 0)
            {
                double old = 0.0;
                if (!vars.get(key, old) || old != v)
                    changed.push_back(key);
                vars.set(key, v, false);
            }
        }
    }
    return changed;
}

void Console::daemonPush(const std::string &name, VarStore &vars)
{
    std::string err;
    if (vars.isMatrix(name))
    {
        math::Matrix m;
        if (vars.get(name, m))
            daemon_.set(name, daemonLiteral(m), err);
    }
    else
    {
        std::complex<double> c(0.0, 0.0);
        if (vars.get(name, c) && c.imag() == 0.0)
            daemon_.set(name, daemonScalar(c.real()), err);
        // complex-valued vars stay local for now (daemon stores plain text;
        // round-tripping '3+4i' would need a parser on the daemon side)
    }
    if (!err.empty())
    {
        std::string out(ANSWERS);
        out += "daemon: " + err + " \n";
        logger.log(out, colError);
    }
}

// Constants missing from imgui's stripped GL loader (values from glcorearb.h).
#ifndef GL_TEXTURE_WRAP_S
#define GL_TEXTURE_WRAP_S 0x2802
#endif
#ifndef GL_TEXTURE_WRAP_T
#define GL_TEXTURE_WRAP_T 0x2803
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

bool Console::texTypeset(const std::string &expr, std::string &latexOut, std::string &errOut)
{
    // Dual path: natural math input goes through the AST printer; anything
    // containing a LaTeX command (\frac, \\sqrt...) is handed to MicroTeX raw.
    const bool raw = expr.find('\\') != std::string::npos;
    if (!raw)
{
    // Typeset-only notation the algebra parser rejects on purpose.
    static const std::map<std::string, std::string> bare =
        {{"sum", "\\sum"}, {"Sigma", "\\Sigma"},
         {"prod", "\\prod"}, {"infinity", "\\infty"},
         {"inf", "\\infty"}};
    auto bit = bare.find(trim(expr));
    if (bit != bare.end())
    {
        latexOut = bit->second;
    }
    else if ((expr.rfind("diff(", 0) == 0 ||
              expr.rfind("derivative(", 0) == 0) &&
             expr.back() == ')')
    {
        const std::string pre = expr.rfind("diff(", 0) == 0
                                      ? std::string("diff(")
                                      : std::string("derivative(");
        const std::string inner =
            expr.substr(pre.size(), expr.size() - pre.size() - 1);
        math::Expression ie;
        if (!ie.compileSymbolic(inner, errOut))
            return false;
        latexOut = "\\frac{d}{dx}\\left(" + ie.toLatex() +
                   "\\right)";
    }
    else
    {
        math::Expression e;
        if (!e.compileSymbolic(expr, errOut))
            return false;
        latexOut = e.toLatex();
    }
}
    else
    {
        latexOut = expr;
    }

    if (!texmath::init("fonts"))
    {
        errOut = "tex fonts not found (place ./fonts/latinmodern-math.clm2 next to DearMath)";
        return false;
    }
    texmath::Image im = texmath::render(latexOut, 28.0f, 0xFFFFFFFFu, 2.0f);
    if (im.rgba.empty())
    {
        errOut = "could not typeset formula";
        return false;
    }
    if (im.width > 2.05f * 720.0f) // keep the exact-2x sharp ratio
    {
        float fit = (2.0f * 720.0f) / (float)im.width;
        im = texmath::render(latexOut, 28.0f * fit, 0xFFFFFFFFu, 2.0f);
        if (im.rgba.empty())
        {
            errOut = "could not typeset formula";
            return false;
        }
    }

    if (!m_formulaTex)
        glGenTextures(1, &m_formulaTex);
    glBindTexture(GL_TEXTURE_2D, m_formulaTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.width, im.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data());
    m_formulaW = im.width;
    m_formulaH = im.height;
    m_formulaScale = im.displayScale;
    return true;
}

void Console::drawFormulaWindow()
{
    if (!m_showFormula || !m_formulaTex)
        return;
    ImGui::Begin("Formula", &m_showFormula);
    const float maxW = 720.0f;
    const float baseW = m_formulaW / m_formulaScale;
    float scale = baseW > maxW ? maxW / baseW : 1.0f;
    ImGui::Image((ImTextureID)(intptr_t)m_formulaTex,
                 ImVec2(baseW * scale, m_formulaH * scale / m_formulaScale));
    ImGui::End();
}
