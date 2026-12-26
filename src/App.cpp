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
#include <cmath>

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

    AutoDetectPortal2();
    if (!portal2Dir_.empty()) {
        LoadFGD();
        LoadTextures();
    }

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
    editorMode_ = m;
}

void App::setActiveTool(ToolType t) {
    activeTool_ = t;
    blockTool_.active = false;
}

void App::AutoDetectPortal2() {
    auto p = SteamDetection::DetectPortal2();
    if (p) {
        portal2Dir_ = *p;
        fprintf(stderr, "Portal 2 detected at: %s\n", portal2Dir_.string().c_str());
    } else {
        fprintf(stderr, "Portal 2 not auto-detected. Set path manually.\n");
    }
}

void App::LoadFGD() {
    if (portal2Dir_.empty()) return;
    // Portal 2 ships portal2.fgd next to hammer.exe in bin/. Fall back to the
    // older portal2/fgd/ location used by some SDK layouts.
    std::vector<std::filesystem::path> candidates = {
        portal2Dir_ / "bin" / "portal2.fgd",
        portal2Dir_ / "portal2" / "fgd" / "portal2.fgd",
        portal2Dir_ / "portal2.fgd",
    };
    std::filesystem::path fgdPath = candidates.front();
    for (const auto& c : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(c, ec)) { fgdPath = c; break; }
    }
    fgdDoc_ = ParseFGD(fgdPath);
    fgdLoaded_ = !fgdDoc_.entities.empty();
    fprintf(stderr, "FGD loaded: %s (%zu entities) from %s\n",
            fgdLoaded_ ? "OK" : "failed", fgdDoc_.entities.size(), fgdPath.string().c_str());
}

void App::LoadTextures() {
    if (portal2Dir_.empty()) return;
    std::filesystem::path vpkPath = SteamDetection::Pak01Path(portal2Dir_);
    if (vpkMount_.Open(vpkPath)) {
        textureList_ = vpkMount_.ListTextures("materials/");
        texturesLoaded_ = true;
        fprintf(stderr, "Textures loaded: %zu from %s\n",
                textureList_.size(), vpkPath.string().c_str());
    } else {
        fprintf(stderr, "Failed to open VPK: %s\n", vpkPath.string().c_str());
    }
}

void App::HandleCompileKey(const SDL_Keysym& key) {
    if (key.sym == SDLK_F9 && !(key.mod & KMOD_CTRL)) {
        compileDialogOpen_ = true;
    }
}

