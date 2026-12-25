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
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#endif

App::App() {}

App::~App() { Shutdown(); }

bool App::Init() {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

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

    fprintf(stderr, "OpenGL %s\n", glGetString ? (const char*)glGetString(0x1F02) : "unknown");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    ImGui::StyleColorsDark();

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
    style.WindowRounding = 0.f;
    style.ChildRounding  = 0.f;
    style.FrameRounding  = 0.f;
    style.PopupRounding  = 0.f;
    style.ScrollbarRounding = 0.f;
    style.GrabRounding   = 0.f;
    style.TabRounding    = 0.f;
    style.WindowBorderSize = 1.f;
    style.ChildBorderSize  = 1.f;
    style.PopupBorderSize  = 1.f;
    style.WindowPadding    = ImVec2(4.f, 4.f);
    style.FramePadding     = ImVec2(4.f, 4.f);
    style.ItemSpacing      = ImVec2(4.f, 4.f);

    ImGui_ImplSDL2_InitForOpenGL(window_, glContext_);
    ImGui_ImplOpenGL3_Init("#version 330");

    vp3D_   = std::make_unique<Viewport>(Viewport::Type::Perspective3D, "3D Perspective");
    vpTop_  = std::make_unique<Viewport>(Viewport::Type::TopXY,         "Top X/Y");
    vpFront_= std::make_unique<Viewport>(Viewport::Type::FrontYZ,       "Front Y/Z");
    vpSide_ = std::make_unique<Viewport>(Viewport::Type::SideXZ,        "Side X/Z");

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

void App::setActiveTool(ToolType t) {
    activeTool_ = t;
    blockTool_.active = false;  // cancel in-progress block on tool change
}

void App::ProcessInput() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (e.type == SDL_QUIT) running_ = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)
            running_ = false;

        // Keyboard shortcuts (only when ImGui isn't capturing)
        if (e.type == SDL_KEYDOWN && !ImGui::GetIO().WantCaptureKeyboard) {
            const SDL_Keysym& k = e.key.keysym;
            bool ctrl = (k.mod & KMOD_CTRL) != 0;
            if (ctrl && k.sym == SDLK_z) {
                if (e.key.repeat == 0) {
                    if (undoStack_.CanUndo()) undoStack_.Undo();
                }
            } else if (ctrl && k.sym == SDLK_y) {
                if (e.key.repeat == 0) {
                    if (undoStack_.CanRedo()) undoStack_.Redo();
                }
            } else if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) {
                if (activeTool_ == ToolType::Block && blockTool_.active) {
                    CommitBlockBrush();
                }
            } else if (k.sym == SDLK_ESCAPE) {
                blockTool_.active = false;
            }
        }
    }

    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    const float moveSpeed = 4.f;
    const float rotSpeed = 1.5f;

    int mx, my;
    Uint32 buttons = SDL_GetMouseState(&mx, &my);
    bool rmb = buttons & SDL_BUTTON(SDL_BUTTON_RIGHT);

    // Block tool: drag in 2D orthographic viewports
    if (activeTool_ == ToolType::Block) {
        if (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) {
            if (!ImGui::GetIO().WantCaptureMouse) {
                // Determine which viewport the mouse is over
                Viewport* hovered = nullptr;
                if (ImGui::IsMouseHoveringRect(vpTop_->fboTexture() ? ImVec2(0,0) : ImVec2(0,0), ImVec2(0,0))) {}
                // We'll handle block drag in the viewport UI render phase using ImGui mouse data
            }
        }
    }

    // WASD + RMB fly in 3D view
    if (rmb && ImGui::GetIO().WantCaptureMouse == false) {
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
            if (ImGui::MenuItem("New Map", "Ctrl+N")) { brushes_.clear(); selection_.Clear(); nextBrushId_ = 1; }
            if (ImGui::MenuItem("Open...", "Ctrl+O")) { ShowOpenDialog(); }
            if (ImGui::MenuItem("Save", "Ctrl+S")) { ShowSaveDialog(); }
            if (ImGui::MenuItem("Save As...")) { ShowSaveDialog(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) running_ = false;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            bool canUndo = undoStack_.CanUndo();
            bool canRedo = undoStack_.CanRedo();
            if (ImGui::MenuItem("Undo", "Ctrl+Z", nullptr, canUndo)) { undoStack_.Undo(); }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", nullptr, canRedo)) { undoStack_.Redo(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Selection Tool", "1")) { setActiveTool(ToolType::Selection); }
            if (ImGui::MenuItem("Block Tool", "2")) { setActiveTool(ToolType::Block); }
            if (ImGui::MenuItem("Clipping Tool", "3")) { setActiveTool(ToolType::Clip); }
            if (editorMode_ == EditorMode::Advanced) {
                if (ImGui::MenuItem("Vertex Tool", "4")) { setActiveTool(ToolType::Vertex); }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Grid", nullptr, &showGrid_);
            ImGui::MenuItem("Axes", nullptr, &showAxes_);
            ImGui::Separator();
            ImGui::MenuItem("Textured", nullptr, nullptr);
            ImGui::MenuItem("Shaded", nullptr, nullptr);
            ImGui::MenuItem("Wireframe", nullptr, &showWireframe_);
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

    const char* toolLabels[] = { "Selection", "Block Tool", "Clipping Tool", "Vertex Tool" };
    for (int i = 0; i < 4; ++i) {
        ToolType t = (ToolType)i;
        bool advancedOnly = (t == ToolType::Vertex);
        if (advancedOnly && editorMode_ == EditorMode::Beginner) {
            ImGui::BeginDisabled();
        }
        bool selected = (activeTool_ == t);
        if (ImGui::Selectable(toolLabels[i], &selected)) {
            setActiveTool(t);
        }
        if (selected) ImGui::SetItemDefaultFocus();
        if (advancedOnly && editorMode_ == EditorMode::Beginner) {
            ImGui::EndDisabled();
        }
    }
    ImGui::Separator();

    // Block tool controls
    if (activeTool_ == ToolType::Block) {
        ImGui::Text("Block Tool: drag in 2D view, Enter to create");
        ImGui::Text("Height: 128 units");
        if (blockTool_.active) {
            ImGui::TextColored(ImVec4(0.f, 0.8f, 0.f, 1.f), "Drag in progress...");
        }
    }

    ImGui::Separator();
    ImGui::Text("Grid Snap");
    static int snap = 16;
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
    ImGui::TextWrapped("(texture browser - Milestone 3)");
    ImGui::Spacing();

    ImGui::Text("VisGroups");
    ImGui::Separator();
    ImGui::TextWrapped("(visgroups - Milestone 2)");
    ImGui::Spacing();

    ImGui::Text("Properties");
    ImGui::Separator();
    ImGui::Text("Editor Mode:");
    const char* modeName = (editorMode_ == EditorMode::Beginner) ? "Beginner" : "Advanced";
    ImGui::Text("%s", modeName);
    if (ImGui::Button("Toggle Mode")) {
        setEditorMode(editorMode_ == EditorMode::Beginner ? EditorMode::Advanced : EditorMode::Beginner);
    }

    ImGui::Spacing();
    ImGui::Text("Selection: %zu brush(es)", selection_.Count());
    ImGui::Text("Brushes: %zu", brushes_.size());
    ImGui::Text("Undo: %s", undoStack_.UndoName().empty() ? "-" : undoStack_.UndoName().c_str());
    ImGui::Text("Redo: %s", undoStack_.RedoName().empty() ? "-" : undoStack_.RedoName().c_str());

    ImGui::End();
}

