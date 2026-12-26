// DearMath command-line interface: the same expression engine as the GUI,
// with no ImGui/GLFW/OpenGL dependency.
//
// Modes:
//   DearMathCLI "expr" [...]   one-shot: evaluate joined args, print, exit
//   DearMathCLI -              script: read lines from stdin (shared state)
//   DearMathCLI                interactive REPL
//
// In REPL/script mode: assignments ("a = 1+2"), user variables, and commands
// (:help, :vars, :forget, :plot, :range, :quit).

#include "../src/expression.h"
#include "../src/guided.h"
#include "../src/texmath.h"
#include "../src/plotpng.h"
#include "../src/matrix.h"
#include "../src/calculus.h"
#include "../src/poly.h"
#include "../src/numth.h"
#include "../src/limitscan.h"
#include "../src/eigen.h"
#include "../src/series.h"
#include "../src/fcnstudy.h"
#include "../src/improper.h"
#include "../src/ineq.h"
#include "../src/trigeq.h"
#include "../src/limsteps.h"
#include "../src/triineq.h"
#include "../daemon/client.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#include <io.h>
#define DM_ISATTY _isatty
#define DM_FILENO _fileno
#else
#include <unistd.h>
#define DM_ISATTY isatty
#define DM_FILENO fileno
#endif

namespace
{

std::map<std::string, std::complex<double>> g_vars;
std::map<std::string, math::Matrix> g_mats; // vector/matrix layer (matrix.cpp)

// --daemon <port>: DearMathDaemon becomes the single source of truth;
// g_vars/g_mats are a local mirror refreshed from it (daemonPull).
dmd::Client g_daemon;
bool g_daemonMode = false;

std::string scalarToStore(double v)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.17g", v);
    return buf;
}

std::string matrixToStore(const math::Matrix &m)
{
    std::string out = "[";
    for (int r = 0; r < m.rows; ++r)
    {
        out += r ? ",[" : "[";
        for (int c = 0; c < m.cols; ++c)
        {
            if (c)
                out += ",";
            out += scalarToStore(m.at(r, c));
        }
        out += "]";
    }
    return out + "]";
}

// Replace the local mirror with the daemon's current content.
void daemonPull()
{
    g_vars.clear();
    g_mats.clear();
    std::string err;
    for (const std::string &k : g_daemon.keys(err))
    {
        std::string val;
        if (!g_daemon.get(k, val, err))
            continue;
        if (!val.empty() && val[0] == '[')
        {
            math::Matrix m;
            std::string perr;
            if (math::parseArrayLiteral(val, m, perr))
                g_mats[k] = m;
        }
        else
        {
            char *end = nullptr;
            double d = std::strtod(val.c_str(), &end);
            if (end != val.c_str() && *end == 0)
                g_vars[k] = std::complex<double>(d, 0.0);
        }
    }
}

// Push a local assignment to the daemon. Returns daemon error text ("" ok).
std::string daemonPush(const std::string &name)
{
    auto mit = g_mats.find(name);
    if (mit != g_mats.end())
    {
        std::string err;
        g_daemon.set(name, matrixToStore(mit->second), err);
        return err;
    }
    auto vit = g_vars.find(name);
    if (vit != g_vars.end())
    {
        std::string err;
        g_daemon.set(name, scalarToStore(vit->second.real()), err);
        return err;
    }
    return "not in local store";
}

double g_xMin = -10.0, g_xMax = 10.0;
bool g_json = false; // --json: one JSON object per line (for scripts / AI agents)
bool calcMode = false; // --calc <left> <operation> <right>: guided calculator form
guided::CalculationForm calcForm;
std::string calcSource;
std::string calcError;
bool sumMode = false; // --sum <term> <first> <last>: finite guided sum
guided::SumForm sumForm;
std::string sumSource;
std::string sumError;
// Minimal JSON string escaping (input is echoed back verbatim otherwise).
std::string jsonEscape(const std::string &s)
{
    std::string out;
    for (char c : s)
    {
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if ((unsigned char)c < 0x20)
            {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            }
            else
                out += c;
        }
    }
    return out;
}

// Finite doubles print as JSON numbers; NaN/inf become null (JSON has no
// literals for them, and the "value" string still shows "nan"/"inf").
std::string jsonNumber(double v)
{
    if (!std::isfinite(v))
        return "null";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.15g", v);
    return buf;
}

bool parseAnalysisNumber(const char *text, double &value, bool allowInfinity = false)
{
    if (!text || !*text)
        return false;
    char *end = nullptr;
    value = std::strtod(text, &end);
    if (end == text || *end != '\0' || std::isnan(value))
        return false;
    return allowInfinity || std::isfinite(value);
}

bool parseIntToken(const char *text, int &value)
{
    if (!text || !*text)
        return false;
    char *end = nullptr;
    const long long parsed = std::strtoll(text, &end, 10);
    if (end == text || *end != '\0' ||
        parsed < std::numeric_limits<int>::min() || parsed > std::numeric_limits<int>::max())
        return false;
    value = static_cast<int>(parsed);
    return true;
}

void emitJson(const std::string &input, const char *kind, const math::Value &v)
{
    std::printf("{\"ok\":%s,\"input\":\"%s\",\"kind\":\"%s\"",
                v.ok ? "true" : "false", jsonEscape(input).c_str(), kind);
    if (v.ok)
    {
        std::printf(",\"value\":\"%s\",\"real\":%s,\"imag\":%s",
                    math::formatComplex(v.number, v.imag).c_str(),
                    jsonNumber(v.number).c_str(), jsonNumber(v.imag).c_str());
    }
    else
        std::printf(",\"error\":\"%s\"", jsonEscape(v.error).c_str());
    std::printf("}\n");
}

// True when the text contains an array literal ('[' outside of nothing —
// the engine tokenizer never emits '[', so a plain scan is enough).
bool containsArrayLiteral(const std::string &s)
{
    return s.find('[') != std::string::npos;
}

// Human-readable one-line result of the matrix layer.
void printMatResult(const math::MatResult &r)
{
    if (!r.ok)
    {
        std::printf("-> %s\n", r.error.c_str());
        return;
    }
    if (r.isMatrix)
        std::printf("= %s\n", math::formatMatrix(r.matrix).c_str());
    else
        std::printf("= %s\n", math::formatNumber(r.number).c_str());
}

// Machine-readable matrix-layer result (values, assignments and errors).
void emitMatJson(const std::string &input, const char *kind, const math::MatResult &r)
{
    std::printf("{\"ok\":%s,\"input\":\"%s\"", r.ok ? "true" : "false",
                jsonEscape(input).c_str());
    if (!r.ok)
    {
        std::printf(",\"kind\":\"%s\",\"error\":\"%s\"}\n", kind,
                    jsonEscape(r.error).c_str());
        return;
    }
    if (r.isMatrix)
    {
        std::printf(",\"kind\":\"matrix\",\"value\":\"%s\",\"rows\":%d,\"cols\":%d,\"data\":[",
                    math::formatMatrix(r.matrix).c_str(), r.matrix.rows, r.matrix.cols);
        for (int i = 0; i < r.matrix.rows; ++i)
        {
            std::printf("%s[", i ? "," : "");
            for (int j = 0; j < r.matrix.cols; ++j)
                std::printf("%s%s", j ? "," : "", jsonNumber(r.matrix.at(i, j)).c_str());
            std::printf("]");
        }
        std::printf("]}\n");
    }
    else
    {
        std::printf(",\"kind\":\"%s\",\"value\":\"%s\",\"real\":%s,\"imag\":0}\n",
                    kind, math::formatNumber(r.number).c_str(), jsonNumber(r.number).c_str());
    }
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

// Names the engine owns; assigning to them would only shadow confusingly.
bool isReserved(const std::string &s)
{
    return s == "i"; // everything else is assignable; :forget restores
}

void printHelp()
{
    std::printf(
        "Commands:\n"
        "  <name> = <expr>   store a variable, usable in later lines and :plot\n"
        "  v = [1, 2, 3]     vector;  m = [[1,2],[3,4]]  matrix (shared layer)\n"
        "  2*v  m*m  det(m)  dot(a,b)  tr(m)=transpose  trace(m)  norm(v)\n"
        "  cross(a,b)  inv(m)  eye(n)  solve(m, b)\n"
        "  :vars             list variables\n"
        "  :forget <name>    remove one variable ('all' to clear)\n"
        "  :plot <expr>      ASCII-plot y = expr(x) over the current range\n"
        "  :range <a> <b>    set plot x range (default -10 10)\n"
        "  :help             this text\n"
        "  :quit             exit (Ctrl+Z / Ctrl+D also works)\n");
}

// Draw y = expr(x) as ASCII art, one sample per column.
void asciiPlot(const std::string &src)
{
    const int W = 72, H = 21;

    std::string err;
    math::Expression expr;
    std::map<std::string, double> realVars; // plots stay real: complex vars are skipped
    for (const auto &kv : g_vars)
        if (kv.second.imag() == 0.0)
            realVars[kv.first] = kv.second.real();
    if (!expr.compile(src, true, &realVars, err))
    {
        std::printf("-> %s\n", err.c_str());
        return;
    }

    std::vector<double> ys(W, 0.0);
    std::vector<bool> finite(W, false);
    double yMin = 0.0, yMax = 0.0;
    bool firstFinite = true;
    for (int c = 0; c < W; ++c)
    {
        double x = g_xMin + (g_xMax - g_xMin) * c / (W - 1);
        bool ok = false;
        double y = expr.evaluate(x, ok);
        if (ok && std::isfinite(y))
        {
            ys[c] = y;
            finite[c] = true;
            if (firstFinite)
            {
                yMin = yMax = y;
                firstFinite = false;
            }
            else
            {
                yMin = std::min(yMin, y);
                yMax = std::max(yMax, y);
            }
        }
    }

    int shown = 0;
    for (int c = 0; c < W; ++c)
        if (finite[c]) ++shown;
    if (shown < 2)
    {
        std::printf("-> Not enough finite values to plot (try :range)\n");
        return;
    }
    if (yMax - yMin < 1e-12)
        yMax = yMin + 1.0;

    char grid[H][W];
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c)
            grid[r][c] = ' ';

    auto rowOf = [&](double y) { return (int)((yMax - y) / (yMax - yMin) * (H - 1)); };

    // Axes first (they get overplotted by the curve).
    if (yMin <= 0.0 && yMax >= 0.0)
    {
        int r = rowOf(0.0);
        for (int c = 0; c < W; ++c)
            grid[r][c] = '-';
    }
    if (g_xMin <= 0.0 && g_xMax >= 0.0)
    {
        int c = (int)((0.0 - g_xMin) / (g_xMax - g_xMin) * (W - 1));
        for (int r = 0; r < H; ++r)
            if (grid[r][c] == ' ')
                grid[r][c] = '|';
    }

    // Curve.
    for (int c = 0; c < W; ++c)
        if (finite[c])
            grid[rowOf(ys[c])][c] = '*';

    std::printf("  y = %s   x in [%s, %s]   y in [%s, %s]\n",
                src.c_str(),
                math::formatNumber(g_xMin).c_str(), math::formatNumber(g_xMax).c_str(),
                math::formatNumber(yMin).c_str(), math::formatNumber(yMax).c_str());
    for (int r = 0; r < H; ++r)
    {
        std::putchar('|');
        for (int c = 0; c < W; ++c)
            std::putchar(grid[r][c]);
        std::putchar('|');
        if (r == 0)
            std::printf(" y=%s", math::formatNumber(yMax).c_str());
        if (r == H - 1)
            std::printf(" y=%s", math::formatNumber(yMin).c_str());
        std::putchar('\n');
    }
    std::printf("  +%s+\n", std::string(W, '-').c_str());
    std::printf("   x=%s%sx=%s\n", math::formatNumber(g_xMin).c_str(),
                std::string(W - 12, ' ').c_str(), math::formatNumber(g_xMax).c_str());
}