void App::ProcessInput() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (e.type == SDL_QUIT) running_ = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)
            running_ = false;

        if (e.type == SDL_KEYDOWN && !ImGui::GetIO().WantCaptureKeyboard) {
            HandleCompileKey(e.key.keysym);

            const SDL_Keysym& k = e.key.keysym;
            bool ctrl = (k.mod & KMOD_CTRL) != 0;
            if (ctrl && k.sym == SDLK_z) {
                if (e.key.repeat == 0 && undoStack_.CanUndo()) undoStack_.Undo();
            } else if (ctrl && k.sym == SDLK_y) {
                if (e.key.repeat == 0 && undoStack_.CanRedo()) undoStack_.Redo();
            } else if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) {
                if (activeTool_ == ToolType::Block && blockTool_.active) {
                    CommitBlockBrush();
                }
                if (activeTool_ == ToolType::Clip && clipTool_.active) {
                    ApplyClip();
                }
            } else if (k.sym == SDLK_ESCAPE) {
                blockTool_.active = false;
                clipTool_.active = false;
            }
        }
    }

    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    const float moveSpeed = 4.f;
    const float rotSpeed = 1.5f;

    // Transform gizmo drag (Selection tool)
    UpdateGizmoInteraction();

    // Entity link drag-to-connect (Selection tool, Beginner)
    UpdateEntityLinkInteraction();

    // Clip tool drag (Selection tool)
    UpdateClipToolInteraction();

    // Vertex manipulation drag (Selection tool, Advanced)
    UpdateVertexToolInteraction();

    int mx, my;
    Uint32 buttons = SDL_GetMouseState(&mx, &my);
    bool rmb = buttons & SDL_BUTTON(SDL_BUTTON_RIGHT);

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
            if (ImGui::MenuItem("New Map", "Ctrl+N")) { brushes_.clear(); entities_.clear(); entityIO_.Clear(); selection_.Clear(); nextBrushId_ = 1; }
            if (ImGui::MenuItem("Open...", "Ctrl+O")) { openFileDialog_ = true; }
            if (ImGui::MenuItem("Save", "Ctrl+S")) { saveFileDialog_ = true; }
            if (ImGui::MenuItem("Save As...")) { saveFileDialog_ = true; }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) running_ = false;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", nullptr, undoStack_.CanUndo())) undoStack_.Undo();
            if (ImGui::MenuItem("Redo", "Ctrl+Y", nullptr, undoStack_.CanRedo())) undoStack_.Redo();
            ImGui::Separator();
            if (ImGui::MenuItem("Selection Tool", "1")) setActiveTool(ToolType::Selection);
            if (ImGui::MenuItem("Block Tool", "2")) setActiveTool(ToolType::Block);
            if (ImGui::MenuItem("Clipping Tool", "3")) setActiveTool(ToolType::Clip);
            if (editorMode_ == EditorMode::Advanced) {
                if (ImGui::MenuItem("Vertex Tool", "4")) setActiveTool(ToolType::Vertex);
                if (ImGui::MenuItem("Entity Tool", "5")) setActiveTool(ToolType::Selection);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Grid", nullptr, &showGrid_);
            ImGui::MenuItem("Axes", nullptr, &showAxes_);
            ImGui::Separator();
            ImGui::MenuItem("Wireframe", nullptr, &showWireframe_);
            if (ImGui::MenuItem("Cordon Bounds", nullptr, &cordonEnabled_)) {}
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Assets")) {
            if (ImGui::MenuItem("Auto-detect Portal 2")) { AutoDetectPortal2(); LoadFGD(); LoadTextures(); }
            if (ImGui::MenuItem("Load FGD...")) { openFileDialog_ = true; }
            if (ImGui::MenuItem("Load Textures...")) { openFileDialog_ = true; }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Map")) {
            if (ImGui::MenuItem("Run Map", "F9")) { compileDialogOpen_ = true; }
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

    const char* toolLabels[] = { "Selection", "Block Tool", "Clipping Tool", "Vertex Tool", "Entity Tool" };
    for (int i = 0; i < 5; ++i) {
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

    if (activeTool_ == ToolType::Block) {
        ImGui::Text("Block Tool: drag in 2D view, Enter to create");
        if (blockTool_.active) {
            ImGui::TextColored(ImVec4(0.f, 0.8f, 0.f, 1.f), "Drag in progress...");
        }
    }

    if (activeTool_ == ToolType::Clip) {
        ImGui::Text("Clipping Tool: drag line in 2D view, Enter to apply");
        ImGui::SameLine();
        if (ImGui::SmallButton("Flip Side")) {
            clipTool_.keepFront = !clipTool_.keepFront;
        }
        if (clipTool_.active) {
            ImGui::TextColored(ImVec4(1.f, 0.8f, 0.f, 1.f), "Drag in progress...");
        }
        ImGui::SameLine();
        ImGui::Text("Keep: %s", clipTool_.keepFront ? "Front" : "Back");
    }

    if (activeTool_ == ToolType::Vertex) {
        ImGui::Text("Vertex Tool (Advanced): drag corner to move");
        if (editorMode_ != EditorMode::Advanced) {
            ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Switch to Advanced mode");
        }
        if (vertexTool_.dragging) {
            ImGui::TextColored(ImVec4(1.f, 0.f, 0.f, 1.f), "Vertex #%d moving...", vertexTool_.vertexIdx);
        }
    }

    ImGui::Separator();
    ImGui::Text("Grid Snap");
    if (editorMode_ == EditorMode::Beginner) {
        ImGui::Text("16 / 32 (Beginner)");
    } else {
        static int snap = 16;
        ImGui::SliderInt("##snap", &snap, 1, 64);
    }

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

void App::RenderAssetBrowser() {
    ImGui::Begin("Assets");

    ImGui::Text("Portal 2 Path:");
    if (portal2Dir_.empty()) {
        ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Not detected");
    } else {
        ImGui::Text("%s", portal2Dir_.string().c_str());
    }
    ImGui::InputText("Manual Path", manualSteamPath_, IM_ARRAYSIZE(manualSteamPath_));
    if (ImGui::Button("Detect")) { AutoDetectPortal2(); LoadFGD(); LoadTextures(); }

    ImGui::Separator();

    ImGui::Text("FGD Entities: %s", fgdLoaded_ ? "loaded" : "not loaded");
    if (ImGui::Button("Reload FGD")) { LoadFGD(); }

    ImGui::Separator();
    ImGui::Text("Entity Tool (from FGD):");
    if (fgdLoaded_) {
        static char entityFilter[64] = "";
        ImGui::InputText("Filter", entityFilter, IM_ARRAYSIZE(entityFilter));

        ImGui::BeginChild("EntityList", ImVec2(0, 150), true);
        for (const auto& ent : fgdDoc_.entities) {
            if (entityFilter[0] != '\0' && ent.classType.find(entityFilter) == std::string::npos)
                continue;
            bool selected = (selectedEntityClass_ == ent.classType);
            if (ImGui::Selectable(ent.classType.c_str(), &selected)) {
                selectedEntityClass_ = ent.classType;
            }
        }
        ImGui::EndChild();

        if (!selectedEntityClass_.empty() && ImGui::Button("Place Entity at Origin")) {
            PlaceEntityAt(glm::vec3(0.f, 0.f, 0.f), selectedEntityClass_);
        }
    } else {
        ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Load portal2.fgd first");
    }

    ImGui::Separator();

    ImGui::Text("Textures: %s", texturesLoaded_ ? "loaded" : "not loaded");
    if (ImGui::Button("Reload Textures")) { LoadTextures(); }
    ImGui::SameLine();
    ImGui::Text("(%zu textures)", textureList_.size());

    ImGui::BeginChild("TextureList", ImVec2(0, 200), true);
    static char texFilter[64] = "";
    ImGui::InputText("Filter", texFilter, IM_ARRAYSIZE(texFilter));

    for (const auto& tex : textureList_) {
        if (texFilter[0] != '\0' && tex.name.find(texFilter) == std::string::npos)
            continue;
        bool selected = (selectedTexture_ == tex.name);
        if (ImGui::Selectable(tex.name.c_str(), &selected)) {
            selectedTexture_ = tex.name;
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

void App::PlaceEntityAt(const glm::vec3& origin, const std::string& className) {
    PlacedEntity ent;
    ent.id = nextBrushId_++;  // reuse id space
    ent.className = className;
    ent.origin = origin;
    ent.targetname = className + "_" + std::to_string(ent.id);
    entities_.push_back(std::move(ent));
    uint32_t newId = entities_.back().id;
    selection_.Clear();
    selection_.Select(newId);
    selectedEntityId_ = newId;

    // Initialize keyvalues from FGD defaults (SmartEdit-friendly)
    if (const FGDEntity* fgdEnt = FindEntity(fgdDoc_, className)) {
        auto& kvs = entityKeyValues_[newId];
        kvs.emplace_back("classname", className);
        kvs.emplace_back("targetname", ent.targetname);
        kvs.emplace_back("origin",
            std::to_string((int)origin.x) + " " + std::to_string((int)origin.y) + " " +
            std::to_string((int)origin.z));
        for (const auto& f : fgdEnt->fields) {
            if (!f.defaultValue.empty()) {
                kvs.emplace_back(f.name, f.defaultValue);
            }
        }
    }

    fprintf(stderr, "Placed entity: %s at (%.1f, %.1f, %.1f)\n",
            className.c_str(), origin.x, origin.y, origin.z);
}

void App::RenderEntityLinks(Viewport& vp) {
    // Draw lines between linked entities
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    glColor3f(0.0f, 0.8f, 0.8f);  // cyan link lines

    for (const auto& link : entityIO_.links()) {
        const PlacedEntity* src = nullptr;
        const PlacedEntity* dst = nullptr;
        for (const auto& e : entities_) {
            if (e.id == link.srcEntityId) src = &e;
            if (e.id == link.dstEntityId) dst = &e;
        }
        if (src && dst) {
            glVertex3fv(glm::value_ptr(src->origin));
            glVertex3fv(glm::value_ptr(dst->origin));
        }
    }
    glEnd();
}

void App::RenderTrajectoryArcs(Viewport& vp) {
    // Render Faith Plate (trigger_catapult) trajectory arcs
    glLineWidth(1.5f);
    glBegin(GL_LINE_STRIP);
    glColor3f(1.0f, 0.7f, 0.0f);  // orange

    const int segments = 32;
    const float duration = 1.5f;
    const glm::vec3 gravity(0.f, 0.f, -600.f);

    for (const auto& ent : entities_) {
        if (ent.className != "trigger_catapult") continue;

        glm::vec3 velocity(200.f, 0.f, 300.f);  // example launch velocity
        glm::vec3 pos = ent.origin;

        for (int i = 0; i <= segments; ++i) {
            float t = duration * (float)i / (float)segments;
            glm::vec3 p = pos + velocity * t + 0.5f * gravity * t * t;
            glVertex3fv(glm::value_ptr(p));
        }
    }
    glEnd();
}

void App::RenderLaserBeams(Viewport& vp) {
    // Render laser beams from env_laser entities
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    glColor3f(1.0f, 0.0f, 0.0f);  // red laser

    for (const auto& ent : entities_) {
        if (ent.className != "env_laser") continue;
        // Laser points along +X by default
        glm::vec3 end = ent.origin + glm::vec3(512.f, 0.f, 0.f);
        glVertex3fv(glm::value_ptr(ent.origin));
        glVertex3fv(glm::value_ptr(end));
    }
    glEnd();
}

void App::RenderFunnelBridgePreviews(Viewport& vp) {
    // Render funnel (prop_survival_funnel) and light_bridge previews
    glLineWidth(1.0f);

    for (const auto& ent : entities_) {
        if (ent.className == "prop_survival_funnel") {
            // Funnel: cone shape
            glColor3f(0.0f, 0.8f, 1.0f);
            glBegin(GL_LINE_LOOP);
            const int segments = 16;
            float radius = 64.f;
            for (int i = 0; i <= segments; ++i) {
                float angle = 2.f * 3.14159f * (float)i / (float)segments;
                glm::vec3 p = ent.origin + glm::vec3(
                    cosf(angle) * radius, sinf(angle) * radius, 0.f);
                glVertex3fv(glm::value_ptr(p));
            }
            glEnd();
        } else if (ent.className == "light_bridge") {
            // Light bridge: horizontal plane
            glColor3f(0.2f, 0.6f, 1.0f);
            glBegin(GL_LINE_LOOP);
            glVertex3fv(glm::value_ptr(ent.origin + glm::vec3(-64.f, -8.f, 0.f)));
            glVertex3fv(glm::value_ptr(ent.origin + glm::vec3(64.f, -8.f, 0.f)));
            glVertex3fv(glm::value_ptr(ent.origin + glm::vec3(64.f, 8.f, 0.f)));
            glVertex3fv(glm::value_ptr(ent.origin + glm::vec3(-64.f, 8.f, 0.f)));
            glEnd();
        }
    }
}

void App::RenderCordonBounds(Viewport& vp) {
    if (!cordonEnabled_) return;

    glLineWidth(1.5f);
    glColor3f(1.0f, 1.0f, 0.0f);  // yellow cordon
    glBegin(GL_LINE_LOOP);
    // Draw as a box in the viewport's plane
    glVertex3f(cordonMin.x, cordonMin.y, cordonMin.z);
    glVertex3f(cordonMax.x, cordonMin.y, cordonMin.z);
    glVertex3f(cordonMax.x, cordonMax.y, cordonMin.z);
    glVertex3f(cordonMin.x, cordonMax.y, cordonMin.z);
    glEnd();

    glBegin(GL_LINES);
    glVertex3f(cordonMin.x, cordonMin.y, cordonMin.z);
    glVertex3f(cordonMin.x, cordonMin.y, cordonMax.z);
    glVertex3f(cordonMax.x, cordonMin.y, cordonMin.z);
    glVertex3f(cordonMax.x, cordonMin.y, cordonMax.z);
    glVertex3f(cordonMax.x, cordonMax.y, cordonMin.z);
    glVertex3f(cordonMax.x, cordonMax.y, cordonMax.z);
    glVertex3f(cordonMin.x, cordonMax.y, cordonMin.z);
    glVertex3f(cordonMin.x, cordonMax.y, cordonMax.z);
    glEnd();
}

void App::RenderPointfileLeaks(Viewport& vp) {
    if (pointfile_.empty()) return;

    glLineWidth(2.0f);
    glColor3f(1.0f, 0.0f, 0.0f);  // red leak lines

    for (const auto& path : pointfile_.paths) {
        if (path.points.size() < 2) continue;
        glBegin(GL_LINE_STRIP);
        for (const auto& pt : path.points) {
            glVertex3fv(glm::value_ptr(pt));
        }
        glEnd();

        // Draw endpoints as markers
        glPointSize(5.f);
        glBegin(GL_POINTS);
        glColor3f(1.0f, 0.5f, 0.0f);
        glVertex3fv(glm::value_ptr(path.points.front()));
        glVertex3fv(glm::value_ptr(path.points.back()));
        glEnd();
    }
    glPointSize(1.f);
}

glm::vec3 App::GizmoAxisDir(App::GizmoAxis axis) {
    switch (axis) {
        case GizmoAxis::X: return glm::vec3(1.f, 0.f, 0.f);
        case GizmoAxis::Y: return glm::vec3(0.f, 1.f, 0.f);
        case GizmoAxis::Z: return glm::vec3(0.f, 0.f, 1.f);
        default: return glm::vec3(0.f);
    }
}

// Project a world-space point to ImGui display-space pixels using the
// viewport's view/projection matrices.
glm::vec2 App::ProjectToScreen(const glm::vec3& world, const Viewport& vp) const {
    glm::vec4 clip = vp.GetProjMatrix() * vp.GetViewMatrix() * glm::vec4(world, 1.f);
    if (clip.w == 0.f) return glm::vec2(-1e6f, -1e6f);
    glm::vec3 ndc = glm::vec3(clip) / clip.w;
    const ImGuiIO& io = ImGui::GetIO();
    float x = (ndc.x * 0.5f + 0.5f) * io.DisplaySize.x;
    float y = (1.f - (ndc.y * 0.5f + 0.5f)) * io.DisplaySize.y;
    return glm::vec2(x, y);
}

// 2D point-to-segment distance (screen space). Returns true if within threshold,
// with outT set to the closest-point parameter along the segment [0..1].
bool App::ScreenPointToAxisDistance(const glm::vec2& p0, const glm::vec2& p1,
                                    const glm::vec2& mouse, float threshold,
                                    float& outT) const {
    glm::vec2 d = p1 - p0;
    float len2 = glm::dot(d, d);
    if (len2 == 0.f) { outT = 0.f; return glm::length(mouse - p0) <= threshold; }
    outT = glm::clamp(glm::dot(mouse - p0, d) / len2, 0.f, 1.f);
    glm::vec2 closest = p0 + d * outT;
    return glm::length(mouse - closest) <= threshold;
}

void App::RenderTransformGizmo(Viewport& vp) {
    // Determine gizmo origin: current dragged position if dragging, else target origin
    glm::vec3 origin = gizmo_.origin;
    if (gizmo_.dragging && gizmo_.active != GizmoAxis::None)
        origin = gizmo_.origin + gizmo_.offset;

    const float axisLen = 64.f;
    const int arrowSegs = 8;
    const float arrowHead = 8.f;

    // Save matrix state, switch to screen-space ortho
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    const ImGuiIO& io = ImGui::GetIO();
    glOrtho(0.0, io.DisplaySize.x, io.DisplaySize.y, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glLineWidth(3.f);

    // Draw axes as screen-space lines
    glm::vec2 sOrigin = ProjectToScreen(origin, vp);
    bool drewAny = false;
    for (int i = 0; i < 3; ++i) {
        GizmoAxis axis = static_cast<GizmoAxis>(i + 1);
        glm::vec3 dir = GizmoAxisDir(axis);
        glm::vec2 sEnd = ProjectToScreen(origin + dir * axisLen, vp);
        if (sOrigin.x < -1e5f || sEnd.x < -1e5f) continue; // behind camera

        glm::vec3 color = (gizmo_.active == axis) ? glm::vec3(1.f) : glm::vec3(0.4f);
        switch (axis) {
            case GizmoAxis::X: color = (gizmo_.active == axis) ? glm::vec3(1.f, 0.6f, 0.f) : glm::vec3(1.f, 0.f, 0.f); break;
            case GizmoAxis::Y: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 1.f, 0.f) : glm::vec3(0.f, 1.f, 0.f); break;
            case GizmoAxis::Z: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 0.6f, 1.f) : glm::vec3(0.f, 0.f, 1.f); break;
            default: break;
        }
        glColor3f(color.x, color.y, color.z);
        glBegin(GL_LINES);
        glVertex2f(sOrigin.x, sOrigin.y);
        glVertex2f(sEnd.x, sEnd.y);
        glEnd();
        drewAny = true;
    }

    // Draw origin marker
    glPointSize(6.f);
    glColor3f(1.f, 1.f, 1.f);
    glBegin(GL_POINTS);
    glVertex2f(sOrigin.x, sOrigin.y);
    glEnd();
    glPointSize(1.f);

    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    (void)drewAny;
}

bool App::UpdateGizmoInteraction() {
    if (activeTool_ != ToolType::Selection) {
        gizmo_.dragging = false;
        gizmo_.active = GizmoAxis::None;
        return false;
    }
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return false;

    // Determine the single selected target (brush or entity)
    glm::vec3 targetOrigin;
    bool haveTarget = false;
    bool isBrush = false;
    uint32_t targetId = 0;

    const auto& sel = selection_.GetSelected();
    if (sel.size() == 1) {
        uint32_t id = *sel.begin();
        for (const auto& b : brushes_) {
            if (b.id == id) {
                AABB box = b.ComputeBounds();
                if (!box.IsEmpty()) { targetOrigin = box.Center(); haveTarget = true; isBrush = true; targetId = id; }
                break;
            }
        }
        if (!haveTarget) {
            for (const auto& e : entities_) {
                if (e.id == id) { targetOrigin = e.origin; haveTarget = true; isBrush = false; targetId = id; break; }
            }
        }
    }

    if (!haveTarget) {
        gizmo_.dragging = false;
        gizmo_.active = GizmoAxis::None;
        return false;
    }

    // (Re)initialize gizmo when target changes
    if (!gizmo_.dragging && gizmo_.targetId != targetId) {
        gizmo_ = GizmoState();
        gizmo_.targetId = targetId;
        gizmo_.isBrush = isBrush;
        gizmo_.origin = targetOrigin;
    }

    Viewport* vp = vp3D_.get();
    const float axisLen = 64.f;
    glm::vec3 axes[3] = { {axisLen,0,0}, {0,axisLen,0}, {0,0,axisLen} };

    glm::vec2 sOrigin = ProjectToScreen(targetOrigin, *vp);

    // Detect hover over an axis
    GizmoAxis hover = GizmoAxis::None;
    const float threshold = 14.f;
    for (int i = 0; i < 3; ++i) {
        glm::vec2 sEnd = ProjectToScreen(targetOrigin + axes[i], *vp);
        if (sOrigin.x < -1e5f || sEnd.x < -1e5f) continue;
        float t = 0.f;
        if (ScreenPointToAxisDistance(sOrigin, sEnd, glm::vec2(io.MousePos.x, io.MousePos.y), threshold, t)) {
            hover = static_cast<GizmoAxis>(i + 1);
        }
    }

    // Start / continue drag
    if (io.MouseDown[0]) {
        if (!gizmo_.dragging && hover != GizmoAxis::None) {
            gizmo_.dragging = true;
            gizmo_.active = hover;
            gizmo_.dragStartScreen = glm::vec2(io.MousePos.x, io.MousePos.y);
            gizmo_.offset = glm::vec3(0.f);
        }
    } else {
        gizmo_.dragging = false;
        gizmo_.active = GizmoAxis::None;
    }

    // Apply translation while dragging
    if (gizmo_.dragging && gizmo_.active != GizmoAxis::None) {
        glm::vec2 delta = glm::vec2(io.MousePos.x, io.MousePos.y) - gizmo_.dragStartScreen;
        glm::vec3 dir = GizmoAxisDir(gizmo_.active);
        glm::vec2 sEnd = ProjectToScreen(targetOrigin + dir * axisLen, *vp);
        if (sOrigin.x < -1e5f || sEnd.x < -1e5f) return true;
        glm::vec2 axisDir2D = glm::normalize(sEnd - sOrigin);
        float dist = glm::dot(delta, axisDir2D);
        float screenLen = glm::length(sEnd - sOrigin);
        float scale = (screenLen > 0.f) ? (axisLen / screenLen) : 1.f;
        gizmo_.offset = dir * (dist * scale);

        glm::vec3 curPos = gizmo_.origin + gizmo_.offset;
        if (isBrush) {
            for (auto& b : brushes_) {
                if (b.id == targetId) {
                    AABB box = b.ComputeBounds();
                    glm::vec3 halfSize = box.Size() * 0.5f;
                    glm::vec3 minP = curPos - halfSize;
                    glm::vec3 maxP = curPos + halfSize;
                    b.planes.clear();
                    b.faceTextures.clear();
                    b.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
                    b.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f), maxP.x));
                    b.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
                    b.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f), maxP.y));
                    b.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
                    b.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), maxP.z));
                    for (int i = 0; i < 6; ++i) b.faceTextures.push_back("tools/toolstrigger");
                    break;
                }
            }
        } else {
            for (auto& e : entities_) {
                if (e.id == targetId) { e.origin = curPos; break; }
            }
        }
    }

    return gizmo_.dragging;
}

