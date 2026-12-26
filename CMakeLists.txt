cmake_minimum_required(VERSION 3.27)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# set(CMAKE_CXX_EXTENSIONS OFF)
# set(CMAKE_BUILD_TYPE "RelWithDebInfo")

# Needed for tests: prefer g++ when the caller did not pick a compiler and
# g++ exists (the local MSYS2 workflow). CI passes an explicit compiler instead.
if(NOT CMAKE_CXX_COMPILER)
    find_program(DEARMATH_GXX NAMES g++ g++.exe)
    if(DEARMATH_GXX)
        set(CMAKE_CXX_COMPILER "${DEARMATH_GXX}")
    endif()
endif()

# set(CMAKE_CXX_COMPILER cl) # Using Visual Studio

# !Project
project(DearMath)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

set(CMAKE_HAVE_LIBC_PTHREAD 1)

# !Auto Download from git all the submodules
find_package(Git QUIET)

if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
    # Update submodules as needed
    option(GIT_SUBMODULE "Check submodules during build" ON)

    if(GIT_SUBMODULE)
        message(STATUS "Submodule update")
        execute_process(COMMAND ${GIT_EXECUTABLE} submodule update --init --recursive
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            RESULT_VARIABLE GIT_SUBMOD_RESULT)

        if(NOT GIT_SUBMOD_RESULT EQUAL "0")
            message(FATAL_ERROR "git submodule update --init --recursive failed with ${GIT_SUBMOD_RESULT}, please checkout submodules")
        endif()
    endif()
endif()

if(NOT EXISTS "${PROJECT_SOURCE_DIR}/external/CMakeLists.txt")
    message(FATAL_ERROR "The submodules were not downloaded! GIT_SUBMODULE was turned off or failed. Please update submodules and try again.")
endif()

# !Dependencies
# The GUI stack (GLFW + ImGui + OpenGL) is only needed for the DearMath
# window. CI tests the engine/CLI/daemon headless and configures with
# -DDEARMATH_BUILD_GUI=OFF, which skips compiling all of that.
option(DEARMATH_BUILD_GUI "Build the DearMath GUI window (ImGui/GLFW/OpenGL)" ON)

if(DEARMATH_BUILD_GUI)
    # * https://www.glfw.org/docs/3.3/build_guide.html
    add_subdirectory(external/glfw)

    # * Imgui
    add_subdirectory(external)

    # * OpenGL
    find_package(OpenGL REQUIRED)
endif()