void App::RenderBrushInViewport(Brush& brush, Viewport& vp) {
    // Compute brush bounds for visualization
    AABB box = brush.ComputeBounds();
    if (box.IsEmpty()) return;

    auto corners = box.Corners();

    // Draw brush edges as wireframe
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    glColor3f(0.6f, 0.6f, 0.6f);
    // Box edges (12 edges)
    int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},  // bottom
        {4,5},{5,6},{6,7},{7,4},  // top
        {0,4},{1,5},{2,6},{3,7},  // vertical
    };
    for (auto& e : edges) {
        glVertex3fv(glm::value_ptr(corners[e[0]]));
        glVertex3fv(glm::value_ptr(corners[e[1]]));
    }
    glEnd();
}

void App::RenderViewports() {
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

    // --- Block tool drag feedback: draw the drag rectangle in the hovered 2D viewport ---
    if (activeTool_ == ToolType::Block && blockTool_.active) {
        // We draw into each 2D viewport's FBO. Simplified: draw in all viewports.
        // Rebind to the viewport FBO and draw the drag box.
        glLineWidth(2.f);
        glColor3f(0.f, 0.8f, 0.f);
        glBegin(GL_LINE_LOOP);
        glVertex3f(blockTool_.dragStart.x, blockTool_.dragStart.y, 0.f);
        glVertex3f(blockTool_.dragEnd.x, blockTool_.dragStart.y, 0.f);
        glVertex3f(blockTool_.dragEnd.x, blockTool_.dragEnd.y, 0.f);
        glVertex3f(blockTool_.dragStart.x, blockTool_.dragEnd.y, 0.f);
        glEnd();
    }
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
    const char* toolName = "";
    switch (activeTool_) {
        case ToolType::Selection: toolName = "Selection"; break;
        case ToolType::Block: toolName = "Block Tool"; break;
        case ToolType::Clip: toolName = "Clipping Tool"; break;
        case ToolType::Vertex: toolName = "Vertex Tool"; break;
    }
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.f),
                       "Mode: %s   |   Tool: %s   |   Brushes: %zu   |   FPS: %.1f",
                       modeName, toolName, brushes_.size(), ImGui::GetIO().Framerate);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void App::ShowOpenDialog() {
#ifdef _WIN32
    OPENFILENAME ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "VMF Files (*.vmf)\0*.vmf\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath_;
    ofn.nMaxFile = sizeof(filePath_);
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        LoadVMF(filePath_);
    }