// --- Entity link drag-to-connect (Beginner mode) ---------------------------

// Find the placed entity whose projected origin is closest to mouse screen pos.
uint32_t App::FindEntityUnderMouse(const glm::vec2& mouse, float threshold) {
    uint32_t bestId = 0;
    float bestDist = threshold;
    for (const auto& e : entities_) {
        glm::vec2 s = ProjectToScreen(e.origin, *vp3D_);
        if (s.x < -1e5f) continue;
        float d = glm::length(s - mouse);
        if (d < bestDist) { bestDist = d; bestId = e.id; }
    }
    return bestId;
}

bool App::UpdateEntityLinkInteraction() {
    if (activeTool_ != ToolType::Selection) {
        linkDragging_ = false;
        linkSourceId_ = 0;
        return false;
    }
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return false;

    glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    if (io.MouseDown[0]) {
        if (!linkDragging_) {
            uint32_t src = FindEntityUnderMouse(mouse, 16.f);
            if (src != 0) {
                linkDragging_ = true;
                linkSourceId_ = src;
                linkStartScreen_ = mouse;
            }
        }
    } else {
        if (linkDragging_) {
            uint32_t dst = FindEntityUnderMouse(mouse, 16.f);
            if (dst != 0 && dst != linkSourceId_) {
                // Beginner: auto wire common OnTrigger -> Trigger pair
                IOLink link;
                link.srcEntityId = linkSourceId_;
                link.srcOutput = "OnTrigger";
                link.dstEntityId = dst;
                link.dstInput = "Trigger";
                link.delay = 0.f;
                link.enabled = true;
                entityIO_.AddLink(link);
                fprintf(stderr, "Linked entity #%u.OnTrigger -> #%u.Trigger\n",
                        linkSourceId_, dst);
            }
            linkDragging_ = false;
            linkSourceId_ = 0;
        }
    }
    return linkDragging_;
}

