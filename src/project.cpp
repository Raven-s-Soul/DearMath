#include "project.h"
#include "console.h"
#include <stdio.h>
#include "imgui_internal.h" // DockBuilder: first-run tiled layout (semi-internal API)
#define GL_SILENCE_DEPRECATION
#if defined(IMGUI_IMPL_OPENGL_ES2)
#include <GLES2/gl2.h>
#endif

// [Win32] Our example includes a copy of glfw3.lib pre-compiled with VS2010 to maximize ease of testing and compatibility with old VS compilers.
// To link with VS2010-era libraries, VS2015+ requires linking with legacy_stdio_definitions.lib, which we do using this pragma.
// Your own project should not be affected, as you are likely to link with a newer binary of GLFW that is adequate for your version of Visual Studio.
#if defined(_MSC_VER) && (_MSC_VER >= 1900) && !defined(IMGUI_DISABLE_WIN32_FUNCTIONS)
#pragma comment(lib, "legacy_stdio_definitions")
#endif

// This example can also compile and run with Emscripten! See 'Makefile.emscripten' for details.
#ifdef __EMSCRIPTEN__
#include "../libs/emscripten/emscripten_mainloop_stub.h"
#endif

static void glfw_error_callback(int error, const char *description)
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// True when imgui.ini already stores a dock layout ("[Docking][Data]" tree
// section). Used to build the default tiled layout only on the very first run.
static bool hasSavedDockLayout()
{
    const char *ini = ImGui::GetIO().IniFilename;
    if (ini == nullptr)
        return false;
    FILE *f = fopen(ini, "rb");
    if (f == nullptr)
        return false;
    std::string content;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        content.append(buf, n);
    fclose(f);
    return content.find("[Docking][Data]") != std::string::npos;
}

// One-shot layout upgrades: a side file "dearmath.layout" stores the
// version of the default tiling the current imgui.ini was built against.
// When it disagrees (or is missing), the stored layout predates the current
// default and gets dropped so the default is rebuilt exactly once.
// Bump the version string when the default layout changes; remove this
// pair once the window set settles down. (A marker inside imgui.ini itself
// does not work: ImGui rewrites the whole file and drops unknown sections
// that were not loaded at CreateContext time.)
static void upgradeStaleIniLayout()
{
    FILE *f = fopen("dearmath.layout", "rb");
    std::string version;
    if (f != nullptr)
    {
        char buf[128];
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        buf[n] = 0;
        version = buf;
        fclose(f);
    }
    if (version.find("DearMathLayoutV4") != std::string::npos)
        return; // current version: keep the user's layout
    std::remove("imgui.ini");
    f = fopen("dearmath.layout", "wb");
    if (f != nullptr)
    {
        fputs("DearMathLayoutV4\n", f);
        fclose(f);
    }
}

int main()
{
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit())
        return 1;

        // Decide GL+GLSL versions
#if defined(IMGUI_IMPL_OPENGL_ES2)
    // GL ES 2.0 + GLSL 100
    const char *glsl_version = "#version 100";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#elif defined(__APPLE__)
    // GL 3.2 + GLSL 150
    const char *glsl_version = "#version 150";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE); // 3.2+ only
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);           // Required on Mac
#else
    // GL 3.0 + GLSL 130
    const char *glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    // glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // 3.2+ only
    // glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);            // 3.0+ only
#endif

    // Create window with graphics context
    GLFWwindow *window = glfwCreateWindow(1280, 720, "DearMath", nullptr, nullptr);
    if (window == nullptr)
        return 1;

    // Drop layouts saved before the current default tiling so it gets
    // rebuilt exactly once (tracked via the dearmath.layout side file).
    upgradeStaleIniLayout();

    // Set the GLFW key and mouse position callbacks
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    // Set mouse button callback
    glfwSetMouseButtonCallback(window, mouseButtonCallback);

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // Enable vsyn

    project gui(ImVec4(0.45f, 0.55f, 0.60f, 1.00f));
    gui.Init(window, glsl_version);

    // Main loop
