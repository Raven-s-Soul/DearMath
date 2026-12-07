# DearMath
[![Build Status](https://github.com/Raven-s-Soul/DearMath/actions/workflows/main.yaml/badge.svg)](https://github.com/Raven-s-Soul/DearMath/actions?workflow=Build)

A desktop graphing calculator built with [Dear ImGui](https://github.com/ocornut/imgui), [GLFW](https://www.glfw.org) and [OpenGL](https://en.wikipedia.org/wiki/OpenGL). Planned features are tracked in [ROADMAP.md](ROADMAP.md).

### Features:
•  **Console window** — type an expression to evaluate it, or use commands:
    - `:plot x^2-3` — set the function graphed in the Graph window (`x` is the variable)
    - `:range -5 5 -10 10` — set the graph view (xMin xMax yMin yMax)
    - `:help` / `:clear` — help text / clear the log
    - Up/Down arrows browse command history
    - Supports operators `+ - * / % ^`, parentheses, implicit multiplication (`2pi`, `2(3+4)`),
      scientific notation (`1.5e3`), constants (`pi`, `e`, `tau`, `phi`) and functions
      (`sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`..., `exp`, `ln`, `log`, `log2`,
      `sqrt`, `cbrt`, `abs`, `floor`, `ceil`, `round`, `sign`, `sec`, `csc`, `cot`, `pow`, `min`, `max`)

•  **Graph window** — plots y=f(x) with auto-scaled grid and axes, wheel zoom, drag pan,
    automatic Y fit (toggleable) and discontinuity detection for asymptotes

•  **Logger window** — colored output log, copy-to-clipboard and save-to-file

•  **Sane default layout** — first run tiles the windows with no gaps:
    Graph on the right, Logs top-left, Console bottom-left. Everything is
    dockable/undockable; delete `imgui.ini` to restore the default layout.

•  **Multi-Viewports** ([ImGui docking/multi-viewport](https://github.com/ocornut/imgui/wiki/Multi-Viewports)) — windows can be undocked to their own OS windows

•  **Event-driven render loop** — sleeps when idle (no CPU burn), refreshes on any event, including clicks in detached viewport windows

•  [GLFW](https://github.com/glfw/glfw) window creation and [OpenGL](https://en.wikipedia.org/wiki/OpenGL) rendering

### Building:
Requires [CMake](https://github.com/Kitware/CMake) (3.27+) and a C++17 compiler.
Git submodules (`external/imgui`, `external/glfw`) are fetched automatically by CMake.

Windows:
```
buildWin.bat
```
Linux / macOS:
```
./buildUnixDarwin.sh
```
Or manually:
```
cmake -B build
cmake --build build
```

### Tests:
The expression engine is UI-free and covered by unit tests:
```
cmake -B build && cmake --build build && ctest --test-dir build
```

### License:
MIT — see [LICENSE](LICENSE).