void App::RenderEntityLinkDrag(Viewport& vp) {
    if (!linkDragging_) return;

    const ImGuiIO& io = ImGui::GetIO();
    glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, io.DisplaySize.x, io.DisplaySize.y, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.f);
    glColor3f(0.2f, 0.9f, 1.0f);  // cyan temp link
    glBegin(GL_LINES);
    glVertex2f(linkStartScreen_.x, linkStartScreen_.y);
    glVertex2f(mouse.x, mouse.y);
    glEnd();
    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

// --- Vertex manipulation (Advanced, Milestone 2) -------------------------

// Unproject a screen-space point to a world-space point on the viewport's
// orthographic plane. Returns the camera position if the ray is parallel.
glm::vec3 App::UnprojectToViewportPlane(const glm::vec2& screen, const Viewport& vp) {
    ViewportSize vs = vp.size();
    if (vs.width <= 0 || vs.height <= 0) return vp.eye;

    // Screen to NDC
    float ndcX = (2.0f * screen.x) / (float)vs.width - 1.0f;
    float ndcY = 1.0f - (2.0f * screen.y) / (float)vs.height;

    // NDC to clip space (z = -1 = near plane)
    glm::vec4 clip(ndcX, ndcY, -1.0f, 1.0f);

    // Clip to view space
    glm::mat4 invProj = glm::inverse(vp.GetProjMatrix());
    glm::vec4 view = invProj * clip;
    if (view.w == 0.f) return vp.eye;
    view /= view.w;

    // View to world
    glm::mat4 invView = glm::inverse(vp.GetViewMatrix());
    glm::vec4 world = invView * view;
    if (world.w == 0.f) return vp.eye;
    world /= world.w;

    // Ray from camera through this point
    glm::vec3 rayOrigin = vp.eye;
    glm::vec3 rayDir = glm::normalize(glm::vec3(world) - vp.eye);

    // Intersect ray with viewport's orthographic plane
    glm::vec3 planeNormal, planePoint;
    if (vp.type() == Viewport::Type::TopXY) {
        planeNormal = glm::vec3(0.f, 0.f, 1.f);
        planePoint = glm::vec3(0.f, 0.f, vp.eye.z);
    } else if (vp.type() == Viewport::Type::FrontYZ) {
        planeNormal = glm::vec3(0.f, 1.f, 0.f);
        planePoint = glm::vec3(0.f, vp.eye.y, 0.f);
    } else { // SideXZ
        planeNormal = glm::vec3(1.f, 0.f, 0.f);
        planePoint = glm::vec3(vp.eye.x, 0.f, 0.f);
    }

    float denom = glm::dot(planeNormal, rayDir);
    if (std::abs(denom) < 1e-6f) return rayOrigin;
    float t = glm::dot(planeNormal, planePoint - rayOrigin) / denom;
    return rayOrigin + rayDir * t;
}