# * MicroTeX (vendored fork, imgui_bundle branch): LaTeX typesetting.
# Static build, logging off; src/texmath.cpp provides a software graphics
# backend (affine + scanline path fill) so no Qt/GTK/cairo/GDI is used.
set(MICROTEX_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(HAVE_LOG OFF CACHE BOOL "" FORCE)
# We pass explicit font paths, so the auto font-search (and its Boost
# filesystem fallback when the std::fs probe misses) is not needed.
set(MICROTEX_HAVE_AUTO_FONT_FIND OFF CACHE BOOL "" FORCE)
add_subdirectory(external/microtex EXCLUDE_FROM_ALL)

# Math + text fonts next to the executables (texmath looks in ./fonts).
file(GLOB DEARMATH_TEX_FONTS
    "${PROJECT_SOURCE_DIR}/external/microtex/res/lm-math/latinmodern-math.*"
    "${PROJECT_SOURCE_DIR}/external/microtex/res/tex-gyre/texgyredejavu-math.*")
file(COPY ${DEARMATH_TEX_FONTS} DESTINATION ${PROJECT_BINARY_DIR}/fonts)

# !Engine: the UI-free math core as its own static lib, shared by the
# GUI, the CLI and the unit tests (and embeddable by external consumers).
add_library(dearmath_engine STATIC
    src/expression.cpp
    src/expression.h
    src/guided.cpp
    src/guided.h
    src/matrix.cpp
    src/matrix.h
    src/calculus.cpp
    src/calculus.h
    src/poly.cpp
    src/poly.h
    src/numth.cpp
    src/numth.h
    src/limitscan.cpp
    src/limitscan.h
    src/eigen.cpp
    src/eigen.h
    src/series.cpp
    src/series.h
    src/fcnstudy.cpp
    src/fcnstudy.h
    src/improper.cpp
    src/improper.h
    src/ineq.cpp
    src/ineq.h
    src/trigeq.cpp
    src/trigeq.h
    src/limsteps.cpp
    src/limsteps.h
    src/triineq.cpp
    src/triineq.h
    src/plotpng.cpp
    src/plotpng.h
    src/texmath.cpp
    src/texmath.h
)
target_link_libraries(dearmath_engine PUBLIC microtex)

# !Build (GUI only)
if(DEARMATH_BUILD_GUI)
    add_subdirectory(src)
endif()

# !CLI: same engine as the GUI, no ImGui/GLFW/OpenGL dependency
add_executable(DearMathCLI
    cli/main_cli.cpp
    daemon/client.cpp
)
target_link_libraries(DearMathCLI PRIVATE dearmath_engine)

# !Tests (expression engine is UI-free, so it can be unit-tested headless)
enable_testing()
add_executable(test_expression
    tests/test_expression.cpp
)
target_link_libraries(test_expression PRIVATE dearmath_engine)
add_test(NAME expression COMMAND test_expression)
add_executable(test_guided
    tests/test_guided.cpp
)
target_link_libraries(test_guided PRIVATE dearmath_engine)
add_test(NAME guided COMMAND test_guided)
add_test(NAME cli_smoke COMMAND DearMathCLI 2+3*4)
add_test(NAME cli_guided_calc COMMAND DearMathCLI --json --calc 2 add 3)
set_tests_properties(cli_guided_calc PROPERTIES PASS_REGULAR_EXPRESSION "\"real\":5")
add_test(NAME cli_guided_calc_group COMMAND DearMathCLI --json --calc "1+2" mul "3*4")
set_tests_properties(cli_guided_calc_group PROPERTIES PASS_REGULAR_EXPRESSION "\"real\":36")
add_test(NAME cli_guided_calc_error COMMAND DearMathCLI --json --calc 2 pow 3)
set_tests_properties(cli_guided_calc_error PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_guided_sum COMMAND DearMathCLI --json --sum x^2 1 4)
set_tests_properties(cli_guided_sum PROPERTIES PASS_REGULAR_EXPRESSION "\"real\":30")
add_test(NAME cli_guided_sum_error COMMAND DearMathCLI --json --sum x 4 1)
set_tests_properties(cli_guided_sum_error PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_guided_sum_bad_bounds COMMAND DearMathCLI --json --sum x 1.5 4)
set_tests_properties(cli_guided_sum_bad_bounds PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_guided_int_inf_error COMMAND DearMathCLI --json --int 1 inf "1/x^2")
set_tests_properties(cli_guided_int_inf_error PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_matrix COMMAND DearMathCLI --json "det([[2,0],[0,3]])")
add_test(NAME cli_stats COMMAND DearMathCLI --json "mean([[2,4],[4,4],[5,5]])")
add_test(NAME cli_plot COMMAND DearMathCLI --json --plot cli_plot_test.png "sin(x) * exp(-x/10)")
add_test(NAME cli_tex COMMAND DearMathCLI --json --tex cli_tex_test.png "x = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}")
add_test(NAME cli_texexpr COMMAND DearMathCLI --json --texexpr cli_texexpr_test.png "(-b + sqrt(b^2 - 4*a*c))/(2*a)")
add_test(NAME cli_steps COMMAND DearMathCLI --steps "2+3*4")
add_test(NAME cli_texsize_bad_value COMMAND DearMathCLI --json --texsize abc "2+3")
set_tests_properties(cli_texsize_bad_value PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_solvesteps COMMAND DearMathCLI --solvesteps "x^2-5x+6")
add_test(NAME cli_factor COMMAND DearMathCLI --json --factor "x^4-5x^2+4")
add_test(NAME cli_bdf COMMAND DearMathCLI --json --bdf 0 0 5 "-100*(y-cos(x))")
add_test(NAME cli_bdf_bad_point COMMAND DearMathCLI --json --bdf abc 1 1 "y")
set_tests_properties(cli_bdf_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_points COMMAND DearMathCLI --json --points --samples 10 --range 0 1 "x^2")
add_test(NAME cli_points_bad_samples COMMAND DearMathCLI --json --points --samples abc --range 0 1 "x")
set_tests_properties(cli_points_bad_samples PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_points_bad_range COMMAND DearMathCLI --json --points --range abc 1 "x")
set_tests_properties(cli_points_bad_range PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_series_conv COMMAND DearMathCLI --series "1/x^2")
set_tests_properties(cli_series_conv PROPERTIES
    PASS_REGULAR_EXPRESSION "converges")
add_test(NAME cli_series_div COMMAND DearMathCLI --series "1/x")
set_tests_properties(cli_series_div PROPERTIES
    PASS_REGULAR_EXPRESSION "diverges")
add_test(NAME cli_series_n COMMAND DearMathCLI --json --series "1/n^2")
set_tests_properties(cli_series_n PROPERTIES
    PASS_REGULAR_EXPRESSION "converges")
add_test(NAME cli_cross COMMAND DearMathCLI --cross "[1, 2, 3]" "[4, 5, 6]")
set_tests_properties(cli_cross PROPERTIES
    PASS_REGULAR_EXPRESSION "\\(-3, 6, -3\\)")
add_test(NAME cli_powseries COMMAND DearMathCLI --powseries 0 "1/(x*2^x)")
set_tests_properties(cli_powseries PROPERTIES
    PASS_REGULAR_EXPRESSION "R = 2")
add_test(NAME cli_powseries_bad_point COMMAND DearMathCLI --json --powseries abc "1/(x*2^x)")
set_tests_properties(cli_powseries_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_powseries_inf COMMAND DearMathCLI --powseries 0 "1/fact(x)")
set_tests_properties(cli_powseries_inf PROPERTIES
    PASS_REGULAR_EXPRESSION "R = infinity")
add_test(NAME cli_taylorseries_inf COMMAND DearMathCLI --taylorseries 0 exp(x))
set_tests_properties(cli_taylorseries_inf PROPERTIES PASS_REGULAR_EXPRESSION "R = infinity")
add_test(NAME cli_taylorseries_ln COMMAND DearMathCLI --taylorseries 1 "ln(x)")
set_tests_properties(cli_taylorseries_ln PROPERTIES PASS_REGULAR_EXPRESSION "at x = 0: diverges")
add_test(NAME cli_taylorseries_bad_point COMMAND DearMathCLI --json --taylorseries abc "exp(x)")
set_tests_properties(cli_taylorseries_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_study_poly COMMAND DearMathCLI --study "x^2-4")
set_tests_properties(cli_study_poly PROPERTIES PASS_REGULAR_EXPRESSION "local min \\(0, -4\\)")
add_test(NAME cli_study_rat COMMAND DearMathCLI --study "1/(x-1)")
set_tests_properties(cli_study_rat PROPERTIES PASS_REGULAR_EXPRESSION "vertical asymptote x = 1")
add_test(NAME cli_imp_conv COMMAND DearMathCLI --improper 1 inf "1/x^2")
set_tests_properties(cli_imp_conv PROPERTIES PASS_REGULAR_EXPRESSION "converges, value ~= 1")
add_test(NAME cli_improper_bad_bound COMMAND DearMathCLI --json --improper abc 1 "x")
set_tests_properties(cli_improper_bad_bound PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_imp_div COMMAND DearMathCLI --improper 1 inf "1/x")
set_tests_properties(cli_imp_div PROPERTIES PASS_REGULAR_EXPRESSION "diverges")
add_test(NAME cli_imp_sing COMMAND DearMathCLI --improper 0 1 "1/sqrt(x)")
set_tests_properties(cli_imp_sing PROPERTIES PASS_REGULAR_EXPRESSION "converges, value ~= 2")
add_test(NAME cli_ineq_poly COMMAND DearMathCLI --ineq "x^2-1 >= 0")
set_tests_properties(cli_ineq_poly PROPERTIES PASS_REGULAR_EXPRESSION "x <= -1; x >= 1")
add_test(NAME cli_ineq_rat COMMAND DearMathCLI --ineq "(x^2-1)/(x-2) >= 0")
set_tests_properties(cli_ineq_rat PROPERTIES PASS_REGULAR_EXPRESSION "-1 <= x <= 1; x > 2")
add_test(NAME cli_ineq_touch COMMAND DearMathCLI --ineq "(x-1)^2 <= 0")
set_tests_properties(cli_ineq_touch PROPERTIES PASS_REGULAR_EXPRESSION "x = 1")
add_test(NAME cli_tri_sin COMMAND DearMathCLI --trigeq "sin(x) = 0.5")
set_tests_properties(cli_tri_sin PROPERTIES PASS_REGULAR_EXPRESSION "x = pi/6 ")
add_test(NAME cli_tri_tan COMMAND DearMathCLI --trigeq "tan(x) = 1")
set_tests_properties(cli_tri_tan PROPERTIES PASS_REGULAR_EXPRESSION "pi/4 ")
add_test(NAME cli_tri_none COMMAND DearMathCLI --trigeq "sin(x) = 2")
set_tests_properties(cli_tri_none PROPERTIES PASS_REGULAR_EXPRESSION "no solution")
add_test(NAME cli_lim_cancel COMMAND DearMathCLI --limsteps 1 "(x^2-1)/(x-1)")
set_tests_properties(cli_lim_cancel PROPERTIES PASS_REGULAR_EXPRESSION "limit = 2 "
)
add_test(NAME cli_lim_dom COMMAND DearMathCLI --limsteps inf "(3*x^2+1)/(x^2-5)")
set_tests_properties(cli_lim_dom PROPERTIES PASS_REGULAR_EXPRESSION "limit = 3 \\(dominant power\\)")
add_test(NAME cli_limsteps_bad_point COMMAND DearMathCLI --json --limsteps abc "(x^2-1)/(x-1)")
set_tests_properties(cli_limsteps_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_lim_sin COMMAND DearMathCLI --limsteps 0 "sin(2*x)/(3*x)")
set_tests_properties(cli_lim_sin PROPERTIES PASS_REGULAR_EXPRESSION "tangent replacement")
add_test(NAME cli_triineq_sin COMMAND DearMathCLI --triineq "sin(x) > 0.5")
set_tests_properties(cli_triineq_sin PROPERTIES PASS_REGULAR_EXPRESSION "where pi/6 < x < 5pi/6: f")
add_test(NAME cli_triineq_cos COMMAND DearMathCLI --triineq "cos(x) >= 0")
set_tests_properties(cli_triineq_cos PROPERTIES PASS_REGULAR_EXPRESSION "join across the period boundary")
add_test(NAME cli_triineq_tan COMMAND DearMathCLI --triineq "tan(x) > 1")
set_tests_properties(cli_triineq_tan PROPERTIES PASS_REGULAR_EXPRESSION "where pi/4 < x < pi/2: f")
add_test(NAME cli_taylorerr COMMAND DearMathCLI --taylorerr 0 2 1 "exp(x)")
add_test(NAME cli_taylorerr_bad_point COMMAND DearMathCLI --json --taylorerr abc 2 1 "exp(x)")
set_tests_properties(cli_taylorerr_bad_point PROPERTIES WILL_FAIL TRUE)
set_tests_properties(cli_taylorerr PROPERTIES
    PASS_REGULAR_EXPRESSION "Lagrange error bound")
add_test(NAME cli_eig COMMAND DearMathCLI --eig "[2, 1; 1, 2]")
set_tests_properties(cli_eig PROPERTIES
    PASS_REGULAR_EXPRESSION "eigenvalues: 1, 3")
add_test(NAME cli_rc COMMAND DearMathCLI --rc "[1, 2, 3; 2, 4, 7]")
set_tests_properties(cli_rc PROPERTIES
    PASS_REGULAR_EXPRESSION "system has NO solution")
add_test(NAME cli_limit COMMAND DearMathCLI --limit 0 "sin(x)/x")
set_tests_properties(cli_limit PROPERTIES
    PASS_REGULAR_EXPRESSION "L = 1")
add_test(NAME cli_limit_bad_point COMMAND DearMathCLI --json --limit abc "x")
set_tests_properties(cli_limit_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_taylor COMMAND DearMathCLI --taylor 0 5 "sin(x)")
add_test(NAME cli_taylor_bad_point COMMAND DearMathCLI --json --taylor abc 3 "x^2")
add_test(NAME cli_taylor_bad_order COMMAND DearMathCLI --json --taylor 0 abc "x^2")
set_tests_properties(cli_taylor_bad_point cli_taylor_bad_order PROPERTIES WILL_FAIL TRUE)
set_tests_properties(cli_taylor PROPERTIES
    PASS_REGULAR_EXPRESSION "x - 0.1666666667x\\^3")
add_test(NAME cli_nt COMMAND DearMathCLI --json --nt gcd 1071 462)
add_test(NAME cli_crt COMMAND DearMathCLI --json --nt crt 2 3 3 5 2 7)
set_tests_properties(cli_nt PROPERTIES
    PASS_REGULAR_EXPRESSION "gcd\\(1071, 462\\) = 21")
set_tests_properties(cli_crt PROPERTIES
    PASS_REGULAR_EXPRESSION "x = 23 \\(mod 105\\)")
add_test(NAME cli_diffsteps COMMAND DearMathCLI --diffsteps "x^2*sin(x)")
add_test(NAME cli_analysis COMMAND DearMathCLI --json --solve 0 3 "x^2-2")
add_test(NAME cli_solve_bad_bound COMMAND DearMathCLI --json --solve abc 3 "x^2-2")
set_tests_properties(cli_solve_bad_bound PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_deriv_bad_point COMMAND DearMathCLI --json --deriv abc "x^3")
set_tests_properties(cli_deriv_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_ode COMMAND DearMathCLI --json --ode 0 1 1 "y")
add_test(NAME cli_ode_bad_point COMMAND DearMathCLI --json --ode abc 1 1 "y")
set_tests_properties(cli_ode_bad_point PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_daemon_bad_port COMMAND DearMathCLI --json --daemon abc "2+3")
set_tests_properties(cli_daemon_bad_port PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_logget_bad_count COMMAND DearMathCLI --json --daemon 0 --logget 12junk)
set_tests_properties(cli_logget_bad_count PROPERTIES PASS_REGULAR_EXPRESSION "Log tail count must be an integer")

# !Daemon: localhost variable store, std + sockets only (no GUI deps)
add_executable(DearMathDaemon daemon/main_daemon.cpp)
if (WIN32)
    target_link_libraries(DearMathDaemon ws2_32)
    target_link_libraries(DearMathCLI PRIVATE ws2_32)
endif()