#ifdef __EMSCRIPTEN__
    // For an Emscripten build we are disabling file-system access, so let's not attempt to do a fopen() of the imgui.ini file.
    // You may manually call LoadIniSettingsFromMemory() to load settings from your own storage.
    io.IniFilename = nullptr;
    EMSCRIPTEN_MAINLOOP_BEGIN
#else

    //* Adaptive frame loop: instead of busy-waiting at 60 fps, sleep on
    // glfwWaitEventsTimeout when idle and render whenever the OS wakes us.
    // Key point for multi-viewports: our custom callbacks are only registered
    // on the MAIN window, so clicks in detached windows never refresh anything.
    // Rendering one frame per event wake-up makes detached windows responsive.
    auto last_time = std::chrono::steady_clock::now();
    const int target_fps = 60;
    const double target_frame_duration = 1.0 / target_fps;

    while (!glfwWindowShouldClose(window))
    {
        if (framesToRender <= 0)
        {
            // Idle: block until any event on any window; the timeout heartbeat
            // keeps animations finishing and the log clock ticking at ~5 fps.
            glfwWaitEventsTimeout(0.2);
            framesToRender = 1; // the wake-up event itself always deserves a frame
        }
        else
        {
            // Active burst (FramesNext frames): pace at target fps.
            auto now = std::chrono::steady_clock::now();
            std::chrono::duration<double> elapsed = now - last_time;
            if (elapsed.count() < target_frame_duration)
                std::this_thread::sleep_for(std::chrono::duration<double>(target_frame_duration - elapsed.count()));
            last_time = std::chrono::steady_clock::now();
            framesToRender--;
        }

        glfwPollEvents();
        gui.newFrame();
        gui.Update();
        gui.Render(window);
    }
#endif
#ifdef __EMSCRIPTEN__
EMSCRIPTEN_MAINLOOP_END;
#endif

gui.Shoutdown(window);
return 0;
}

