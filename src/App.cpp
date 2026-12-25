#include "EasyHammer/App.h"

#include <SDL2/SDL.h>
#include <imgui.h>
#include <backends/imgui_impl_sdl2.h>
#include <backends/imgui_impl_opengl3.h>

#include "EasyHammer/GLLoader.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstring>
#include <algorithm>

App::App() {}

App::~App() { Shutdown(); }

bool App::Init() {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    // Request OpenGL compatibility profile (immediate-mode rendering)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    window_ = SDL_CreateWindow(
        "EasyHammer - Hammer++ CAD Editor",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1400, 900,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
    if (!window_) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    glContext_ = SDL_GL_CreateContext(window_);
    if (!glContext_) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(window_, glContext_);
    SDL_GL_SetSwapInterval(1);

    if (!InitGL()) {
        fprintf(stderr, "Failed to initialize OpenGL loader\n");
        return false;
    }

    fprintf(stderr, "OpenGL %s\n", glGetString(GL_VERSION));

    // ImGui (docking branch)
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    ImGui::StyleColorsDark();

    // Hammer dark charcoal #1E1E1E theme
    ImVec4* colors = ImGui::GetStyle().Colors;
    colors[ImGuiCol_WindowBg]              = ImVec4(0.118f, 0.118f, 0.118f, 1.00f);
    colors[ImGuiCol_ChildBg]               = ImVec4(0.118f, 0.118f, 0.118f, 1.00f);
    colors[ImGuiCol_PopupBg]               = ImVec4(0.118f, 0.118f, 0.118f, 1.00f);
    colors[ImGuiCol_Border]                = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_FrameBg]               = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_FrameBgActive]         = ImVec4(0.35f, 0.35f, 0.35f, 1.00f);
    colors[ImGuiCol_TitleBg]               = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
    colors[ImGuiCol_TitleBgActive]         = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_MenuBarBg]             = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
    colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]   = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
    colors[ImGuiCol_CheckMark]             = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
    colors[ImGuiCol_SliderGrab]            = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);
    colors[ImGuiCol_Button]                = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);
    colors[ImGuiCol_ButtonHovered]         = ImVec4(0.35f, 0.35f, 0.35f, 1.00f);
    colors[ImGuiCol_ButtonActive]          = ImVec4(0.45f, 0.45f, 0.45f, 1.00f);
    colors[ImGuiCol_Header]                = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = ImVec4(0.35f, 0.35f, 0.35f, 1.00f);
    colors[ImGuiCol_Tab]                   = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_TabHovered]            = ImVec4(0.28f, 0.28f, 0.28f, 1.00f);
    colors[ImGuiCol_Separator]             = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);

    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.f;        // 0px rounding
    style.ChildRounding  = 0.f;
    style.FrameRounding  = 0.f;
    style.PopupRounding  = 0.f;
    style.ScrollbarRounding = 0.f;
    style.GrabRounding   = 0.f;
    style.TabRounding    = 0.f;
    style.WindowBorderSize = 1.f;      // 1px borders
    style.ChildBorderSize  = 1.f;
    style.PopupBorderSize  = 1.f;
    style.WindowPadding    = ImVec2(4.f, 4.f);   // 4px padding
    style.FramePadding     = ImVec2(4.f, 4.f);
    style.ItemSpacing      = ImVec2(4.f, 4.f);

    ImGui_ImplSDL2_InitForOpenGL(window_, glContext_);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Create the four viewports
    vp3D_   = std::make_unique<Viewport>(Viewport::Type::Perspective3D, "3D Perspective");
    vpTop_  = std::make_unique<Viewport>(Viewport::Type::TopXY,         "Top X/Y");
    vpFront_= std::make_unique<Viewport>(Viewport::Type::FrontYZ,       "Front Y/Z");
    vpSide_ = std::make_unique<Viewport>(Viewport::Type::SideXZ,        "Side X/Z");

    // Initial camera positions
    vp3D_->eye   = glm::vec3(-256.f, -256.f, 256.f);
    vp3D_->target= glm::vec3(0.f, 0.f, 0.f);
    vp3D_->up    = glm::vec3(0.f, 0.f, 1.f);

    vpTop_->eye   = glm::vec3(0.f, 0.f, 512.f);
    vpTop_->target= glm::vec3(0.f, 0.f, 0.f);
    vpTop_->up    = glm::vec3(0.f, 1.f, 0.f);

    vpFront_->eye   = glm::vec3(0.f, -512.f, 0.f);
    vpFront_->target= glm::vec3(0.f, 0.f, 0.f);
    vpFront_->up    = glm::vec3(0.f, 0.f, 1.f);

    vpSide_->eye   = glm::vec3(-512.f, 0.f, 0.f);
    vpSide_->target= glm::vec3(0.f, 0.f, 0.f);
    vpSide_->up    = glm::vec3(0.f, 0.f, 1.f);

    return true;
}