// Returns false to stop the session (":quit"). Handles one input line.
bool handleLine(const std::string &lineRaw, bool &anyError)
{
    std::string line = lineRaw;
    // Trim leading/trailing whitespace.
    size_t b = line.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return true;
    size_t e = line.find_last_not_of(" \t\r\n");
    line = line.substr(b, e - b + 1);

    if (line == ":quit" || line == ":exit" || line == ":q")
        return false;
    if (line == ":help" || line == ":h" || line == "?")
    {
        printHelp();
        return true;
    }
    if (line == ":vars")
    {
        if (g_daemonMode)
            daemonPull();
        if (g_vars.empty() && g_mats.empty())
            std::printf("-> no variables stored\n");
        for (const auto &kv : g_vars)
            std::printf("  %s = %s\n", kv.first.c_str(),
                        math::formatComplex(kv.second.real(), kv.second.imag()).c_str());
        for (const auto &kv : g_mats)
            std::printf("  %s = %s\n", kv.first.c_str(), math::formatMatrix(kv.second).c_str());
        return true;
    }
    if (line.rfind(":forget", 0) == 0)
    {
        std::string name = line.substr(7);
        size_t b2 = name.find_first_not_of(" \t");
        if (b2 == std::string::npos)
        {
            std::printf("-> usage: :forget <name>|all\n");
            return true;
        }
        name = name.substr(b2);
        if (name == "all")
        {
            g_vars.clear();
            g_mats.clear();
            if (g_daemonMode)
                for (const std::string &k : g_daemon.keys(name))
                    g_daemon.request("DEL " + k);
        }
        else
        {
            bool local = g_vars.erase(name) || g_mats.erase(name);
            if (g_daemonMode)
                g_daemon.request("DEL " + name);
            if (!local && !g_daemonMode)
                std::printf("-> no variable named '%s'\n", name.c_str());
        }
        if (g_daemonMode)
            daemonPull();
        return true;
    }
    if (line.rfind(":range", 0) == 0)
    {
        double a = 0, b2 = 0;
        if (std::sscanf(line.c_str() + 6, "%lf %lf", &a, &b2) == 2 && a < b2)
        {
            g_xMin = a;
            g_xMax = b2;
            std::printf("-> x range set to [%s, %s]\n",
                        math::formatNumber(g_xMin).c_str(), math::formatNumber(g_xMax).c_str());
        }
        else
            std::printf("-> usage: :range <min> <max>  (min < max)\n");
        return true;
    }
    if (line.rfind(":plot", 0) == 0)
    {
        size_t b2 = line.find_first_not_of(" \t", 5);
        if (b2 == std::string::npos)
        {
            std::printf("-> usage: :plot <expression in x>\n");
            return true;
        }
        asciiPlot(line.substr(b2));
        return true;
    }
    if (!line.empty() && line[0] == ':')
    {
        if (g_json)
        {
            math::Value bad;
            bad.error = "Unknown command (try :help)";
            emitJson(line, "command", bad);
        }
        else
            std::printf("-> Unknown command (try :help)\n");
        anyError = true;
        return true;
    }

    // Assignment: NAME = expr
    size_t eq = line.find('=');
    if (eq != std::string::npos)
    {
        std::string name = line.substr(0, eq);
        std::string rhs = line.substr(eq + 1);
        size_t nb = name.find_first_not_of(" \t");
        size_t ne = name.find_last_not_of(" \t");
        if (nb != std::string::npos)
            name = name.substr(nb, ne - nb + 1);
        if (isName(name))
        {
            if (isReserved(name))
            {
                if (g_json)
                {
                    math::Value bad;
                    bad.error = "'" + name + "' is reserved and cannot be assigned";
                    emitJson(line, "var", bad);
                }
                else
                    std::printf("-> '%s' is reserved and cannot be assigned\n", name.c_str());
                anyError = true;
                return true;
            }
            math::MatResult mr;
            if (containsArrayLiteral(rhs) || referencesMatrix(rhs, g_mats))
            {
                mr = math::matEval(rhs, g_mats);
                if (!mr.ok)
                {
                    if (g_json) emitMatJson(line, "var", mr);
                    else std::printf("-> %s\n", mr.error.c_str());
                    anyError = true;
                    return true;
                }
                if (mr.isMatrix)
                    g_mats[name] = mr.matrix;
                else
                    g_vars[name] = std::complex<double>(mr.number, 0.0);
                if (g_daemonMode)
                {
                    std::string derr = daemonPush(name);
                    if (!derr.empty())
                        std::printf("-> daemon: %s\n", derr.c_str());
                }
                if (g_json)
                    emitMatJson(line, "var", mr);
                else if (mr.isMatrix)
                    std::printf("%s = %s\n", name.c_str(), math::formatMatrix(mr.matrix).c_str());
                else
                    std::printf("%s = %s\n", name.c_str(), math::formatNumber(mr.number).c_str());
                return true;
            }
            math::Value v = math::evaluateExpression(rhs, g_vars);
            if (!v.ok)
            {
                if (g_json) emitJson(line, "var", v);
                else std::printf("-> %s\n", v.error.c_str());
                anyError = true;
                return true;
            }
            g_vars[name] = std::complex<double>(v.number, v.imag);
            if (g_daemonMode)
            {
                std::string derr = daemonPush(name);
                if (!derr.empty())
                    std::printf("-> daemon: %s\n", derr.c_str());
            }
            if (g_json)
                emitJson(line, "var", v);
            else
                std::printf("%s = %s\n", name.c_str(),
                            math::formatComplex(v.number, v.imag).c_str());
            return true;
        }
        // Left side not a plain name: fall through (e.g. "2 = 3" errors below).
    }

    if (g_daemonMode)
        daemonPull(); // see other clients' latest changes

    // Matrix layer: array literals or references to stored vectors/matrices
    // bypass the scalar engine entirely.
    if (containsArrayLiteral(line) || referencesMatrix(line, g_mats))
    {
        math::MatResult r = math::matEval(line, g_mats);
        if (g_json) emitMatJson(line, "value", r);
        else printMatResult(r);
        if (!r.ok)
            anyError = true;
        return true;
    }

    math::Value v = math::evaluateExpression(line, g_vars);
    if (!v.ok)
    {
        if (g_json) emitJson(line, "value", v);
        else std::printf("-> %s\n", v.error.c_str());
        anyError = true;
    }
    else if (g_json)
        emitJson(line, "value", v);
    else
        std::printf("= %s\n", math::formatComplex(v.number, v.imag).c_str());
    return true;
}