// Build a clip plane from two 3D points on the viewport plane.
// The plane normal is perpendicular to the line, pointing toward keepFront.
Plane App::MakeClipPlane(const glm::vec3& p1, const glm::vec3& p2,
                         const Viewport::Type viewType, bool keepFront) {
    glm::vec3 lineDir = glm::normalize(p2 - p1);
    glm::vec3 normal;

    if (viewType == Viewport::Type::TopXY) {
        // Normal in XY plane, perpendicular to line
        normal = glm::vec3(-lineDir.y, lineDir.x, 0.f);
    } else if (viewType == Viewport::Type::FrontYZ) {
        // Normal in YZ plane
        normal = glm::vec3(0.f, -lineDir.z, lineDir.y);
    } else { // SideXZ
        // Normal in XZ plane
        normal = glm::vec3(-lineDir.z, 0.f, lineDir.x);
    }

    if (glm::length(normal) < 1e-6f) normal = glm::vec3(0.f, 0.f, 1.f);
    normal = glm::normalize(normal);

    if (!keepFront) normal = -normal;

    // Plane passes through midpoint of drag line
    glm::vec3 mid = (p1 + p2) * 0.5f;
    float dist = glm::dot(normal, mid);
    return Plane(normal, dist);
}

// Split an AABB brush by a clip plane. Returns the kept piece (or empty if
// entirely discarded). The kept piece is the side where plane.Evaluate <= 0.
Brush App::ClipBrushByPlane(const Brush& brush, const Plane& clip, bool keepFront) {
    AABB box = brush.ComputeBounds();
    if (box.IsEmpty()) return Brush();

    auto corners = box.Corners();

    // Classify each corner
    float evals[8];
    bool keepCorner[8];
    int keepCount = 0, discardCount = 0;
    for (int i = 0; i < 8; ++i) {
        evals[i] = keepFront ? clip.Evaluate(corners[i]) : -clip.Evaluate(corners[i]);
        keepCorner[i] = (evals[i] <= 0.1f);
        if (keepCorner[i]) keepCount++;
        else discardCount++;
    }

    // Entirely on one side
    if (discardCount == 0) return brush;          // all kept
    if (keepCount == 0) return Brush();           // all discarded (empty)

    // Collect kept corners + intersection points on crossing edges
    std::vector<glm::vec3> keptPoints;
    int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7},
    };
    for (int i = 0; i < 8; ++i) {
        if (keepCorner[i]) keptPoints.push_back(corners[i]);
    }
    for (auto& e : edges) {
        int a = e[0], b = e[1];
        if (keepCorner[a] != keepCorner[b]) {
            float t = evals[a] / (evals[a] - evals[b]);
            keptPoints.push_back(corners[a] + (corners[b] - corners[a]) * t);
        }
    }

    // Compute new AABB from kept points
    AABB newBox;
    for (const auto& p : keptPoints) newBox.AddPoint(p);
    if (newBox.IsEmpty()) return Brush();

    // Create new brush with split bounds
    Brush newBrush(brush.id);
    glm::vec3 minP = newBox.min;
    glm::vec3 maxP = newBox.max;
    newBrush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    newBrush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    newBrush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    newBrush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    newBrush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    newBrush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));
    for (int i = 0; i < 6; ++i) newBrush.faceTextures.push_back("tools/toolstrigger");

    return newBrush;
}

void App::ApplyClip() {
    if (!clipTool_.active) return;

    // Find the selected brush
    const auto& sel = selection_.GetSelected();
    if (sel.size() != 1) return;
    uint32_t brushId = *sel.begin();

    size_t brushIdx = 0;
    bool found = false;
    for (size_t i = 0; i < brushes_.size(); ++i) {
        if (brushes_[i].id == brushId) { brushIdx = i; found = true; break; }
    }
    if (!found) return;

    // Build clip plane from drag line
    Plane clip = MakeClipPlane(clipTool_.dragStart, clipTool_.dragEnd,
                               clipTool_.viewType, clipTool_.keepFront);

    // Split brush
    Brush kept = ClipBrushByPlane(brushes_[brushIdx], clip, clipTool_.keepFront);

    // Push undo command
    Brush oldBrush = brushes_[brushIdx];
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>,
        std::function<void()>>>(
        [this, brushIdx, kept]() mutable {
            brushes_[brushIdx] = kept;
        },
        [this, brushIdx, oldBrush]() mutable {
            brushes_[brushIdx] = oldBrush;
        },
        "Clip Brush"));

    // Replace brush with kept piece
    brushes_[brushIdx] = kept;

    // Clear clip state
    clipTool_.active = false;

    fprintf(stderr, "Clip applied: brush #%u\n", brushId);
}

bool App::UpdateClipToolInteraction() {
    if (activeTool_ != ToolType::Clip) {
        clipTool_.active = false;
        return false;
    }
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return false;

    glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    // Find which 2D viewport the mouse is over
    Viewport* hovered = nullptr;
    // Check each 2D viewport (we use vp3D_'s screen position as a proxy;
    // in a docked layout this is approximate but works for the tool)
    // For now, use the viewport under the mouse based on ImGui hover
    // We'll determine the view type from the active docked window.
    // Simplification: use the last hovered viewport type stored in blockTool_

    if (io.MouseDown[0]) {
        if (!clipTool_.active) {
            // Start drag: unproject mouse to viewport plane
            // Determine view type from which window is hovered
            // (Approximation: cycle through 2D views based on mouse Y position)
            float screenY = mouse.y;
            float screenH = io.DisplaySize.y;
            Viewport::Type vt;
            if (screenY < screenH * 0.5f) vt = Viewport::Type::TopXY;     // top half
            else vt = Viewport::Type::FrontYZ;                             // bottom half

            clipTool_.viewType = vt;
            clipTool_.dragStart = UnprojectToViewportPlane(mouse, *vpTop_);
            if (vt == Viewport::Type::FrontYZ)
                clipTool_.dragStart = UnprojectToViewportPlane(mouse, *vpFront_);
            else if (vt == Viewport::Type::SideXZ)
                clipTool_.dragStart = UnprojectToViewportPlane(mouse, *vpSide_);
            clipTool_.dragEnd = clipTool_.dragStart;
            clipTool_.active = true;
        } else {
            clipTool_.dragEnd = UnprojectToViewportPlane(mouse, *vpTop_);
            if (clipTool_.viewType == Viewport::Type::FrontYZ)
                clipTool_.dragEnd = UnprojectToViewportPlane(mouse, *vpFront_);
            else if (clipTool_.viewType == Viewport::Type::SideXZ)
                clipTool_.dragEnd = UnprojectToViewportPlane(mouse, *vpSide_);
        }
    } else {
        clipTool_.active = false;
    }

    // Toggle keep side with right-click
    if (io.MouseDown[1] && !clipTool_.active) {
        // Right-click toggles side (handled on release below)
    }

    return clipTool_.active;
}