#else
    openFileDialog_ = true;
    ImGui::OpenPopup("Open VMF");
#endif
}

void App::ShowSaveDialog() {
#ifdef _WIN32
    OPENFILENAME ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "VMF Files (*.vmf)\0*.vmf\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath_;
    ofn.nMaxFile = sizeof(filePath_);
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (GetSaveFileNameA(&ofn)) {
        SaveVMF(filePath_);
    }
#else
    saveFileDialog_ = true;
    ImGui::OpenPopup("Save VMF");
#endif
}

void App::CommitBlockBrush() {
    if (!blockTool_.active) return;

    // Compute the brush bounds from the drag rectangle
    glm::vec3 minP = glm::min(blockTool_.dragStart, blockTool_.dragEnd);
    glm::vec3 maxP = glm::max(blockTool_.dragStart, blockTool_.dragEnd);

    // Ensure non-zero size
    if (glm::all(glm::epsilonEqual(minP, maxP, 0.01f))) {
        blockTool_.active = false;
        return;
    }

    Brush brush(nextBrushId_++);

    // 6 planes forming an AABB (normals point inward)
    // X min: normal = (-1,0,0), solid is x >= min => -x + min <= 0 => normal=(-1,0,0), dist = min.x
    // Actually plane: normal·p = dist, solid side is normal·p <= dist (normal points inward)
    // For x-min face: inward normal points in +X direction: (1,0,0), solid is x >= min => x - min >= 0 => -x + min <= 0
    // So: normal = (-1,0,0), dist = -min.x  => -x <= -min.x => x >= min.x ✓
    brush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    brush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    brush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    brush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));

    for (int i = 0; i < 6; ++i) brush.faceTextures.push_back("tools/toolstrigger");

    // Push undo command
    auto brushCopy = brush;
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>,
        std::function<void()>>>(
        [this, brush = std::move(brush)]() mutable {
            brushes_.push_back(std::move(brush));
            selection_.Clear();
            selection_.Select(brushes_.back().id);
        },
        [this, brushId = brushCopy.id]() {
            for (auto it = brushes_.begin(); it != brushes_.end(); ++it) {
                if (it->id == brushId) { brushes_.erase(it); break; }
            }
            selection_.Clear();
        },
        "Create Block Brush"));

    blockTool_.active = false;
}

bool App::LoadVMF(const std::filesystem::path& path) {
    KVDocument doc;
    if (!::LoadVMF(path, doc)) return false;

    brushes_.clear();
    selection_.Clear();
    nextBrushId_ = 1;

    // Find the "world" root element
    const KVElement* world = nullptr;
    for (const auto& elem : doc.root) {
        if (elem.key == "world") { world = &elem; break; }
    }
    if (!world) return true;

    uint32_t id = 1;
    for (const auto& solid : FindChildren(*world, "solid")) {
        Brush brush(id++);
        // Read sides
        for (const auto& side : FindChildren(*solid, "side")) {
            brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), 0.f));  // placeholder
            brush.faceTextures.push_back("tools/toolstrigger");
        }
        if (!brush.planes.empty()) {
            brush.id = id - 1;
            brushes_.push_back(std::move(brush));
        }
    }

    // Read entities
    for (const auto& ent : FindChildren(*world, "entity")) {
        (void)ent;
    }

    return true;
}