void project::Init(GLFWwindow *window, const char *glsl_version)
{
    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;  // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;     // Enable Docking
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;   // Enable Multi-Viewport / Platform Windows
    // io.ConfigViewportsNoAutoMerge = true;
    // io.ConfigViewportsNoTaskBarIcon = true;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    // ImGui::StyleColorsLight();

    // When viewports are enabled we tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
    ImGuiStyle &style = ImGui::GetStyle();

    // Comfortable spacing: keep controls readable and leave room for labels.
    style.WindowPadding = ImVec2(10.0f, 10.0f);
    style.FramePadding = ImVec2(7.0f, 5.0f);
    style.ItemSpacing = ImVec2(9.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.ScrollbarSize = 14.0f;
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        style.WindowRounding = 6.0f;
        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // Load Fonts
    // - If no fonts are loaded, dear imgui will use the default font. You can also load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    // - AddFontFromFileTTF() will return the ImFont* so you can store it if you need to select the font among multiple.
    // - If the file cannot be loaded, the function will return a nullptr. Please handle those errors in your application (e.g. use an assertion, or display an error and quit).
    // - The fonts will be rasterized at a given size (w/ oversampling) and stored into a texture when calling ImFontAtlas::Build()/GetTexDataAsXXXX(), which ImGui_ImplXXXX_NewFrame below will call.
    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use Freetype for higher quality font rendering.
    // - Read 'docs/FONTS.md' for more instructions and details.
    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    // - Our Emscripten build process allows embedding fonts to be accessible at runtime from the "fonts/" folder. See Makefile.emscripten for details.
    // io.Fonts->AddFontDefault();
    // io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf", 18.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf", 16.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf", 16.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf", 15.0f);
    // ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
    // IM_ASSERT(font != nullptr);
}

void project::Update()
{
    // DEARMATH_DAEMON=<port>: attach the GUI to a running daemon at startup
    // so agents can drive this console through the daemon (see EXEC/LOGGET).
    static bool daemonBootDone = false;
    if (!daemonBootDone)
    {
        daemonBootDone = true;
        console.autoConnectFromEnv(vars);
    }
    ImGuiID dockId = ImGui::DockSpaceOverViewport(ImGui::GetMainViewport());

    // First run (no dock layout stored yet): tile the main windows with
    // Guided on the left, Graph on the right, and Logs + Console in the middle.
    static bool layoutTried = false;
    if (!layoutTried)
    {
        layoutTried = true;
        if (!hasSavedDockLayout())
        {
            ImGuiID guidedPane = 0, rest = 0, graphPane = 0, centerCol = 0,
                    logsPane = 0, consolePane = 0;
            ImGui::DockBuilderSplitNode(dockId, ImGuiDir_Left, 0.30f, &guidedPane, &rest);
            ImGui::DockBuilderSplitNode(rest, ImGuiDir_Right, 0.52f, &graphPane, &centerCol);
            ImGui::DockBuilderSplitNode(centerCol, ImGuiDir_Down, 0.38f, &consolePane, &logsPane);
            ImGui::DockBuilderDockWindow("Guided", guidedPane);
            ImGui::DockBuilderDockWindow("Variables", guidedPane);
            ImGui::DockBuilderDockWindow("Graph", graphPane);
            ImGui::DockBuilderDockWindow("Logs", logsPane);
            ImGui::DockBuilderDockWindow("Console", consolePane);
            ImGui::DockBuilderFinish(dockId);
        }
    }

    static bool isConsoleOn = true;
    static bool isLoggerOn = true;
    static bool isAboutOn = false;
    static bool isGraphOn = true;
    static bool isVariablesOn = false;
    static bool isGuidedOn = true;

    MenuBar(isConsoleOn, isLoggerOn, isAboutOn, isGraphOn, isVariablesOn, isGuidedOn);

    if (isAboutOn)
    {
        About(isAboutOn);
    }

    // One shared variable store behind every window.
    graph.setVarStore(&vars);

    if (isGraphOn)
    {
        graph.draw(&isGraphOn);
    }

    if (isGuidedOn)
    {
        guided.draw(console, graph, isGraphOn, vars, &isGuidedOn);
    }

    if (isVariablesOn)
    {
        variables.draw(vars, console.loggerRef(), &isVariablesOn);
    }

    if (isConsoleOn)
    {
        console.draw(isLoggerOn, graph, isGraphOn, vars);
    }

}

void project::Render(GLFWwindow *window)
{
    // Rendering
    ImGui::Render();
    int display_w, display_h;
    glfwGetFramebufferSize(window, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);
    glClearColor(clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    // Update and Render additional Platform Windows
    // (Platform functions may change the current OpenGL context, so we save/restore it to make it easier to paste this code elsewhere.
    //  For this specific demo app we could also call glfwMakeContextCurrent(window) directly)
    if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        GLFWwindow *backup_current_context = glfwGetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        glfwMakeContextCurrent(backup_current_context);
    }
    //? Attention Here
    glfwSwapBuffers(window);
}

void project::Shoutdown(GLFWwindow *window)
{
    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
}

void project::newFrame()
{
    // Start the Dear ImGui frame
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

// Key callback for GLFW
void keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    // Check for key presses
    if (action == GLFW_PRESS || action == GLFW_REPEAT)
    {
        framesToRender = FramesNext; // Set flag to true on key press
    }
}

// Mouse callback for GLFW
void mouseCallback(GLFWwindow *window, double xpos, double ypos)
{
    framesToRender = FramesNext; // Set flag to true on mouse movement
}

// Mouse button callback for GLFW
void mouseButtonCallback(GLFWwindow *window, int button, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
        framesToRender = FramesNext; // Set to render for the next 10 frames on mouse click
    }
}