void App::RenderClipLine(Viewport& vp) {
    if (!clipTool_.active) return;
    if (vp.type() != clipTool_.viewType) return;  // only draw in the active viewport

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    const ImGuiIO& io = ImGui::GetIO();
    glOrtho(0.0, io.DisplaySize.x, io.DisplaySize.y, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.f);
    glColor3f(1.0f, 0.8f, 0.0f);  // orange clip line

    glm::vec2 s1 = ProjectToScreen(clipTool_.dragStart, vp);
    glm::vec2 s2 = ProjectToScreen(clipTool_.dragEnd, vp);
    if (s1.x > -1e5f && s2.x > -1e5f) {
        glBegin(GL_LINES);
        glVertex2f(s1.x, s1.y);
        glVertex2f(s2.x, s2.y);
        glEnd();

        // Endpoint markers
        glPointSize(5.f);
        glColor3f(1.f, 1.f, 0.f);
        glBegin(GL_POINTS);
        glVertex2f(s1.x, s1.y);
        glVertex2f(s2.x, s2.y);
        glEnd();
        glPointSize(1.f);
    }

    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

// --- Vertex manipulation (Advanced, Milestone 2) -------------------------

// Find the corner vertex of the selected brush closest to mouse screen pos.
int App::FindVertexUnderMouse(const glm::vec2& mouse, float threshold) {
    const auto& sel = selection_.GetSelected();
    if (sel.size() != 1) return -1;
    uint32_t brushId = *sel.begin();

    Brush* brush = nullptr;
    for (auto& b : brushes_) {
        if (b.id == brushId) { brush = &b; break; }
    }
    if (!brush) return -1;

    AABB box = brush->ComputeBounds();
    if (box.IsEmpty()) return -1;
    auto corners = box.Corners();

    int bestIdx = -1;
    float bestDist = threshold;
    for (int i = 0; i < 8; ++i) {
        glm::vec2 s = ProjectToScreen(corners[i], *vp3D_);
        if (s.x < -1e5f) continue;
        float d = glm::length(s - mouse);
        if (d < bestDist) { bestDist = d; bestIdx = i; }
    }
    return bestIdx;
}

bool App::UpdateVertexToolInteraction() {
    if (activeTool_ != ToolType::Vertex) {
        vertexTool_.active = false;
        vertexTool_.dragging = false;
        return false;
    }
    // Vertex manipulation is Advanced-only
    if (editorMode_ != EditorMode::Advanced) {
        vertexTool_.active = false;
        return false;
    }
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return false;

    glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    if (io.MouseDown[0]) {
        if (!vertexTool_.dragging) {
            int idx = FindVertexUnderMouse(mouse, 14.f);
            if (idx >= 0) {
                const auto& sel = selection_.GetSelected();
                uint32_t brushId = *sel.begin();
                Brush* brush = nullptr;
                for (auto& b : brushes_) {
                    if (b.id == brushId) { brush = &b; break; }
                }
                if (!brush) return false;

                AABB box = brush->ComputeBounds();
                auto corners = box.Corners();

                vertexTool_.active = true;
                vertexTool_.dragging = true;
                vertexTool_.brushId = brushId;
                vertexTool_.vertexIdx = idx;
                vertexTool_.dragStart = corners[idx];
                vertexTool_.dragOffset = glm::vec3(0.f);
            }
        } else {
            Viewport* v = vp3D_.get();
            float screenY = mouse.y;
            float screenH = io.DisplaySize.y;
            if (screenY < screenH * 0.5f) v = vpTop_.get();
            else v = vpFront_.get();

            glm::vec3 newPos = UnprojectToViewportPlane(mouse, *v);
            vertexTool_.dragOffset = newPos - vertexTool_.dragStart;
            ApplyVertexMove();
        }
    } else {
        vertexTool_.dragging = false;
    }

    return vertexTool_.dragging;
}

void App::ApplyVertexMove() {
    if (!vertexTool_.dragging) return;

    const auto& sel = selection_.GetSelected();
    if (sel.size() != 1) return;
    uint32_t brushId = *sel.begin();

    size_t brushIdx = 0;
    bool found = false;
    for (size_t i = 0; i < brushes_.size(); ++i) {
        if (brushes_[i].id == brushId) { brushIdx = i; found = true; break; }
    }
    if (!found) return;

    static bool undoPushed = false;
    static Brush undoBrush;
    if (!undoPushed) {
        undoBrush = brushes_[brushIdx];
        undoPushed = true;
        undoStack_.Push(std::make_unique<LambdaCommand<
            std::function<void()>,
            std::function<void()>>>(
            [this, brushIdx]() {
                brushes_[brushIdx] = undoBrush;
                undoPushed = false;
            },
            [this, brushIdx]() {
                undoPushed = false;
            },
            "Move Vertex"));
    }

    Brush* brush = &brushes_[brushIdx];
    AABB box = brush->ComputeBounds();
    auto corners = box.Corners();

    corners[vertexTool_.vertexIdx] += vertexTool_.dragOffset;

    AABB newBox;
    for (const auto& p : corners) newBox.AddPoint(p);
    if (newBox.IsEmpty()) return;

    glm::vec3 minP = newBox.min;
    glm::vec3 maxP = newBox.max;
    brush->planes.clear();
    brush->faceTextures.clear();
    brush->planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    brush->planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    brush->planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));
    for (int i = 0; i < 6; ++i) brush->faceTextures.push_back("tools/toolstrigger");
}

void App::RenderVertexPoints(Viewport& vp) {
    if (activeTool_ != ToolType::Vertex) return;
    if (editorMode_ != EditorMode::Advanced) return;

    const auto& sel = selection_.GetSelected();
    if (sel.size() != 1) return;
    uint32_t brushId = *sel.begin();

    Brush* brush = nullptr;
    for (auto& b : brushes_) {
        if (b.id == brushId) { brush = &b; break; }
    }
    if (!brush) return;

    AABB box = brush->ComputeBounds();
    if (box.IsEmpty()) return;
    auto corners = box.Corners();

    glPointSize(6.f);
    glBegin(GL_POINTS);
    for (int i = 0; i < 8; ++i) {
        glm::vec2 s = ProjectToScreen(corners[i], vp);
        if (s.x < -1e5f) continue;
        if (vertexTool_.dragging && vertexTool_.vertexIdx == i)
            glColor3f(1.f, 0.f, 0.f);
        else
            glColor3f(0.f, 1.f, 0.f);
        glVertex2f(s.x, s.y);
    }
    glEnd();
    glPointSize(1.f);
}