bool App::SaveVMF(const std::filesystem::path& path) {
    KVDocument doc;

    KVElement worldElem("world", "");
    worldElem.children.emplace_back("mapversion", "100");
    worldElem.children.emplace_back("worldlight", "0");
    worldElem.children.emplace_back("skybox", "sky_dust/01");
    worldElem.children.emplace_back("clipnode", "0");

    for (const auto& brush : brushes_) {
        KVElement solid("solid", "");
        solid.children.emplace_back("id", std::to_string(brush.id));

        // Compute bounds for sides
        AABB box = brush.ComputeBounds();
        if (box.IsEmpty()) continue;

        auto corners = box.Corners();
        // Generate 6 sides from AABB
        struct SideDef { glm::vec3 p1, p2, p3; std::string tex; };
        SideDef sides[6] = {
            { {box.min.x, box.min.y, box.min.z}, {box.max.x, box.min.y, box.min.z}, {box.max.x, box.max.y, box.min.z}, "tools/toolstrigger" },  // bottom
            { {box.max.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.max.z}, {box.min.x, box.min.y, box.max.z}, "tools/toolstrigger" },  // top
            { {box.min.x, box.min.y, box.min.z}, {box.min.x, box.max.y, box.min.z}, {box.min.x, box.max.y, box.max.z}, "tools/toolstrigger" },  // left
            { {box.max.x, box.max.y, box.min.z}, {box.max.x, box.min.y, box.min.z}, {box.max.x, box.min.y, box.max.z}, "tools/toolstrigger" },  // right
            { {box.min.x, box.min.y, box.max.z}, {box.max.x, box.min.y, box.max.z}, {box.max.x, box.min.y, box.min.z}, "tools/toolstrigger" },  // front
            { {box.max.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.min.z}, "tools/toolstrigger" },  // back
        };

        int sideIdx = 0;
        for (const auto& sd : sides) {
            Plane pl = Plane::FromPoints(sd.p1, sd.p2, sd.p3);
            // Plane as 3 points in VMF format: "(x y z) (x y z) (x y z)"
            char planeBuf[256];
            snprintf(planeBuf, sizeof(planeBuf), "(%.3f %.3f %.3f) (%.3f %.3f %.3f) (%.3f %.3f %.3f)",
                     sd.p1.x, sd.p1.y, sd.p1.z,
                     sd.p2.x, sd.p2.y, sd.p2.z,
                     sd.p3.x, sd.p3.y, sd.p3.z);
            KVElement side("side", planeBuf);
            side.children.emplace_back("id", std::to_string(sideIdx++));
            side.children.emplace_back("plane", planeBuf);
            side.children.emplace_back("material", sd.tex);
            side.children.emplace_back("uaxis", "[1 0 0 0]");
            side.children.emplace_back("vaxis", "[0 1 0 0]");
            side.children.emplace_back("rotation", "0");
            side.children.emplace_back("lightmapscale", "16");
            side.children.emplace_back("smoothing", "0");
            solid.children.push_back(std::move(side));
        }

        worldElem.children.push_back(std::move(solid));
    }

    doc.root.push_back(std::move(worldElem));

    return ::SaveVMF(path, doc);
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

        // File dialogs
        if (openFileDialog_) {
            ImGui::OpenPopup("Open VMF");
        }
        if (ImGui::BeginPopupModal("Open VMF", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("VMF file path (Win32 native dialog on Windows):");
            ImGui::InputText("Path", filePath_, IM_ARRAYSIZE(filePath_));
            if (ImGui::Button("Open")) { LoadVMF(filePath_); openFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { openFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        if (saveFileDialog_) {
            ImGui::OpenPopup("Save VMF");
        }
        if (ImGui::BeginPopupModal("Save VMF", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("VMF file path:");
            ImGui::InputText("Path", filePath_, IM_ARRAYSIZE(filePath_));
            if (ImGui::Button("Save")) { SaveVMF(filePath_); saveFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { saveFileDialog_ = false; ImGui::CloseCurrentPopup(); }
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