void App::Shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    if (glContext_) SDL_GL_DeleteContext(glContext_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void App::setEditorMode(EditorMode m) {
    editorMode_ = m;  // map state is retained across mode toggles
}

void App::ProcessInput() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (e.type == SDL_QUIT) running_ = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)
            running_ = false;
    }

    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    const float moveSpeed = 4.f;
    const float rotSpeed = 1.5f;

    // WASD + RMB fly in 3D view
    int mx, my;
    Uint32 buttons = SDL_GetMouseState(&mx, &my);
    bool rmb = buttons & SDL_BUTTON(SDL_BUTTON_RIGHT);

    if (rmb && ImGui::GetIO().WantCaptureMouse == false) {
        // mouse look
        int relx, rely;
        SDL_GetRelativeMouseState(&relx, &rely);
        vp3D_->yaw   += relx * rotSpeed * 0.1f;
        vp3D_->pitch += rely * rotSpeed * 0.1f;
        vp3D_->pitch = std::clamp(vp3D_->pitch, -89.f, 89.f);

        glm::vec3 forward(
            cosf(glm::radians(vp3D_->yaw)) * cosf(glm::radians(vp3D_->pitch)),
            sinf(glm::radians(vp3D_->yaw)) * cosf(glm::radians(vp3D_->pitch)),
            sinf(glm::radians(vp3D_->pitch)));
        glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.f, 0.f, 1.f)));
        glm::vec3 up = glm::cross(right, forward);

        if (keys[SDL_SCANCODE_W]) vp3D_->eye += forward * moveSpeed;
        if (keys[SDL_SCANCODE_S]) vp3D_->eye -= forward * moveSpeed;
        if (keys[SDL_SCANCODE_A]) vp3D_->eye -= right * moveSpeed;
        if (keys[SDL_SCANCODE_D]) vp3D_->eye += right * moveSpeed;
        if (keys[SDL_SCANCODE_R]) vp3D_->eye += up * moveSpeed;
        if (keys[SDL_SCANCODE_F]) vp3D_->eye -= up * moveSpeed;
        vp3D_->target = vp3D_->eye + forward;
    } else {
        SDL_SetRelativeMouseMode(SDL_FALSE);
    }
}

void App::RenderTopBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Map", "Ctrl+N")) {}
            if (ImGui::MenuItem("Open...", "Ctrl+O")) { openFileDialog_ = true; }
            if (ImGui::MenuItem("Save", "Ctrl+S")) {}
            if (ImGui::MenuItem("Save As...")) { openFileDialog_ = true; }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) running_ = false;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z")) {}
            if (ImGui::MenuItem("Redo", "Ctrl+Y")) {}
            ImGui::Separator();
            if (ImGui::MenuItem("Block Tool", "1")) {}
            if (ImGui::MenuItem("Clipping Tool", "2")) {}
            if (ImGui::MenuItem("Vertex Tool (Advanced)", "3")) {}
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Grid", nullptr, &showGrid_);
            ImGui::MenuItem("Axes", nullptr, &showAxes_);
            ImGui::Separator();
            if (ImGui::MenuItem("Textured")) {}
            if (ImGui::MenuItem("Shaded")) {}
            if (ImGui::MenuItem("Wireframe")) {}
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Mode")) {
            bool beginner = (editorMode_ == EditorMode::Beginner);
            bool advanced = (editorMode_ == EditorMode::Advanced);
            if (ImGui::MenuItem("Beginner", nullptr, &beginner)) setEditorMode(EditorMode::Beginner);
            if (ImGui::MenuItem("Advanced", nullptr, &advanced)) setEditorMode(EditorMode::Advanced);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

void App::RenderToolPalette() {
    ImGui::Begin("Tools");
    ImGui::Text("Tool Palette");
    ImGui::Separator();

    if (ImGui::Button("Selection", ImVec2(-1, 28))) {}
    if (ImGui::Button("Block Tool", ImVec2(-1, 28))) {}
    if (ImGui::Button("Clipping Tool", ImVec2(-1, 28))) {}
    if (editorMode_ == EditorMode::Advanced) {
        if (ImGui::Button("Vertex Manipulation", ImVec2(-1, 28))) {}
    } else {
        ImGui::BeginDisabled();
        ImGui::Button("Vertex Manipulation (Advanced)", ImVec2(-1, 28));
        ImGui::EndDisabled();
    }
    ImGui::Separator();

    ImGui::Text("Grid Snap");
    int snap = 16;
    ImGui::SliderInt("##snap", &snap, 1, 64);
    ImGui::Separator();

    ImGui::Text("Beginner Palette");
    if (ImGui::Button("Wall", ImVec2(-1, 24))) {}
    if (ImGui::Button("Cube", ImVec2(-1, 24))) {}
    if (ImGui::Button("Button", ImVec2(-1, 24))) {}
    if (ImGui::Button("Faith Plate", ImVec2(-1, 24))) {}
    if (ImGui::Button("Laser", ImVec2(-1, 24))) {}
    if (ImGui::Button("Funnel", ImVec2(-1, 24))) {}
    if (ImGui::Button("Light Bridge", ImVec2(-1, 24))) {}
    if (ImGui::Button("Exit Door", ImVec2(-1, 24))) {}
    ImGui::End();
}