void App::RenderBrushInViewport(Brush& brush, Viewport& vp) {
    AABB box = brush.ComputeBounds();
    if (box.IsEmpty()) return;

    auto corners = box.Corners();
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    glColor3f(0.6f, 0.6f, 0.6f);
    int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7},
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

    // --- Draw world geometry and helpers into each viewport's FBO ---
    // Note: Viewport::RenderUI already bound/drew its own content into its FBO
    // and then restored the default framebuffer. To overlay brushes/entities,
    // we'd need to rebind each FBO. For simplicity in this milestone, the
    // viewport FBO content shows the base grid/axes; brush/entity overlays are
    // drawn directly into the default framebuffer below (visible in the docked
    // windows because they share the same GL context).

    // Draw brushes into all viewports (using last-bound viewport state)
    for (auto& brush : brushes_) {
        RenderBrushInViewport(brush, *vp3D_);
        RenderBrushInViewport(brush, *vpTop_);
        RenderBrushInViewport(brush, *vpFront_);
        RenderBrushInViewport(brush, *vpSide_);
    }

    // Draw entities
    glPointSize(6.f);
    glBegin(GL_POINTS);
    glColor3f(1.0f, 0.2f, 0.2f);
    for (const auto& ent : entities_) {
        glVertex3f(ent.origin.x, ent.origin.y, ent.origin.z);
    }
    glEnd();

    // Entity links
    RenderEntityLinks(*vp3D_);
    RenderEntityLinks(*vpTop_);
    RenderEntityLinks(*vpFront_);
    RenderEntityLinks(*vpSide_);

    // Helpers
    RenderTrajectoryArcs(*vp3D_);
    RenderLaserBeams(*vp3D_);
    RenderFunnelBridgePreviews(*vp3D_);
    RenderCordonBounds(*vp3D_);
    RenderPointfileLeaks(*vp3D_);
    RenderPointfileLeaks(*vpTop_);
    RenderPointfileLeaks(*vpFront_);
    RenderPointfileLeaks(*vpSide_);

    // Transform gizmo (Selection tool) — rendered into the 3D viewport
    if (activeTool_ == ToolType::Selection) {
        RenderTransformGizmo(*vp3D_);
    }

    // Entity link drag-to-connect preview (screen-space temp line)
    if (activeTool_ == ToolType::Selection) {
        RenderEntityLinkDrag(*vp3D_);
    }

    // Clip tool preview — rendered in the active 2D viewport
    if (activeTool_ == ToolType::Clip) {
        RenderClipLine(*vp3D_);
        RenderClipLine(*vpTop_);
        RenderClipLine(*vpFront_);
        RenderClipLine(*vpSide_);
    }

    // Vertex manipulation preview — rendered in all viewports
    if (activeTool_ == ToolType::Vertex) {
        RenderVertexPoints(*vp3D_);
        RenderVertexPoints(*vpTop_);
        RenderVertexPoints(*vpFront_);
        RenderVertexPoints(*vpSide_);
    }

    // Block tool drag feedback
    if (activeTool_ == ToolType::Block && blockTool_.active) {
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

void App::RenderCompileDialog() {
    if (!compileDialogOpen_) return;

    ImGui::SetNextWindowSize(ImVec2(800, 500), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Run Map (F9)", &compileDialogOpen_,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    ImGui::Text("Game directory:");
    ImGui::SameLine();
    if (portal2Dir_.empty()) {
        ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Portal 2 not detected");
    } else {
        ImGui::Text("%s", portal2Dir_.string().c_str());
    }

    ImGui::Separator();
    ImGui::Text("Map:");
    ImGui::InputText("##mapname", compileMapName_, IM_ARRAYSIZE(compileMapName_));

    ImGui::Separator();
    ImGui::Text("Compile Preset:");
    auto presets = MapCompiler::GetPresets();
    const char* presetNames[3] = {"Fast", "Full", "HDR"};
    ImGui::Combo("##preset", &compilePresetIdx_, presetNames, 3);

    ImGui::Separator();
    ImGui::Text("Tools:");
    ImGui::Checkbox("vbsp.exe", &runVbsp_);
    ImGui::SameLine();
    ImGui::Checkbox("vvis.exe", &runVvis_);
    ImGui::SameLine();
    ImGui::Checkbox("vrad.exe", &runVrad_);

    ImGui::Separator();
    ImGui::Text("Tools:");
    ImGui::Checkbox("vbsp.exe", &runVbsp_);
    ImGui::SameLine();
    ImGui::Checkbox("vvis.exe", &runVvis_);
    ImGui::SameLine();
    ImGui::Checkbox("vrad.exe", &runVrad_);

    ImGui::Separator();
    ImGui::Text("Pointfile (Leak Visualizer):");
    ImGui::InputText("##pointfile", pointfilePath_, IM_ARRAYSIZE(pointfilePath_));
    ImGui::SameLine();
    if (ImGui::Button("Load .lin")) {
        pointfile_ = ReadPointfile(pointfilePath_);
        fprintf(stderr, "Pointfile loaded: %zu paths, %zu points\n",
                pointfile_.paths.size(), pointfile_.totalPoints());
    }
    if (!pointfile_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.f), "%zu leak path(s) loaded",
                           pointfile_.paths.size());
    }

    ImGui::Separator();
    if (ImGui::Button("Compile", ImVec2(100, 0))) {
        compiling_ = true;
        compileResults_.clear();
        compileLog_ = "";

        if (!portal2Dir_.empty()) {
            auto preset = presets[compilePresetIdx_];
            std::filesystem::path mapFile = "/tmp/" + std::string(compileMapName_) + ".vmf";
            SaveVMF(mapFile);  // save current map first

            compileResults_ = mapCompiler_.RunCompile(
                portal2Dir_, mapFile, preset,
                runVbsp_, runVvis_, runVrad_);

            for (const auto& r : compileResults_) {
                compileLog_ += r.stdoutLog;
                if (!r.stderrLog.empty()) compileLog_ += "\nSTDERR:\n" + r.stderrLog;
                compileLog_ += "\n--- exit code: " + std::to_string(r.exitCode) + " ---\n";
                if (r.leakDetected) {
                    compileLog_ += ">>> LEAK DETECTED <<<\n";
                    // Auto-load .lin pointfile if not manually set
                    if (pointfilePath_[0] == '\0') {
                        std::filesystem::path autoLin =
                            mapFile.parent_path() / (std::string(compileMapName_) + ".lin");
                        if (std::filesystem::exists(autoLin)) {
                            pointfile_ = ReadPointfile(autoLin);
                            snprintf(pointfilePath_, sizeof(pointfilePath_), "%s",
                                     autoLin.string().c_str());
                            compileLog_ += "Pointfile auto-loaded: " + autoLin.string() + "\n";
                        }
                    }
                }
            }
        }
        compiling_ = false;
    }

    ImGui::SameLine();
    if (ImGui::Button("Launch Game")) {
        if (!portal2Dir_.empty()) {
            mapCompiler_.LaunchGame(portal2Dir_, compileMapName_);
        }
    }

    ImGui::Separator();
    ImGui::Text("Compile Log:");
    ImGui::BeginChild("CompileLog", ImVec2(0, 200), true);
    ImGui::TextWrapped("%s", compileLog_.c_str());
    ImGui::EndChild();

    ImGui::End();
}

