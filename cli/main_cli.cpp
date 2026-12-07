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

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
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
double g_xMin = -10.0, g_xMax = 10.0;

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
    return s == "x" || s == "y" || s == "i" || s == "pi" || s == "e" || s == "tau" || s == "phi";
}

void printHelp()
{
    std::printf(
        "Commands:\n"
        "  <name> = <expr>   store a variable, usable in later lines and :plot\n"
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
        if (g_vars.empty())
            std::printf("-> no variables stored\n");
        for (const auto &kv : g_vars)
            std::printf("  %s = %s\n", kv.first.c_str(),
                        math::formatComplex(kv.second.real(), kv.second.imag()).c_str());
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
            g_vars.clear();
        else if (!g_vars.erase(name))
            std::printf("-> no variable named '%s'\n", name.c_str());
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
                std::printf("-> '%s' is reserved and cannot be assigned\n", name.c_str());
                anyError = true;
                return true;
            }
            math::Value v = math::evaluateExpression(rhs, g_vars);
            if (!v.ok)
            {
                std::printf("-> %s\n", v.error.c_str());
                anyError = true;
                return true;
            }
            g_vars[name] = std::complex<double>(v.number, v.imag);
            std::printf("%s = %s\n", name.c_str(),
                        math::formatComplex(v.number, v.imag).c_str());
            return true;
        }
        // Left side not a plain name: fall through (e.g. "2 = 3" errors below).
    }

    math::Value v = math::evaluateExpression(line, g_vars);
    if (!v.ok)
    {
        std::printf("-> %s\n", v.error.c_str());
        anyError = true;
    }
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
    if (argc >= 2 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0))
    {
        std::printf("Usage: DearMathCLI [expr...] | [-] \n");
        printHelp();
        return 0;
    }

    if (argc >= 2 && std::strcmp(argv[1], "-") != 0)
    {
        // One-shot: join args with spaces and evaluate a single expression.
        std::string expr = argv[1];
        for (int i = 2; i < argc; ++i)
        {
            expr += " ";
            expr += argv[i];
        }
        math::Value v = math::evaluateExpression(expr, g_vars);
        if (!v.ok)
        {
            std::fprintf(stderr, "%s\n", v.error.c_str());
            return 1;
        }
        std::printf("%s\n", math::formatComplex(v.number, v.imag).c_str());
        return 0;
    }

    if (argc >= 2) // "-" : script mode, quiet.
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