void App::RenderRightSidebar() {
    ImGui::Begin("Sidebar");

    ImGui::Text("Textures");
    ImGui::Separator();
    ImGui::Text("(texture browser - Milestone 3)");
    ImGui::Spacing();

    ImGui::Text("VisGroups");
    ImGui::Separator();
    ImGui::Text("(visgroups - Milestone 2)");
    ImGui::Spacing();

    ImGui::Text("Properties");
    ImGui::Separator();
    ImGui::Text("Editor Mode:");
    const char* modeName = (editorMode_ == EditorMode::Beginner) ? "Beginner" : "Advanced";
    ImGui::Text("%s", modeName);
    if (ImGui::Button("Toggle Mode")) {
        setEditorMode(editorMode_ == EditorMode::Beginner ? EditorMode::Advanced : EditorMode::Beginner);
    }

    ImGui::End();
}

void App::RenderViewports() {
    // Top-level dockspace occupying the central area
    static bool dockspaceOpen = true;
    ImGuiWindowFlags dockspace_flags = ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_NoTitleBar |
                                       ImGuiWindowFlags_NoCollapse |
                                       ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus |
                                       ImGuiWindowFlags_NoNavFocus |
                                       ImGuiWindowFlags_NoBackground;

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin("DockSpace", &dockspaceOpen, dockspace_flags);
    ImGui::PopStyleVar(3);

    ImGuiID dock_id = ImGui::GetID("MyDockSpace");
    ImGui::DockSpace(dock_id, ImVec2(0.f, 0.f), ImGuiDockNodeFlags_PassthruCentralNode);

    // 3D Perspective - Top Left
    ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
    vp3D_->RenderUI();

    // Top X/Y - Top Right
    ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
    vpTop_->RenderUI();

    // Front Y/Z - Bottom Left
    ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
    vpFront_->RenderUI();

    // Side X/Z - Bottom Right
    ImGui::SetNextWindowDockID(dock_id, ImGuiCond_FirstUseEver);
    vpSide_->RenderUI();

    ImGui::End();
}

void App::RenderStatusBar() {
    ImGui::SetNextWindowPos(ImVec2(0, ImGui::GetIO().DisplaySize.y - 22), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x, 22), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.f, 2.f));
    ImGui::Begin("StatusBar", nullptr, flags);
    const char* modeName = (editorMode_ == EditorMode::Beginner) ? "BEGINNER" : "ADVANCED";
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.f), "Mode: %s   |   Map: (unsaved)   |   FPS: %.1f",
                       modeName, ImGui::GetIO().Framerate);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void App::Run() {
    while (running_) {
        ProcessInput();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        RenderTopBar();
        RenderViewports();
        RenderToolPalette();
        RenderRightSidebar();
        RenderStatusBar();

        // File dialog stub
        if (openFileDialog_) {
            ImGui::OpenPopup("Open VMF");
        }
        if (ImGui::BeginPopupModal("Open VMF", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("VMF file dialog (Win32 native dialogs - Milestone 2)");
            ImGui::InputText("Path", openPath_, IM_ARRAYSIZE(openPath_));
            if (ImGui::Button("Open")) { openFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { openFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }

        ImGui::Render();
        glViewport(0, 0, (int)ImGui::GetIO().DisplaySize.x, (int)ImGui::GetIO().DisplaySize.y);
        glClearColor(0.118f, 0.118f, 0.118f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            SDL_Window* backup = SDL_GL_GetCurrentWindow();
            SDL_GLContext backup_ctx = SDL_GL_GetCurrentContext();
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
            SDL_GL_MakeCurrent(backup, backup_ctx);
        }

        SDL_GL_SwapWindow(window_);
    }
}

bool App::LoadVMF(const std::string& path) {
    (void)path;
    // Milestone 2: kvpp-based lossless VMF read
    return false;
}

bool App::SaveVMF(const std::string& path) {
    (void)path;
    // Milestone 2: kvpp-based lossless VMF write
    return false;
}