void App::RenderRightSidebar() {
    ImGui::Begin("Sidebar");

    ImGui::Text("Textures");
    ImGui::Separator();
    RenderAssetBrowser();

    ImGui::Separator();
    ImGui::Text("VisGroups");
    ImGui::Separator();
    ImGui::TextWrapped("(visgroups - Milestone 2)");
    ImGui::Spacing();

    ImGui::Separator();
    ImGui::Text("Properties");
    ImGui::Separator();
    ImGui::Text("Editor Mode:");
    const char* modeName = (editorMode_ == EditorMode::Beginner) ? "Beginner" : "Advanced";
    ImGui::Text("%s", modeName);
    if (ImGui::Button("Toggle Mode")) {
        setEditorMode(editorMode_ == EditorMode::Beginner ? EditorMode::Advanced : EditorMode::Beginner);
    }

    ImGui::Spacing();
    ImGui::Text("Selection: %zu brush(es), %zu entity(ies)",
                selection_.Count(), entities_.size());
    ImGui::Text("Brushes: %zu", brushes_.size());
    ImGui::Text("I/O Links: %zu", entityIO_.links().size());
    ImGui::Text("Undo: %s", undoStack_.UndoName().empty() ? "-" : undoStack_.UndoName().c_str());
    ImGui::Text("Redo: %s", undoStack_.RedoName().empty() ? "-" : undoStack_.RedoName().c_str());

    if (!selectedEntityClass_.empty()) {
        ImGui::Separator();
        ImGui::Text("Entity: %s", selectedEntityClass_.c_str());
        if (ImGui::Button("Place Entity at Origin")) {
            PlaceEntityAt(glm::vec3(0.f, 0.f, 0.f), selectedEntityClass_);
        }
    }

    // --- Entity properties (SmartEdit vs Raw KeyValues) ---
    if (selectedEntityId_ != 0) {
        ImGui::Separator();
        ImGui::Text("Properties: entity #%u", selectedEntityId_);
        // Find the placed entity
        PlacedEntity* selEnt = nullptr;
        for (auto& e : entities_) {
            if (e.id == selectedEntityId_) { selEnt = &e; break; }
        }
        if (selEnt) {
            ImGui::Text("Class: %s", selEnt->className.c_str());
            ImGui::SameLine();
            const char* mode = entitySmartEdit_ ? "SmartEdit" : "Raw KeyValues";
            if (ImGui::Button(mode)) {
                entitySmartEdit_ = !entitySmartEdit_;
            }

            auto& kvs = entityKeyValues_[selectedEntityId_];

            if (entitySmartEdit_ && fgdLoaded_) {
                // SmartEdit: show FGD fields with display names & defaults
                if (const FGDEntity* fgdEnt = FindEntity(fgdDoc_, selEnt->className)) {
                    ImGui::TextWrapped("SmartEdit fields:");
                    for (const auto& f : fgdEnt->fields) {
                        if (f.readonly) continue;
                        // find current value
                        std::string cur;
                        for (auto& kv : kvs) {
                            if (kv.first == f.name) { cur = kv.second; break; }
                        }
                        char buf[256] = "";
                        if (!cur.empty()) strncpy(buf, cur.c_str(), sizeof(buf) - 1);
                        std::string label = f.displayName.empty() ? f.name : f.displayName;
                        label += "##prop_" + f.name;
                        if (ImGui::InputText(label.c_str(), buf, sizeof(buf))) {
                            // update or add
                            bool found = false;
                            for (auto& kv : kvs) {
                                if (kv.first == f.name) { kv.second = buf; found = true; break; }
                            }
                            if (!found) kvs.emplace_back(f.name, buf);
                        }
                        if (!f.description.empty()) {
                            ImGui::SameLine();
                            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.f), "(%s)", f.description.c_str());
                        }
                    }
                }
            } else {
                // Raw KeyValues: add/edit/remove pairs
                ImGui::TextWrapped("Raw KeyValues:");
                static char newKey[64] = "", newVal[256] = "";
                ImGui::InputText("Key##newkv", newKey, IM_ARRAYSIZE(newKey));
                ImGui::SameLine();
                ImGui::InputText("Value##newkv", newVal, IM_ARRAYSIZE(newVal));
                if (ImGui::Button("Add") && newKey[0] != '\0') {
                    kvs.emplace_back(newKey, newVal);
                    newKey[0] = '\0';
                    newVal[0] = '\0';
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear")) { kvs.clear(); }

                for (size_t i = 0; i < kvs.size(); ) {
                    auto& kv = kvs[i];
                    ImGui::PushID((int)i);
                    char kb[256] = "", vb[512] = "";
                    strncpy(kb, kv.first.c_str(), sizeof(kb) - 1);
                    strncpy(vb, kv.second.c_str(), sizeof(vb) - 1);
                    ImGui::InputText("##k", kb, IM_ARRAYSIZE(kb));
                    ImGui::SameLine();
                    ImGui::InputText("##v", vb, IM_ARRAYSIZE(vb));
                    kv.first = kb;
                    kv.second = vb;
                    ImGui::SameLine();
                    if (ImGui::Button("X")) { kvs.erase(kvs.begin() + i); continue; }
                    ImGui::PopID();
                    ++i;
                }
            }
        }
    }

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
    const char* toolName = "";
    switch (activeTool_) {
        case ToolType::Selection: toolName = "Selection"; break;
        case ToolType::Block: toolName = "Block Tool"; break;
        case ToolType::Clip: toolName = "Clipping Tool"; break;
        case ToolType::Vertex: toolName = "Vertex Tool"; break;
        default: toolName = "Entity Tool"; break;
    }
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.f),
                       "Mode: %s   |   Tool: %s   |   Brushes: %zu   |   Entities: %zu   |   FPS: %.1f",
                       modeName, toolName, brushes_.size(), entities_.size(), ImGui::GetIO().Framerate);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void App::ShowOpenDialog() {
#ifdef _WIN32
    OPENFILENAME ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "All Files (*.*)\0*.*\0VMF Files (*.vmf)\0*.vmf\0FGD Files (*.fgd)\0*.fgd\0";
    ofn.lpstrFile = filePath_;
    ofn.nMaxFile = sizeof(filePath_);
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        std::string ext = filePath_;
        size_t dot = ext.rfind('.');
        if (dot != std::string::npos) {
            std::string extension = ext.substr(dot);
            if (extension == ".vmf") LoadVMF(filePath_);
            else if (extension == ".fgd") {
                fgdDoc_ = ParseFGD(filePath_);
                fgdLoaded_ = !fgdDoc_.entities.empty();
            }
        }
    }
#else
    openFileDialog_ = true;
    ImGui::OpenPopup("Open File");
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

    glm::vec3 minP = glm::min(blockTool_.dragStart, blockTool_.dragEnd);
    glm::vec3 maxP = glm::max(blockTool_.dragStart, blockTool_.dragEnd);

    if (glm::all(glm::epsilonEqual(minP, maxP, 0.01f))) {
        blockTool_.active = false;
        return;
    }

    Brush brush(nextBrushId_++);
    brush.planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    brush.planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    brush.planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    brush.planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));

    for (int i = 0; i < 6; ++i) brush.faceTextures.push_back("tools/toolstrigger");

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
    entities_.clear();
    entityIO_.Clear();
    selection_.Clear();
    nextBrushId_ = 1;

    const KVElement* world = nullptr;
    for (const auto& elem : doc.root) {
        if (elem.key == "world") { world = &elem; break; }
    }
    if (!world) return true;

    uint32_t id = 1;
    for (const auto& solid : FindChildren(*world, "solid")) {
        Brush brush(id++);
        for (const auto& side : FindChildren(*solid, "side")) {
            brush.planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f), 0.f));
            brush.faceTextures.push_back("tools/toolstrigger");
        }
        if (!brush.planes.empty()) {
            brush.id = id - 1;
            brushes_.push_back(std::move(brush));
        }
    }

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

        AABB box = brush.ComputeBounds();
        if (box.IsEmpty()) continue;

        struct SideDef { glm::vec3 p1, p2, p3; std::string tex; };
        SideDef sides[6] = {
            { {box.min.x, box.min.y, box.min.z}, {box.max.x, box.min.y, box.min.z}, {box.max.x, box.max.y, box.min.z}, "tools/toolstrigger" },
            { {box.max.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.max.z}, {box.min.x, box.min.y, box.max.z}, "tools/toolstrigger" },
            { {box.min.x, box.min.y, box.min.z}, {box.min.x, box.max.y, box.min.z}, {box.min.x, box.max.y, box.max.z}, "tools/toolstrigger" },
            { {box.max.x, box.max.y, box.min.z}, {box.max.x, box.min.y, box.min.z}, {box.max.x, box.min.y, box.max.z}, "tools/toolstrigger" },
            { {box.min.x, box.min.y, box.max.z}, {box.max.x, box.min.y, box.max.z}, {box.max.x, box.min.y, box.min.z}, "tools/toolstrigger" },
            { {box.max.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.max.z}, {box.min.x, box.max.y, box.min.z}, "tools/toolstrigger" },
        };

        int sideIdx = 0;
        for (const auto& sd : sides) {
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

    // Save entities
    for (const auto& ent : entities_) {
        KVElement entElem("entity", "");
        entElem.children.emplace_back("id", std::to_string(ent.id));
        entElem.children.emplace_back("classname", ent.className);
        entElem.children.emplace_back("targetname", ent.targetname);
        char originBuf[128];
        snprintf(originBuf, sizeof(originBuf), "%.2f %.2f %.2f",
                 ent.origin.x, ent.origin.y, ent.origin.z);
        entElem.children.emplace_back("origin", originBuf);
        worldElem.children.push_back(std::move(entElem));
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
        RenderCompileDialog();

        // File dialogs
        if (openFileDialog_) {
            ImGui::OpenPopup("Open File");
        }
        if (ImGui::BeginPopupModal("Open File", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("File path:");
            ImGui::InputText("Path", filePath_, IM_ARRAYSIZE(filePath_));
            if (ImGui::Button("Open")) {
                std::string p = filePath_;
                size_t dot = p.rfind('.');
                if (dot != std::string::npos) {
                    std::string ext = p.substr(dot);
                    if (ext == ".vmf") LoadVMF(p);
                    else if (ext == ".fgd") {
                        fgdDoc_ = ParseFGD(p);
                        fgdLoaded_ = !fgdDoc_.entities.empty();
                    }
                }
                openFileDialog_ = false;
                ImGui::CloseCurrentPopup();
            }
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