void replLoop()
{
    bool interactive = DM_ISATTY(DM_FILENO(stdin)) != 0;
    bool anyError = false;
    std::string line;
    while (true)
    {
        if (interactive)
        {
            std::printf(">>> ");
            std::fflush(stdout);
        }
        if (!std::getline(std::cin, line))
        {
            if (interactive)
                std::putchar('\n');
            break;
        }
        if (!handleLine(line, anyError))
            break;
    }
}

} // namespace

int main(int argc, char **argv)
{
    // Strip flags first: --json selects machine-readable output (one JSON
    // object per line) for scripts and AI agents; --daemon <port> makes a
    // running DearMathDaemon the variable store for this session.
    std::vector<char *> args;
    int daemonPort = 0;
    std::string plotPath;
    std::string execLine;   // --exec: inject a console line into the GUI
    bool doState = false;     // --state: dump the daemon variable store
    bool doLogget = false;  // --logget: read back the GUI console log tail
    int loggetN = 20;
    bool waitAfterExec = false;
    std::string texPath;
    bool texFromExpr = false; // --texexpr: input is a DearMath expression, not raw LaTeX
    bool latexOnly = false;   // --latex: print the LaTeX form and exit
    bool stepsMode = false;   // --steps: print the evaluation trace
    bool solveStepsMode = false; // --solvesteps: exact polynomial algebra
    bool factorMode = false;       // --factor: polynomial factorization
    bool bdfMode = false;          // --bdf x0 y0 x1: stiff BDF solver
    const char *serKind = nullptr;   // --series/--cross/--proj/--angle/--dep
    std::vector<std::string> serArg;
    const char *eigKind = nullptr;
    std::string eigArg;
    bool limitMode = false;        // --limit <a|inf> <expr>: numeric limit
    bool taylorMode = false;       // --taylor <x0> <n> <expr>: Peano Taylor
    bool teMode = false;             // --taylorerr <x0> <n> <x> <expr>: Lagrange bound
    double teX0 = 0.0; int teN = 0; double teX = 0.0;
    bool powMode = false;            // --powseries <x0> <expr>: radius of convergence
    double powX0 = 0.0;
    bool tsMode = false;             // --taylorseries <x0> <expr>: Taylor as power series
    double tsX0 = 0.0;
    double limA = 0.0;
    bool limInf = false;
    double tayX0 = 0.0;
    int tayN = 3;
    bool pointsMode = false;       // --points: sample f(x) over --range
    bool ntMode = false;           // --nt <op> ints: number theory / combinatorics
    std::string ntOp;
    std::vector<long long> ntArgs;
    int pointSamples = 200;
    double bdfArg[3] = {0, 0, 0};
    bool diffStepsMode = false; // --diffsteps: differentiation rule by rule
    int analysisKind = -1;      // --solve a b / --int a b / --deriv x0 / --ode x0 y0 x1
    double analysisArg[3] = {0.0, 0.0, 0.0};
    std::string analysisError;
    std::string optionError;
    std::string optionErrorKind;
    auto recordOptionError = [&](const char *kind, const std::string &message) {
        if (optionError.empty())
        {
            optionErrorKind = kind;
            optionError = message;
        }
    };
    float texSize = 28.0f;
    plot::Range plotRange;
    bool haveRange = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--json") == 0)
        {
            g_json = true;
            continue;
        }
        if (std::strcmp(argv[i], "--calc") == 0)
        {
            calcMode = true;
            if (i + 3 >= argc)
            {
                calcError = "--calc needs left, operation and right";
                continue;
            }
            calcForm.left = argv[++i];
            const std::string op = argv[++i];
            if (op == "+" || op == "add")
                calcForm.operation = guided::Operation::Add;
            else if (op == "-" || op == "sub" || op == "subtract")
                calcForm.operation = guided::Operation::Subtract;
            else if (op == "*" || op == "mul" || op == "multiply")
                calcForm.operation = guided::Operation::Multiply;
            else if (op == "/" || op == "div" || op == "divide")
                calcForm.operation = guided::Operation::Divide;
            else
                calcError = "Unknown operation: " + op;
            calcForm.right = argv[++i];
            calcSource = calcForm.left + " " + op + " " + calcForm.right;
            continue;
        }
        if (std::strcmp(argv[i], "--sum") == 0)
        {
            sumMode = true;
            if (i + 3 >= argc)
            {
                sumError = "--sum needs a term, first index and last index";
                continue;
            }
            sumSource = std::string("--sum ") + argv[i + 1] + " " + argv[i + 2] + " " + argv[i + 3];
            sumForm.term = argv[++i];
            auto parseBound = [](const char *text, long long &value) {
                char *end = nullptr;
                value = std::strtoll(text, &end, 10);
                return end != text && *end == '\0';
            };
            if (!parseBound(argv[++i], sumForm.first) ||
                !parseBound(argv[++i], sumForm.last))
                sumError = "Sum bounds must be integers";
            continue;
        }
        if (std::strcmp(argv[i], "--daemon") == 0 && i + 1 < argc)
        {
            int requestedPort = 0;
            if (!parseIntToken(argv[++i], requestedPort))
                recordOptionError("daemon", "Daemon port must be an integer");
            else
                daemonPort = requestedPort;
            continue;
        }
        if (std::strcmp(argv[i], "--tex") == 0 && i + 1 < argc)
        {
            texPath = argv[++i];
            continue;
        }
        if (std::strcmp(argv[i], "--texexpr") == 0 && i + 1 < argc)
        {
            texPath = argv[++i];
            texFromExpr = true;
            continue;
        }
        if (std::strcmp(argv[i], "--latex") == 0)
        {
            latexOnly = true;
            continue;
        }
        if (std::strcmp(argv[i], "--steps") == 0)
        {
            stepsMode = true;
            continue;
        }
        if (std::strcmp(argv[i], "--diffsteps") == 0)
        {
            diffStepsMode = true;
            continue;
        }
        if (std::strcmp(argv[i], "--solvesteps") == 0)
        {
            solveStepsMode = true;
            continue;
        }
        if (std::strcmp(argv[i], "--factor") == 0)
        {
            factorMode = true;
            continue;
        }
        if (std::strcmp(argv[i], "--nt") == 0 && i + 1 < argc)
        {
            // Number theory / combinatorics: --nt <op> <integers...>
            ntMode = true;
            ntOp = argv[++i];
            while (i + 1 < argc)
            {
                char *end = nullptr;
                const long long v = std::strtoll(argv[i + 1], &end, 10);
                if (end == argv[i + 1] || *end != '\0')
                    break;
                ntArgs.push_back(v);
                ++i;
            }
            continue;
        }
        if (std::strcmp(argv[i], "--points") == 0)
        {
            pointsMode = true;
            continue;
        }
        if (std::strcmp(argv[i], "--samples") == 0 && i + 1 < argc)
        {
            int requestedSamples = 0;
            if (!parseIntToken(argv[++i], requestedSamples))
                recordOptionError("samples", "Sample count must be an integer");
            else
                pointSamples = std::max(4, requestedSamples);
            continue;
        }
        if (std::strcmp(argv[i], "--improper") == 0 && i + 3 < argc)
        {
            serKind = "improper";
            serArg.push_back(argv[++i]);
            serArg.push_back(argv[++i]);
            serArg.push_back(argv[++i]);
            continue;
        }
        if ((std::strcmp(argv[i], "--series") == 0 ||
             std::strcmp(argv[i], "--cross") == 0 ||
             std::strcmp(argv[i], "--proj") == 0 ||
             std::strcmp(argv[i], "--angle") == 0 ||
             std::strcmp(argv[i], "--dep") == 0 ||
             std::strcmp(argv[i], "--study") == 0 ||
             std::strcmp(argv[i], "--ineq") == 0 ||
             std::strcmp(argv[i], "--trigeq") == 0 ||
             std::strcmp(argv[i], "--limsteps") == 0 ||
             std::strcmp(argv[i], "--triineq") == 0) && i + 1 < argc)
        {
            serKind = argv[i] + 2;
            serArg.push_back(argv[++i]);
            if (std::strcmp(serKind, "limsteps") == 0)
            {
                double point = 0.0;
                if (!parseAnalysisNumber(serArg[0].c_str(), point, true))
                    recordOptionError("limsteps", "Limit point must be a number, inf or -inf");
            }
            if (std::strcmp(serKind, "cross") == 0 ||
                std::strcmp(serKind, "proj") == 0 ||
                std::strcmp(serKind, "angle") == 0 ||
                std::strcmp(serKind, "limsteps") == 0)
            {
                if (i + 1 >= argc)
                {
                    std::fprintf(stderr, "%s needs two vectors\n", argv[i]);
                    return 2;
                }
                serArg.push_back(argv[++i]);
            }
            continue;
        }
        if ((std::strcmp(argv[i], "--eig") == 0 ||
             std::strcmp(argv[i], "--gs") == 0 ||
             std::strcmp(argv[i], "--rc") == 0) && i + 1 < argc)
        {
            eigKind = argv[i] + 2; // "eig" / "gs" / "rc"
            eigArg = argv[++i];
            continue;
        }
        if (std::strcmp(argv[i], "--limit") == 0 && i + 1 < argc)
        {
            limitMode = true;
            const std::string tok = argv[++i];
            if (tok == "inf" || tok == "+inf")
            {
                limInf = true;
                limA = 1.0;
            }
            else if (tok == "-inf")
            {
                limInf = true;
                limA = -1.0;
            }
            else
            {
                if (!parseAnalysisNumber(tok.c_str(), limA))
                    recordOptionError("limit", "Limit point must be a finite number");
            }
            continue;
        }
        if (std::strcmp(argv[i], "--taylor") == 0 && i + 2 < argc)
        {
            taylorMode = true;
            const char *x0 = argv[++i];
            const char *order = argv[++i];
            const bool x0Ok = parseAnalysisNumber(x0, tayX0);
            const bool orderOk = parseIntToken(order, tayN);
            if (!x0Ok)
                recordOptionError("taylor", "Taylor point must be a finite number");
            if (!orderOk)
                recordOptionError("taylor", "Taylor order must be an integer");
            continue;
        }
        if (std::strcmp(argv[i], "--taylorerr") == 0 && i + 3 < argc)
        {
            teMode = true;
            const char *x0 = argv[++i];
            const char *order = argv[++i];
            const char *x = argv[++i];
            const bool x0Ok = parseAnalysisNumber(x0, teX0);
            const bool orderOk = parseIntToken(order, teN);
            const bool xOk = parseAnalysisNumber(x, teX);
            if (!x0Ok)
                recordOptionError("taylorerr", "Taylor-error point must be a finite number");
            if (!orderOk)
                recordOptionError("taylorerr", "Taylor-error order must be an integer");
            if (!xOk)
                recordOptionError("taylorerr", "Taylor-error evaluation point must be a finite number");
            continue;
        }
        if (std::strcmp(argv[i], "--powseries") == 0 && i + 1 < argc)
        {
            powMode = true;
            const char *x0 = argv[++i];
            if (!parseAnalysisNumber(x0, powX0))
                recordOptionError("powseries", "Power-series point must be a finite number");
            continue;
        }
        if (std::strcmp(argv[i], "--taylorseries") == 0 && i + 1 < argc)
        {
            tsMode = true;
            const char *x0 = argv[++i];
            if (!parseAnalysisNumber(x0, tsX0))
                recordOptionError("taylorseries", "Taylor-series point must be a finite number");
            continue;
        }
        if (std::strcmp(argv[i], "--bdf") == 0 && i + 3 < argc)
        {
            // Stiff IVP: --bdf x0 y0 x1 "<f(x,y)>"
            bdfMode = true;
            const char *x0 = argv[++i];
            const char *y0 = argv[++i];
            const char *x1 = argv[++i];
            const bool x0Ok = parseAnalysisNumber(x0, bdfArg[0]);
            const bool y0Ok = parseAnalysisNumber(y0, bdfArg[1]);
            const bool x1Ok = parseAnalysisNumber(x1, bdfArg[2]);
            if (!x0Ok || !y0Ok || !x1Ok)
                recordOptionError("bdf", "BDF points must be finite numbers");
            continue;
        }
        if (std::strcmp(argv[i], "--solve") == 0 && i + 2 < argc)
        {
            analysisKind = 0;
            const char *lower = argv[++i];
            const char *upper = argv[++i];
            const bool lowerOk = parseAnalysisNumber(lower, analysisArg[0]);
            const bool upperOk = parseAnalysisNumber(upper, analysisArg[1]);
            if (!lowerOk || !upperOk)
                analysisError = "Solve bounds must be finite numbers";
            continue;
        }
        if (std::strcmp(argv[i], "--int") == 0 && i + 2 < argc)
        {
            analysisKind = 1;
            const char *lower = argv[++i];
            const char *upper = argv[++i];
            const bool lowerOk = parseAnalysisNumber(lower, analysisArg[0]);
            const bool upperOk = parseAnalysisNumber(upper, analysisArg[1]);
            if (!lowerOk || !upperOk)
                analysisError = "Integral bounds must be finite numbers; use --improper for infinite bounds";
            continue;
        }
        if (std::strcmp(argv[i], "--deriv") == 0 && i + 1 < argc)
        {
            analysisKind = 2;
            const char *point = argv[++i];
            if (!parseAnalysisNumber(point, analysisArg[0]))
                analysisError = "Derivative point must be a finite number";
            continue;
        }
        if (std::strcmp(argv[i], "--ode") == 0 && i + 3 < argc)
        {
            // Adaptive RK45 IVP: --ode x0 y0 x1 "<f(x,y)>"
            analysisKind = 3;
            const char *x0 = argv[++i];
            const char *y0 = argv[++i];
            const char *x1 = argv[++i];
            const bool x0Ok = parseAnalysisNumber(x0, analysisArg[0]);
            const bool y0Ok = parseAnalysisNumber(y0, analysisArg[1]);
            const bool x1Ok = parseAnalysisNumber(x1, analysisArg[2]);
            if (!x0Ok || !y0Ok || !x1Ok)
                analysisError = "ODE points must be finite numbers";
            continue;
        }
        if (std::strcmp(argv[i], "--texsize") == 0 && i + 1 < argc)
        {
            double requestedSize = 0.0;
            if (!parseAnalysisNumber(argv[++i], requestedSize))
                recordOptionError("texsize", "LaTeX font size must be a finite number");
            else
                texSize = static_cast<float>(requestedSize);
            continue;
        }
        if (std::strcmp(argv[i], "--exec") == 0 && i + 1 < argc)
        {
            execLine = argv[++i];
            continue;
        }
        if (std::strcmp(argv[i], "--state") == 0)
        {
            doState = true;
            continue;
        }
        if (std::strcmp(argv[i], "--logget") == 0)
        {
            doLogget = true;
            if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0])))
            {
                const char *count = argv[++i];
                if (!parseIntToken(count, loggetN))
                    recordOptionError("logget", "Log tail count must be an integer");
            }
            continue;
        }
        if (std::strcmp(argv[i], "--plot") == 0 && i + 1 < argc)
        {
            plotPath = argv[++i];
            continue;
        }
        if (std::strcmp(argv[i], "--range") == 0 && i + 2 < argc)
        {
            const char *a = argv[++i];
            const char *b = argv[++i];
            const bool aOk = parseAnalysisNumber(a, plotRange.xmin);
            const bool bOk = parseAnalysisNumber(b, plotRange.xmax);
            if (!aOk || !bOk)
                recordOptionError("range", "Range bounds must be finite numbers");
            haveRange = true;
            continue;
        }
        args.push_back(argv[i]);
    }
    const char *a0 = args.empty() ? nullptr : args[0];

    if (!optionError.empty())
    {
        std::string source = a0 ? a0 : "";
        for (size_t i = 1; i < args.size(); ++i)
        {
            source += " ";
            source += args[i];
        }
        const char *kind = optionErrorKind.empty() ? "value" : optionErrorKind.c_str();
        if (g_json)
            std::printf("{\"ok\":false,\"input\":\"%s\",\"kind\":\"%s\",\"error\":\"%s\"}\n",
                        jsonEscape(source).c_str(), kind, jsonEscape(optionError).c_str());
        else
            std::fprintf(stderr, "%s\n", optionError.c_str());
        return 1;
    }

    if (daemonPort > 0)
    {
        std::string derr;
        if (!g_daemon.connect("127.0.0.1", daemonPort, derr))
        {
            std::fprintf(stderr, "daemon: %s\n", derr.c_str());
            return 1;
        }
        g_daemonMode = true;
        daemonPull();
    }

    // Agent console injection (requires --daemon): --exec queues one line
    // into a connected DearMath GUI console; --logget reads that console's
    // recent log lines back. --exec --logget waits for the GUI to run it.
    if (!execLine.empty() || doLogget || doState)
    {
        if (!g_daemonMode)
        {
            std::fprintf(stderr, "--exec/--logget/--state require --daemon <port>\n");
            return 2;
        }
        if (!execLine.empty())
        {
            auto r = g_daemon.request("EXEC " + execLine);
            if (!r.ok)
            {
                std::fprintf(stderr, "exec: %s\n", r.error.c_str());
                return 1;
            }
            if (g_json)
                std::printf("{\"ok\":true,\"kind\":\"exec\",\"queued\":\"%s\"}\n", execLine.c_str());
            else
                std::printf("-> queued for the GUI console: %s\n", execLine.c_str());
        }
        if (doLogget)
        {
            if (!execLine.empty())
                std::this_thread::sleep_for(std::chrono::milliseconds(4200));
            auto r = g_daemon.request("LOGGET " + std::to_string(loggetN));
            if (!r.ok)
            {
                std::fprintf(stderr, "logget: %s\n", r.error.c_str());
                return 1;
            }
            for (const auto &l : r.lines)
                std::printf("%s\n", l.c_str());
        }
        if (doState)
        {
            std::string derr;
            const auto ks = g_daemon.keys(derr);
            if (!derr.empty())
            {
                std::fprintf(stderr, "state: %s\n", derr.c_str());
                return 1;
            }
            if (g_json)
                std::printf("{\"ok\":true,\"kind\":\"state\",\"vars\":{");
            for (size_t ki = 0; ki < ks.size(); ++ki)
            {
                std::string v, terr;
                if (!g_daemon.get(ks[ki], v, terr))
                    continue;
                if (g_json)
                    std::printf("%s\"%s\":\"%s\"", ki ? "," : "",
                                jsonEscape(ks[ki]).c_str(), jsonEscape(v).c_str());
                else
                    std::printf("%s = %s\n", ks[ki].c_str(), v.c_str());
            }
            if (g_json)
                std::printf("}}\n");
        }
        return 0;
    }

        if (ntMode)
        {
            // Number theory / combinatorics with hand-method traces.
            numth::Trace t;
            const std::string &op = ntOp;
            const size_t n = ntArgs.size();
            if (op == "gcd" && n == 2) t = numth::gcdSteps(ntArgs[0], ntArgs[1]);
            else if (op == "lcm" && n == 2) t = numth::lcmSteps(ntArgs[0], ntArgs[1]);
            else if (op == "bezout" && n == 2) t = numth::bezoutSteps(ntArgs[0], ntArgs[1]);
            else if (op == "modinv" && n == 2) t = numth::modInvSteps(ntArgs[0], ntArgs[1]);
            else if (op == "cong" && n == 3) t = numth::congSteps(ntArgs[0], ntArgs[1], ntArgs[2]);
            else if (op == "prime" && n == 1) t = numth::factorSteps(ntArgs[0]);
            else if (op == "fact" && n == 1) t = numth::factSteps(ntArgs[0]);
            else if (op == "choose" && n == 2) t = numth::chooseSteps(ntArgs[0], ntArgs[1]);
            else if (op == "perm" && n == 1) t = numth::permSteps(ntArgs[0]);
            else if (op == "distr" && n == 2) t = numth::arrangementsSteps(ntArgs[0], ntArgs[1]);
            else if (op == "crep" && n == 2) t = numth::chooseRepSteps(ntArgs[0], ntArgs[1]);
            else if (op == "pascal" && n == 1) t = numth::pascalSteps(ntArgs[0]);
            else if (op == "binom" && n == 1) t = numth::binomialSteps(ntArgs[0]);
            else if (op == "crt" && n >= 4 && n % 2 == 0)
            {
                std::vector<std::pair<long long, long long>> cs;
                for (size_t k = 0; k + 1 < n; k += 2)
                    cs.push_back({ntArgs[k], ntArgs[k + 1]});
                t = numth::crtSteps(cs);
            }
            else
            {
                const std::string msg =
                    "unknown --nt op or wrong arg count: " + op;
                if (g_json)
                    std::printf("{\"ok\":false,\"kind\":\"nt\",\"error\":\"%s\"}\n",
                                jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 2;
            }
            if (!t.ok)
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"kind\":\"nt\",\"op\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(op).c_str(), jsonEscape(t.error).c_str());
                else
                    std::fprintf(stderr, "%s\n", t.error.c_str());
                return 1;
            }
            if (g_json)
            {
                std::printf("{\"ok\":true,\"kind\":\"nt\",\"op\":\"%s\",\"steps\":[",
                            jsonEscape(op).c_str());
                for (size_t k = 0; k < t.steps.size(); ++k)
                    std::printf("%s{\"text\":\"%s\",\"latex\":\"%s\"}", k ? "," : "",
                                jsonEscape(t.steps[k].text).c_str(),
                                jsonEscape(t.steps[k].latex).c_str());
                std::printf("],\"result\":\"%s\"}\n", jsonEscape(t.result).c_str());
            }
            else
            {
                for (const auto &st : t.steps)
                    std::printf("%s\n", st.text.c_str());
                std::printf("%s\n", t.result.c_str());
            }
            return 0;
        }


    if (serKind)
    {
        limits::Trace st2;
        if (std::strcmp(serKind, "series") == 0)
            st2 = series::seriesSteps(serArg[0]);
        else if (std::strcmp(serKind, "study") == 0)
            st2 = fcn::studySteps(serArg[0]);
        else if (std::strcmp(serKind, "ineq") == 0)
            st2 = ineq::ineqSteps(serArg[0]);
        else if (std::strcmp(serKind, "trigeq") == 0)
            st2 = tri::trigSteps(serArg[0]);
        else if (std::strcmp(serKind, "triineq") == 0)
            st2 = tri::triIneqSteps(serArg[0]);
        else if (std::strcmp(serKind, "limsteps") == 0)
        {
            double point = 0.0;
            if (!parseAnalysisNumber(serArg[0].c_str(), point, true))
            {
                const std::string error = "Limit point must be a number, inf or -inf";
                if (g_json)
                    std::printf("{\"ok\":false,\"kind\":\"limsteps\",\"error\":\"%s\"}\n",
                                jsonEscape(error).c_str());
                else
                    std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            st2 = lim::limitSteps(serArg[1], point);
        }
        else if (std::strcmp(serKind, "improper") == 0)
        {
            double lower = 0.0;
            double upper = 0.0;
            if (!parseAnalysisNumber(serArg[0].c_str(), lower, true) ||
                !parseAnalysisNumber(serArg[1].c_str(), upper, true))
            {
                const std::string error = "Improper integral bounds must be numbers, inf or -inf";
                if (g_json)
                    std::printf("{\"ok\":false,\"kind\":\"improper\",\"error\":\"%s\"}\n",
                                jsonEscape(error).c_str());
                else
                    std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            st2 = imp::improperSteps(serArg[2], lower, upper);
        }
        else
        {
            math::Matrix sa, sb;
            std::string serr;
            if (!math::parseArrayLiteral(serArg[0], sa, serr))
            {
                std::fprintf(stderr, "parse: %s\n", serr.c_str());
                return 1;
            }
            if (std::strcmp(serKind, "dep") == 0)
                st2 = eigen::depSteps(sa);
            else
            {
                if (!math::parseArrayLiteral(serArg[1], sb, serr))
                {
                    std::fprintf(stderr, "parse: %s\n", serr.c_str());
                    return 1;
                }
                st2 = std::strcmp(serKind, "cross") == 0
                    ? eigen::crossSteps(sa, sb)
                    : (std::strcmp(serKind, "proj") == 0
                          ? eigen::projSteps(sa, sb)
                          : eigen::angleSteps(sa, sb));
            }
        }
        if (!st2.ok)
        {
            if (g_json)
                std::printf("{\"ok\":false,\"kind\":\"%s\",\"error\":\"%s\"}\n",
                            serKind, jsonEscape(st2.error).c_str());
            else
                std::fprintf(stderr, "%s\n", st2.error.c_str());
            return 1;
        }
        if (g_json)
        {
            std::printf("{\"ok\":true,\"kind\":\"%s\",\"result\":\"%s\",\"resultTex\":\"%s\",\"steps\":[",
                        serKind, jsonEscape(st2.result).c_str(),
                        jsonEscape(st2.resultTex).c_str());
            for (size_t s = 0; s < st2.steps.size(); ++s)
                std::printf("%s{\"text\":\"%s\",\"latex\":\"%s\"}",
                            s ? "," : "", jsonEscape(st2.steps[s].text).c_str(),
                            jsonEscape(st2.steps[s].latex).c_str());
            std::printf("]}\n");
        }
        else
        {
            for (const auto &stx : st2.steps)
                std::printf("%s\n", stx.text.c_str());
            std::printf("%s\n", st2.result.c_str());
        }
        return 0;
    }
    if (eigKind)
    {
            math::Matrix em;
            std::string merr;
            if (!math::parseArrayLiteral(eigArg, em, merr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(eigArg).c_str(), jsonEscape(merr).c_str());
                else
                    std::fprintf(stderr, "%s\n", merr.c_str());
                return 1;
            }
            eigen::Trace et = std::strcmp(eigKind, "eig") == 0
                ? eigen::eigenSteps(em)
                : (std::strcmp(eigKind, "gs") == 0
                       ? eigen::gramSchmidtSteps(em)
                       : eigen::roucheCapelliSteps(em));
            if (!et.ok)
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(eigArg).c_str(), jsonEscape(et.error).c_str());
                else
                    std::fprintf(stderr, "%s\n", et.error.c_str());
                return 1;
            }
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"%s\",",
                            jsonEscape(eigArg).c_str(), eigKind);
                std::printf("\"result\":\"%s\",\"resultTex\":\"%s\",\"steps\":[",
                            jsonEscape(et.result).c_str(),
                            jsonEscape(et.resultTex).c_str());
                for (size_t s = 0; s < et.steps.size(); ++s)
                    std::printf("%s{\"text\":\"%s\",\"latex\":\"%s\"}",
                                s ? "," : "", jsonEscape(et.steps[s].text).c_str(),
                                jsonEscape(et.steps[s].latex).c_str());
                std::printf("]}\n");
            }
            else
            {
                for (const auto &st : et.steps)
                    std::printf("%s\n", st.text.c_str());
                std::printf("%s\n", et.result.c_str());
            }
            return 0;
        }
    if (sumMode)
    {
        const std::string source = sumSource.empty() ? "--sum" : sumSource;
        auto failSum = [&](const std::string &message) {
            math::Value bad;
            bad.error = message;
            if (g_json)
                emitJson(source, "sum", bad);
            else
                std::fprintf(stderr, "%s\n", message.c_str());
            return 1;
        };
        if (!sumError.empty())
            return failSum(sumError);
        guided::Result built = guided::makeSum(sumForm);
        if (!built.ok)
            return failSum(built.error);

        std::map<std::string, double> sumVars;
        for (const auto &kv : g_vars)
            if (kv.second.imag() == 0.0)
                sumVars[kv.first] = kv.second.real();
        math::Expression expression;
        std::string compileError;
        if (!expression.compile(built.expression, true, &sumVars, compileError))
            return failSum(compileError);

        bool evaluationOk = true;
        calc::SumResult summed = calc::summation(
            [&](double x) {
                bool ok = false;
                const double value = expression.evaluate(x, ok);
                if (!ok)
                    evaluationOk = false;
                return value;
            },
            sumForm.first, sumForm.last);
        if (!evaluationOk)
            return failSum("The sum term could not be evaluated at every index");
        if (!summed.ok)
            return failSum(summed.error);

        math::Value value;
        value.ok = true;
        value.number = summed.value;
        value.imag = 0.0;
        if (g_json)
            emitJson(source, "sum", value);
        else
            std::printf("%s\n", math::formatNumber(summed.value).c_str());
        return 0;
    }
    if (calcMode)
    {
        const std::string source = calcSource.empty() ? "--calc" : calcSource;
        auto failCalc = [&](const std::string &message) {
            math::Value bad;
            bad.error = message;
            if (g_json)
                emitJson(source, "value", bad);
            else
                std::fprintf(stderr, "%s\n", message.c_str());
            return 1;
        };
        if (!calcError.empty())
            return failCalc(calcError);
        guided::Result built = guided::makeCalculation(calcForm);
        if (!built.ok)
            return failCalc(built.error);
        math::Value v = math::evaluateExpression(built.expression, g_vars);
        if (g_json)
            emitJson(built.expression, "value", v);
        else if (!v.ok)
            std::fprintf(stderr, "%s\n", v.error.c_str());
        else
            std::printf("%s\n", math::formatComplex(v.number, v.imag).c_str());
        return v.ok ? 0 : 1;
    }
    if (a0 && std::strcmp(a0, "--schema") == 0)
    {
        // Machine-readable capability manifest for agents: what this build
        // accepts, and the shape of --json results. Hand-maintained; keep in
        // sync with the engine when functions or commands change.
        std::printf(R"JSON({
  "name": "DearMathCLI",
  "version": 1,
  "invocation": ["DearMathCLI [--json] [--daemon <port>] <expr...>", "DearMathCLI - (stdin, one line per eval)", "DearMathCLI --calc <left> <add|sub|mul|div> <right> (guided calculator; kind value)", "DearMathCLI --sum <term> <first> <last> (finite guided sum; kind sum)", "DearMathCLI --plot <file.png> [expr in x] --range <min> <max> (render PNG, no display)", "DearMathCLI --tex <file.png> [latex] --texsize <px> (typeset LaTeX, no display)", "DearMathCLI --texexpr <file.png> [expr] (AST -> LaTeX -> PNG)", "DearMathCLI --latex [expr] (print LaTeX form of expression)", "DearMathCLI --steps <expr> (evaluation trace: rule + LaTeX per rewrite)", "DearMathCLI --diffsteps <expr> (differentiation rule by rule)", "DearMathCLI --solvesteps <expr> (exact polynomial roots: rational test, Ruffini, quadratic, Cardano; kind solvesteps)", "DearMathCLI --factor <expr> (polynomial factorization over Q; kind factor)", "DearMathCLI --bdf x0 y0 x1 <f(x,y)> (stiff BDF1/2 solver; kind bdf)", "DearMathCLI --points [--samples n] [--range a b] <f(x)> (polyline samples; kind points)", "DearMathCLI --nt <op> <integers> (number theory/combinatorics; kind nt)", "DearMathCLI --limit <a|inf> <expr> (numeric two-sided limit; kind limit)", "DearMathCLI --eig <A> | --gs <rows=vectors> | --rc <A|b> (eigen / Gram-Schmidt / Rouche-Capelli; kind eig/gs/rc)", "DearMathCLI --series <f(n)> (ratio/root/Leibniz/p tests; kind series)", "DearMathCLI --cross <u> <v> | --proj <u> <v> | --angle <u> <v> | --dep <rows> (kind cross/proj/angle/dep)", "DearMathCLI --taylor <x0> <n> <expr> (Peano Taylor polynomial; kind taylor)", "DearMathCLI --taylorerr <x0> <n> <x> <expr> (Lagrange remainder bound + actual error; kind taylorerr)", "DearMathCLI --powseries <x0> <expr-of-n> (power series sum c_n (x-x0)^n radius + endpoints; kind powseries)", "DearMathCLI --taylorseries <x0> <expr> (Taylor series of f as power series: chain, radius, endpoints; kind taylorseries)", "DearMathCLI --study <expr> (full function study: domain, asymptotes, extrema, convexity; kind study)", "DearMathCLI --improper <a> <b> <expr> (improper integral: interval split, cutoff trend, p-test; kind improper)", "DearMathCLI --ineq \"<lhs> >= <rhs>\" (inequality by sign table: zeros, poles, domain, test points; kind ineq)", "DearMathCLI --trigeq \"<lhs> = <rhs>\" (trig equation: period, zeros in one period, k-families; kind trigeq)", "DearMathCLI --limsteps <a> <expr> (limit by hand method: substitution, factor-cancel, dominant power; kind limsteps)", "DearMathCLI --triineq \"<lhs> > <rhs>\" (trig inequality: period, sign table on one period, k-shifted intervals; kind triineq)", "DearMathCLI --solve <a> <b> <expr> (root in [a,b])", "DearMathCLI --int <a> <b> <expr> (definite integral)", "DearMathCLI --deriv <x0> <expr> (numeric derivative at x0)", "DearMathCLI --ode <x0> <y0> <x1> <expr> (adaptive RK45 IVP, y in expr)", "DearMathCLI --daemon <port> --exec <console line> (inject into GUI)", "DearMathCLI --daemon <port> --logget [n] (read GUI log tail)", "DearMathCLI --schema (this manifest)"],
  "result_schema": {
    "ok": true,
    "input": "<source>",
    "kind": "value | var | matrix | file | sum",
    "value": "<formatted text>",
    "real": "number or null (NaN/inf)",
    "imag": "number or null",
    "rows": "matrix only",
    "cols": "matrix only",
    "data": "matrix only: rows of numbers"
  },
  "error_schema": {"ok": false, "input": "<source>", "error": "<message>"},
  "syntax": {
    "operators": ["+", "-", "*", "/", "^", "()", "uniform scalar/matrix mixing with *"],
    "literals": ["numbers", "[1,2,3] vector", "[[1,2],[3,4]] matrix", "i = imaginary unit", "pi, e"],
    "assignment": ["name = expr", ":forget name | all"]
  },
  "functions_scalar": ["sin cos tan cot sec csc asin acos atan atan2 sinh cosh tanh asinh acosh atanh", "exp ln log log10 log2 log1p sqrt cbrt abs floor ceil round sign min max pow", "re im conj arg (complex)"],
  "functions_matrix": ["det trace tr norm dot cross inv eye solve element(r,c,m)", "statistics over all elements: sum mean avg std stdev var median min max len"],
  "analysis_commands": {
    "note": "one-shot CLI does not run : commands; use the daemon store or mirror these with direct formulas",
    "gui_console_only": [":solve <f> <a> <b>", ":int <f> <a> <b>", ":sum <f> <first> <last>", ":diff <f> <x0> | :diff <f> (symbolic)", ":ode <f> <x0> <y0> <x1> <h>", ":ode2 <f> <x0> <y0> <v0> <x1> <h>", ":sys <f1> ; <f2> <x0> <x1> <h> <y01> <y02>", ":roots", ":range", ":tex <expr> (GUI: typeset into Formula window)", ":steps <expr> (evaluation trace)", ":diffsteps <expr> (differentiation trace)", ":vars", ":forget <name> (restore constants too)"]
  },
  "daemon_protocol": {
    "transport": "TCP line protocol, 127.0.0.1, one command per line, LF",
    "commands": ["PING", "SET <name> <value>", "GET <name>", "DEL <name>", "KEYS", "LOG <name>", "WATCH <name>", "UNWATCH <name>", "QUIT", "SHUTDOWN"],
    "push": "CHANGED <name> [<value>] to watchers after SET/DEL"
  }
})JSON"
               "\n");
        return 0;
    }

    if (a0 && (std::strcmp(a0, "--help") == 0 || std::strcmp(a0, "-h") == 0))
    {
        std::printf("Usage: DearMathCLI [--json] [--daemon <port>] [--schema] [expr...] | [-]\n"
                    "  --json    machine-readable output: one JSON object per line\n"
                    "            {\"ok\":bool,\"input\":..,\"kind\":\"value|var\",\"value\":\"..\",\"real\":..,\"imag\":..}\n"
                    "            errors: {\"ok\":false,\"input\":..,\"error\":\"..\"} (NaN/inf -> real/imag null)\n"
                    "  --daemon  use a running DearMathDaemon as the variable store\n"
                    "  --calc <left> <add|sub|mul|div> <right>  guided calculator form\n"
                    "  --sum <term> <first> <last>          finite guided sum (kind sum)\n"
                    "  --exec <line>   with --daemon: type a line into a connected GUI console\n"
                    "  --logget [n]    with --daemon: print the GUI console's last n log lines\n"
                    "  --plot <file.png> [expr in x]   render f(x) to a PNG file\n"
                    "  --range <min> <max>            x window for --plot (default -10 10)\n"
                    "  --tex <file.png> [latex]       typeset LaTeX to a PNG (--texsize <px>, default 28)\n"
                    "  --texexpr <file.png> [expr]    typeset a DearMath expression (AST -> LaTeX)\n"
                    "  --latex [expr]                 print the LaTeX form of an expression\n"
                    "  --steps <expr>                 step-by-step evaluation trace (rule + LaTeX)\n"
                    "  --diffsteps <expr>             differentiation, one rule per step\n"
                    "  --solve a b / --int a b / --deriv x0 / --ode x0 y0 x1   root, integral, d/dx, IVP\n");
        printHelp();
        return 0;
    }

    if (a0 && std::strcmp(a0, "-") != 0)
    {
        // One-shot: join args with spaces and evaluate a single expression.
        std::string expr = a0;
        for (size_t i = 1; i < args.size(); ++i)
        {
            expr += " ";
            expr += args[i];
        }
        if (latexOnly)
        {
            // LaTeX form of a DearMath expression (single typesetting pipeline:
            // the same string the GUI/--texexpr would render).
            math::Expression e;
            std::string lerr;
            if (!e.compileSymbolic(expr, lerr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(lerr).c_str());
                else
                    std::fprintf(stderr, "%s\n", lerr.c_str());
                return 1;
            }
            if (g_json)
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"latex\",\"value\":\"%s\"}\n",
                            jsonEscape(expr).c_str(), jsonEscape(e.toLatex()).c_str());
            else
                std::printf("%s\n", e.toLatex().c_str());
            return 0;
        }

        if (diffStepsMode)
        {
            math::Expression e;
            std::string serr;
            if (!e.compileSymbolic(expr, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            std::vector<math::DiffStep> st;
            if (!e.differentiateSteps(st, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"diffsteps\",\"steps\":[",
                            jsonEscape(expr).c_str());
                for (size_t i = 0; i < st.size(); ++i)
                {
                    if (i)
                        std::printf(",");
                    std::printf("{\"rule\":\"%s\",\"from\":\"%s\",\"to\":\"%s\"}",
                                  jsonEscape(st[i].rule).c_str(), jsonEscape(st[i].from).c_str(),
                                  jsonEscape(st[i].to).c_str());
                }
                std::printf("]}\n");
            }
            else
            {
                for (size_t i = 0; i < st.size(); ++i)
                    std::printf("%zu. (%s) d/dx[%s] -> %s\n", i, st[i].rule.c_str(),
                                st[i].from.c_str(), st[i].to.c_str());
            }
            return 0;
        }

        if (analysisKind >= 0 && !analysisError.empty())
        {
            const char *kindName = analysisKind == 0 ? "root"
                                   : analysisKind == 1 ? "integral"
                                   : analysisKind == 2 ? "derivative" : "ode";
            if (g_json)
                std::printf("{\"ok\":false,\"input\":\"%s\",\"kind\":\"%s\",\"error\":\"%s\"}\n",
                            jsonEscape(expr).c_str(), kindName, jsonEscape(analysisError).c_str());
            else
                std::fprintf(stderr, "%s\n", analysisError.c_str());
            return 1;
        }

        if (analysisKind == 3)
        {
            // --ode x0 y0 x1 "<f(x,y)>": adaptive RK45 initial value problem.
            math::Expression e;
            std::string serr;
            if (!e.compile(expr, true, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"kind\":\"ode\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            auto f = [&](double x, double y)
            {
                bool ok = false;
                const double value = e.evaluate(x, y, ok);
                return ok ? value : std::numeric_limits<double>::quiet_NaN();
            };
            calc::OdeResult sol = calc::solveOdeRK45(f, analysisArg[0], analysisArg[1], analysisArg[2]);
            const bool odeOk = sol.ok && std::isfinite(sol.value);
            const std::string odeError = !sol.error.empty()
                                             ? sol.error
                                             : (sol.ok ? "ODE result is not finite" : "ODE solver failed");
            if (g_json)
            {
                if (odeOk)
                    std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"ode\",\"value\":%s,\"steps\":%d}\n",
                                jsonEscape(expr).c_str(), jsonNumber(sol.value).c_str(),
                                (int)sol.points.size());
                else
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"kind\":\"ode\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(odeError).c_str());
            }
            else
            {
                if (odeOk)
                    std::printf("y(%s) = %s  (%d adaptive steps)\n",
                                math::formatNumber(analysisArg[2]).c_str(),
                                math::formatNumber(sol.value).c_str(), (int)sol.points.size());
                else
                    std::fprintf(stderr, "%s\n", odeError.c_str());
            }
            return odeOk ? 0 : 1;
        }

        if (analysisKind >= 0)
        {
            // Numeric analysis: --solve a b / --int a b / --deriv x0 over a0.
            math::Expression e;
            std::string serr;
            if (!e.compile(expr, true, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            auto f = [&](double x)
            {
                bool ok = false;
                const double value = e.evaluate(x, ok);
                return ok ? value : std::numeric_limits<double>::quiet_NaN();
            };
            calc::Result r;
            const char *kindName = "root";
            if (analysisKind == 0)
                r = calc::findRoot(f, analysisArg[0], analysisArg[1]);
            else if (analysisKind == 1)
            {
                kindName = "integral";
                r = calc::integrate(f, analysisArg[0], analysisArg[1]);
            }
            else
            {
                kindName = "derivative";
                r = calc::derivative(f, analysisArg[0]);
            }
            const bool resultOk = r.ok && std::isfinite(r.value);
            const std::string resultError = r.error.empty() && r.ok
                                                ? std::string(kindName) + " result is not finite"
                                                : r.error;
            if (g_json)
            {
                if (resultOk)
                    std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"%s\",\"value\":%s}\n",
                                jsonEscape(expr).c_str(), kindName,
                                jsonNumber(r.value).c_str());
                else
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"kind\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), kindName,
                                jsonEscape(resultError).c_str());
            }
            else
            {
                if (resultOk)
                    std::printf("%s = %s\n", kindName, math::formatNumber(r.value).c_str());
                else
                    std::fprintf(stderr, "%s\n", resultError.c_str());
            }
            return resultOk ? 0 : 1;
        }

        if (bdfMode)
        {
            math::Expression be;
            std::string berr;
            if (!be.compile(expr, true, nullptr, berr))
            {
                const std::string msg = "compile: " + berr;
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 1;
            }
            auto f = [&](double x, double y)
            {
                bool ok = true;
                return be.evaluate(x, y, ok);
            };
            const calc::OdeResult o = calc::solveOdeBDF(f, bdfArg[0], bdfArg[1], bdfArg[2]);
            if (!o.ok)
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(o.error).c_str());
                else
                    std::fprintf(stderr, "%s\n", o.error.c_str());
                return 1;
            }
            if (g_json)
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"bdf\",\"x\":%g,\"y\":%.12g,\"steps\":%zu}\n",
                            jsonEscape(expr).c_str(), bdfArg[2], o.value, o.points.size());
            else
                std::printf("y(%g) = %.12g  (%zu steps, BDF1/2)\n", bdfArg[2], o.value,
                            o.points.size());
            return 0;
        }

        if (pointsMode)
        {
            // Sample y = f(x) over --range as a JSON polyline (AI/graph data).
            math::Expression e;
            std::string perr;
            if (!e.compile(expr, true, perr))
            {
                const std::string msg = "compile: " + perr;
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 1;
            }
            if (!haveRange)
            {
                plotRange.xmin = -10.0;
                plotRange.xmax = 10.0;
            }
            const int n = pointSamples > 0 ? pointSamples : 200;
            const double dx = (plotRange.xmax - plotRange.xmin) / (double)n;
            if (g_json)
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"points\",\"xmin\":%g,"
                            "\"xmax\":%g,\"n\":%d,\"points\":[",
                            jsonEscape(expr).c_str(), plotRange.xmin, plotRange.xmax, n);
            for (int i = 0; i <= n; ++i)
            {
                const double x = plotRange.xmin + dx * (double)i;
                bool ok = true;
                const double y = e.evaluate(x, 0.0, ok);
                char numBuf[32];
                const bool finite = ok && std::isfinite(y);
                if (finite)
                    std::snprintf(numBuf, sizeof(numBuf), "%.12g", y);
                if (g_json)
                    std::printf("%s[%g,%s]", i ? "," : "", x,
                                finite ? numBuf : "null");
                else
                    std::printf("%g %s\n", x, finite ? numBuf : "nan");
            }
            if (g_json)
                std::printf("]}\n");
            return 0;
        }

        if (limitMode || taylorMode || teMode || powMode || tsMode)
        {
            math::Expression le;
            std::string lerr;
            if (!le.compile(expr, true, nullptr, lerr))
            {
                const std::string msg = "compile: " + lerr;
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 1;
            }
            limits::Trace t;
            if (taylorMode)
                t = limits::taylorAt(le, tayX0, tayN);
            else if (teMode)
                t = limits::taylorErrAt(le, teX0, teN, teX);
            else if (powMode)
                t = series::radiusSteps(expr, powX0);
            else if (tsMode)
                t = series::taylorSeriesSteps(expr, tsX0);
            else
                t = limits::limitAt(le, limA, limInf);
            if (!t.ok)
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(t.error).c_str());
                else
                    std::fprintf(stderr, "%s\n", t.error.c_str());
                return 1;
            }
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"%s\",",
                            jsonEscape(expr).c_str(),
                            taylorMode ? "taylor"
                            : limitMode ? "limit"
                            : teMode ? "taylorerr"
                            : tsMode ? "taylorseries" : "powseries");
                std::printf("\"result\":\"%s\",\"resultTex\":\"%s\",\"steps\":[",
                            jsonEscape(t.result).c_str(),
                            jsonEscape(t.resultTex).c_str());
                for (size_t s = 0; s < t.steps.size(); ++s)
                    std::printf("%s{\"text\":\"%s\",\"latex\":\"%s\"}",
                                s ? "," : "", jsonEscape(t.steps[s].text).c_str(),
                                jsonEscape(t.steps[s].latex).c_str());
                std::printf("]}\n");
            }
            else
            {
                for (const auto &st : t.steps)
                    std::printf("%s\n", st.text.c_str());
                std::printf("%s\n", t.result.c_str());
            }
            return 0;
        }
        if (factorMode)
        {
            std::vector<double> cf;
            int deg = 0;
            std::string perr;
            if (!poly::coefficients(expr, cf, deg, perr))
            {
                const std::string msg = "not a polynomial in x: " + perr;
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 1;
            }
            const poly::FactorResult f = poly::factorize(cf, deg);
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"factor\",\"factors\":[",
                            jsonEscape(expr).c_str());
                for (size_t fi = 0; fi < f.factors.size(); ++fi)
                    std::printf(fi ? ",\"%s\"" : "\"%s\"",
                                jsonEscape(f.factors[fi]).c_str());
                std::printf("],\"factored\":\"%s\"", jsonEscape(f.factored).c_str());
                if (!f.note.empty())
                    std::printf(",\"note\":\"%s\"", jsonEscape(f.note).c_str());
                std::printf("}\n");
            }
            else
            {
                std::printf("%s = %s\n", expr.c_str(), f.factored.c_str());
                if (!f.note.empty())
                    std::printf("(%s)\n", f.note.c_str());
            }
            return 0;
        }

        if (solveStepsMode)
        {
            std::vector<double> cf;
            int deg = 0;
            std::string perr;
            if (!poly::coefficients(expr, cf, deg, perr))
            {
                const std::string msg = "not a polynomial in x: " + perr;
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(msg).c_str());
                else
                    std::fprintf(stderr, "%s\n", msg.c_str());
                return 1;
            }
            const poly::SolveResult pr = poly::solve(cf, deg, 0.0, 0.0);
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"solvesteps\",\"roots\":[",
                            jsonEscape(expr).c_str());
                for (size_t ri = 0; ri < pr.roots.size(); ++ri)
                    std::printf(ri ? ",\"%s\"" : "\"%s\"",
                                math::formatNumber(pr.roots[ri]).c_str());
                std::printf("],\"steps\":[");
                for (size_t si = 0; si < pr.steps.size(); ++si)
                    std::printf(si ? ",{\"text\":\"%s\",\"latex\":\"%s\"}"
                                   : "{\"text\":\"%s\",\"latex\":\"%s\"}",
                            jsonEscape(pr.steps[si].text).c_str(),
                            jsonEscape(pr.steps[si].latex).c_str());
                std::printf("]}\n");
            }
            else
            {
                for (const auto &st : pr.steps)
                    std::printf("%s\n", st.text.c_str());
                std::printf("roots:");
                for (double r : pr.roots)
                    std::printf(" %s", math::formatNumber(r).c_str());
                std::printf("\n");
            }
            return 0;
        }

        if (stepsMode)
        {
            // Step-by-step evaluation trace (same rewrites the GUI :steps logs).
            math::Expression e;
            std::string serr;
            if (!e.compileSymbolic(expr, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            std::vector<math::EvalStep> st;
            if (!e.steps(st, serr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(serr).c_str());
                else
                    std::fprintf(stderr, "%s\n", serr.c_str());
                return 1;
            }
            if (g_json)
            {
                std::printf("{\"ok\":true,\"input\":\"%s\",\"kind\":\"steps\",\"steps\":[",
                            jsonEscape(expr).c_str());
                for (size_t i = 0; i < st.size(); ++i)
                {
                    if (i)
                        std::printf(",");
                    std::printf("{\"rule\":\"%s\",\"latex\":\"%s\"}",
                                jsonEscape(st[i].rule).c_str(), jsonEscape(st[i].latex).c_str());
                }
                std::printf("]}\n");
            }
            else
            {
                for (size_t i = 0; i < st.size(); ++i)
                    std::printf("%zu. (%s) %s\n", i, st[i].rule.c_str(), st[i].latex.c_str());
            }
            return 0;
        }

        if (!texPath.empty())
        {
            // LaTeX typeset mode: MicroTeX via the software backend in
            // src/texmath (no font libraries linked at runtime). With
            // --texexpr the input is a DearMath expression: its AST is
            // converted to LaTeX first (Expression::toLatex).
            std::string werr;
            bool ok = false;
            bool ready = true;
            std::string latex = expr;
            if (texFromExpr)
            {
                math::Expression e;
                if (e.compileSymbolic(expr, werr))
                    latex = e.toLatex();
                else
                    ready = false;
            }
            if (ready && !texmath::init("fonts"))
            {
                werr = "tex fonts not found (need ./fonts/latinmodern-math.clm2)";
                ready = false;
            }
            if (ready)
            {
                texmath::Image im = texmath::render(latex, texSize, 0xFFFFFFFFu);
                if (im.rgba.empty())
                {
                    werr = "could not typeset formula";
                }
                else
                {
                    // Composite over the standard dark panel and write PNG.
                    std::vector<unsigned char> rgb((size_t)im.width * im.height * 3);
                    for (size_t px = 0; px < (size_t)im.width * im.height; ++px)
                    {
                        unsigned a = im.rgba[px * 4 + 3];
                        rgb[px * 3 + 0] = (unsigned char)((255 * a + 22 * (255 - a)) / 255);
                        rgb[px * 3 + 1] = (unsigned char)((255 * a + 24 * (255 - a)) / 255);
                        rgb[px * 3 + 2] = (unsigned char)((255 * a + 28 * (255 - a)) / 255);
                    }
                    ok = plot::writePng(texPath, rgb, im.width, im.height, werr);
                }
            }
            if (g_json)
                std::printf("{\"ok\":%s,\"input\":\"%s\",\"kind\":\"file\",\"value\":\"%s\",\"latex\":\"%s\"%s}\n",
                            ok ? "true" : "false", jsonEscape(expr).c_str(), jsonEscape(texPath).c_str(),
                            jsonEscape(latex).c_str(),
                            ok ? "" : (",\"error\":\"" + jsonEscape(werr) + "\"").c_str());
            if (!ok && !g_json)
            {
                std::fprintf(stderr, "%s\n", werr.c_str());
                return 1;
            }
            if (ok && !g_json)
                std::printf("wrote %s\n", texPath.c_str());
            return ok ? 0 : 1;
        }

        if (!plotPath.empty())
        {
            // Plot mode: one-shot render of f(x) to a PNG (no display).
            math::Expression e;
            std::string perr;
            if (!e.compile(expr, true, perr))
            {
                if (g_json)
                    std::printf("{\"ok\":false,\"input\":\"%s\",\"error\":\"%s\"}\n",
                                jsonEscape(expr).c_str(), jsonEscape(perr).c_str());
                else
                    std::fprintf(stderr, "%s\n", perr.c_str());
                return 1;
            }
            if (!haveRange)
            {
                plotRange.xmin = -10.0;
                plotRange.xmax = 10.0;
            }
            plotRange.trig = expr.find("sin") != std::string::npos ||
                             expr.find("cos") != std::string::npos ||
                             expr.find("tan") != std::string::npos;
            std::string werr;
            bool ok = plot::saveCurvePng(
                plotPath,
                [&](double x) {
                    bool eok = false;
                    double y = e.evaluate(x, eok);
                    return eok ? y : std::numeric_limits<double>::quiet_NaN();
                },
                plotRange, werr);
            if (g_json)
                std::printf("{\"ok\":%s,\"input\":\"%s\",\"kind\":\"file\",\"value\":\"%s\"%s}\n",
                            ok ? "true" : "false", jsonEscape(expr).c_str(), jsonEscape(plotPath).c_str(),
                            ok ? "" : (",\"error\":\"" + jsonEscape(werr) + "\"").c_str());
            if (!ok)
            {
                if (!g_json)
                    std::fprintf(stderr, "%s\n", werr.c_str());
                return 1;
            }
            if (!g_json)
                std::printf("wrote %s\n", plotPath.c_str());
            return 0;
        }
        // Matrix layer first when the text uses array literals
        // (g_mats is always empty in one-shot mode).
        if (containsArrayLiteral(expr))
        {
            math::MatResult r = math::matEval(expr, g_mats);
            if (g_json) emitMatJson(expr, "value", r);
            else printMatResult(r);
            return r.ok ? 0 : 1;
        }
        math::Value v = math::evaluateExpression(expr, g_vars);
        if (g_json)
            emitJson(expr, "value", v);
        if (!v.ok)
        {
            if (!g_json)
                std::fprintf(stderr, "%s\n", v.error.c_str());
            return 1;
        }
        if (!g_json)
            std::printf("%s\n", math::formatComplex(v.number, v.imag).c_str());
        return 0;
    }

    if (a0) // "-" : script mode, quiet.
    {
        bool anyError = false;
        std::string line;
        while (std::getline(std::cin, line))
            if (!handleLine(line, anyError))
                break;
        return anyError ? 1 : 0;
    }

    // Interactive REPL.
    std::printf("DearMath CLI - type :help for commands, :quit to exit\n");
    replLoop();
    return 0;
}
