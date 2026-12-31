#include "EasyHammer/App.h"

#include <SDL2/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_sdl2.h>
#include <backends/imgui_impl_opengl3.h>

#include "EasyHammer/GLLoader.h"
#include "EasyHammer/StudioSkinning.h"
#include "EasyHammer/SourceTransform.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdio>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <set>
#include <mdlpp/mdlpp.h>
#include <regex>

static glm::vec3 EntityPreviewExtent(const App::PlacedEntity& ent);

static std::filesystem::path UserConfigRoot() {
    const char* appdata = std::getenv("APPDATA");
    return appdata ? std::filesystem::path(appdata) : std::filesystem::path{};
}
static std::filesystem::path UserHome() {
    const char* home = std::getenv("USERPROFILE");
    return home ? std::filesystem::path(home) : std::filesystem::path{};
}
static bool WriteConfig(const std::filesystem::path& path, const std::string& value, std::string& error) {
    std::error_code ec; std::filesystem::create_directories(path.parent_path(), ec);
    std::string old;
    if (std::filesystem::exists(path)) { std::ifstream in(path, std::ios::binary); old.assign(std::istreambuf_iterator<char>(in), {}); }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) { error = "Could not open " + path.string(); return false; }
    out << value; out.close();
    if (!out) { error = "Could not save " + path.string(); return false; }
    return true;
}
static bool RegisterClaudeMCP(const std::string& url, std::string& error) {
    auto path = UserHome() / ".claude.json";
    std::string text = "{}";
    if (std::filesystem::exists(path)) { std::ifstream in(path, std::ios::binary); text.assign(std::istreambuf_iterator<char>(in), {}); }
    const std::string entry = "\"easyhammer\": {\"type\": \"http\", \"url\": \"" + url + "\"}";
    auto pos = text.find("\"mcpServers\"");
    if (pos == std::string::npos) { auto end = text.find_last_of('}'); if (end == std::string::npos) { error = "Claude config is not valid JSON"; return false; } text.insert(end, (text.find_first_not_of(" \t\r\n{") == std::string::npos ? "" : ",") + std::string("\"mcpServers\": {") + entry + "}"); }
    else { auto open = text.find('{', pos); auto close = text.find('}', open); if (open == std::string::npos || close == std::string::npos) { error = "Claude MCP settings could not be updated safely"; return false; } auto old = text.find("\"easyhammer\""); if (old != std::string::npos && old < close) { auto e = text.find('}', old); if (e != std::string::npos) text.erase(old, e-old+1); close = text.find('}', open); } text.insert(open+1, entry + (open+1 < close && text[open+1] != '}' ? "," : "")); }
    return WriteConfig(path, text, error);
}
static bool RegisterCodexMCP(const std::string& url, std::string& error) {
    auto path = UserHome() / ".codex" / "config.toml";
    std::string text; if (std::filesystem::exists(path)) { std::ifstream in(path, std::ios::binary); text.assign(std::istreambuf_iterator<char>(in), {}); }
    std::istringstream input(text); std::string line, kept; bool skipping = false;
    while (std::getline(input, line)) {
        if (!line.empty() && line.front() == '[') {
            skipping = line == "[mcp_servers.easyhammer]";
        }
        if (!skipping) kept += line + "\n";
    }
    text = std::move(kept);
    text += (text.empty() || text.back() == '\n' ? "" : "\n") + std::string("\n[mcp_servers.easyhammer]\nurl = \"") + url + "\"\nenabled = true\n";
    return WriteConfig(path, text, error);
}
static bool ConfigHas(const std::filesystem::path& path, const std::string& needle) {
    std::ifstream in(path, std::ios::binary); if (!in) return false;
    std::string text((std::istreambuf_iterator<char>(in)), {}); return text.find(needle) != std::string::npos;
}
static void RefreshMCPRegistrationStatus(char* out, size_t size) {
    const bool codex = ConfigHas(UserHome()/".codex"/"config.toml", "[mcp_servers.easyhammer]");
    const bool claude = ConfigHas(UserHome()/".claude.json", "\"easyhammer\"");
    snprintf(out, size, "Codex: %s | Claude Code: %s", codex ? "registered" : "not registered", claude ? "registered" : "not registered");
}

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <SDL2/SDL_syswm.h>

static HWND EditorDialogOwner(SDL_Window* window) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    return window && SDL_GetWindowWMInfo(window, &info) ? info.info.win.window : nullptr;
}
#endif

App::App() {
    RefreshMCPRegistrationStatus(mcpRegistrationStatus_, sizeof(mcpRegistrationStatus_));
    std::string error;
    if (!StartMCPHttpServer(static_cast<unsigned short>(mcpServerPort_), error)) {
        mcpServerEnabled_ = false;
        snprintf(mcpServerStatus_, sizeof(mcpServerStatus_), "Could not start: %s", error.c_str());
    } else {
        snprintf(mcpServerStatus_, sizeof(mcpServerStatus_), "Running at http://127.0.0.1:%d/mcp", mcpServerPort_);
    }
}

App::~App() {
    // Stop accepting requests and release any MCP thread waiting for the UI
    // before GL/SDL resources are torn down.
    mcpShuttingDown_ = true;
    ClearMCPToolHandler();
    StopMCPHttpServer();
    {
        std::lock_guard<std::mutex> lock(mcpQueueMutex_);
        for (auto& req : mcpQueue_)
            req->promise.set_value("{\"content\":[{\"type\":\"text\",\"text\":\"Error: EasyHammer is shutting down\"}],\"isError\":true}");
        mcpQueue_.clear();
    }
    Shutdown();
}

bool App::Init() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    // Determine the per-user settings directory for first-launch detection.
    if (char* prefPath = SDL_GetPrefPath("EasyHammer", "EasyHammer")) {
        settingsPath_ = prefPath;
        SDL_free(prefPath);
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    window_ = SDL_CreateWindow(
        "Untitled - EasyHammer",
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
    // Replace ImGui's tiny bitmap default with the system UI font when present.
    // This keeps the editor legible at its 1400x900 default window size.
#ifdef _WIN32
    if (std::filesystem::exists("C:/Windows/Fonts/segoeui.ttf"))
        io.FontDefault = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 16.f);
#else
    if (std::filesystem::exists("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"))
        io.FontDefault = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 16.f);
#endif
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
    ImGui_ImplOpenGL3_Init("#version 150");

    vp3D_   = std::make_unique<Viewport>(Viewport::Type::Perspective3D, "3D Perspective");
    vpTop_  = std::make_unique<Viewport>(Viewport::Type::TopXY,         "Top X/Y");
    vpFront_= std::make_unique<Viewport>(Viewport::Type::FrontYZ,       "Front Y/Z");
    vpSide_ = std::make_unique<Viewport>(Viewport::Type::SideXZ,        "Side X/Z");

    vp3D_->eye   = glm::vec3(-256.f, -256.f, 256.f);
    vp3D_->target= glm::vec3(0.f, 0.f, 0.f);
    vp3D_->up    = glm::vec3(0.f, 0.f, 1.f);
    glm::vec3 forward = glm::normalize(vp3D_->target - vp3D_->eye);
    vp3D_->yaw = glm::degrees(std::atan2(forward.y, forward.x));
    vp3D_->pitch = glm::degrees(std::asin(forward.z));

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

    // Always start with a blank map. The default base map is only opened when
    // the user explicitly clicks Help > Open Base Map - never on start.
    LoadSettings();

    // Attach the live editor to the native MCP server. The MCP transport runs
    // on its own thread; every tool call is marshaled onto the main thread so
    // map edits, undo state and OpenGL screenshots stay single-threaded.
    SetMCPToolHandler([this](const std::string& tool, const std::string& argsJson) -> std::string {
        if (mcpShuttingDown_.load()) return "{\"content\":[{\"type\":\"text\",\"text\":\"Error: EasyHammer is shutting down\"}],\"isError\":true}";
        auto request = std::make_shared<MCPPendingRequest>();
        request->tool = tool;
        request->argsJson = argsJson;
        std::future<std::string> future = request->promise.get_future();
        {
            std::lock_guard<std::mutex> lock(mcpQueueMutex_);
            mcpQueue_.push_back(request);
        }
        // Wait in short slices so shutdown cannot deadlock while the HTTP
        // thread is blocked waiting for a frame that will never run.
        while (future.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) {
            if (mcpShuttingDown_.load())
                return "{\"content\":[{\"type\":\"text\",\"text\":\"Error: EasyHammer is shutting down\"}],\"isError\":true}";
        }
        return future.get();
    });

    return true;
}

void App::Shutdown() {
    if (!window_ && !glContext_ && !ImGui::GetCurrentContext()) return;
    if (glContext_) SDL_GL_MakeCurrent(window_, glContext_);
    vp3D_.reset(); vpTop_.reset(); vpFront_.reset(); vpSide_.reset();
    if (glContext_) ClearTextureCache();
    if (ImGui::GetCurrentContext()) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    }

    if (glContext_) SDL_GL_DeleteContext(glContext_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
    glContext_ = nullptr;
    window_ = nullptr;
}

void App::setEditorMode(EditorMode m) {
    editorMode_ = m;
    if (m == EditorMode::Beginner && activeTool_ == ToolType::Vertex) {
        setActiveTool(ToolType::Selection);
    }
}

void App::setActiveTool(ToolType t) {
    activeTool_ = t;
    blockTool_.active = false;
    clipTool_.active = false;
    vertexTool_.dragging = false;
    placement_.active = false;
    placement_.kind = PlacementKind::None;
    placement_.label.clear();
    placement_.entityClass.clear();
}

void App::AutoDetectPortal2() {
    auto p = SteamDetection::DetectPortal2();
    if (p) {
        portal2Dir_ = *p;
        strncpy(manualSteamPath_, portal2Dir_.string().c_str(), sizeof(manualSteamPath_) - 1);
        manualSteamPath_[sizeof(manualSteamPath_) - 1] = '\0';
        mapStatus_ = "Portal 2 assets ready";
        fprintf(stderr, "Portal 2 detected at: %s\n", portal2Dir_.string().c_str());
    } else {
        mapStatus_ = "Portal 2 not found; set its folder in Assets";
        fprintf(stderr, "Portal 2 not auto-detected. Set path manually.\n");
    }
}

bool App::SetPortal2Path(const std::filesystem::path& path) {
    std::error_code ec;
    const auto candidate = std::filesystem::weakly_canonical(path, ec);
    if (ec || !SteamDetection::IsPortal2Path(candidate)) {
        textureStatus_ = "That folder does not contain portal2.exe. Choose the Portal 2 install folder.";
        mapStatus_ = "Portal 2 folder not valid";
        return false;
    }
    portal2Dir_ = candidate;
    strncpy(manualSteamPath_, portal2Dir_.string().c_str(), sizeof(manualSteamPath_) - 1);
    manualSteamPath_[sizeof(manualSteamPath_) - 1] = '\0';
    LoadFGD();
    LoadTextures();
    mapStatus_ = fgdLoaded_ && texturesLoaded_ ? "Portal 2 assets ready" : "Portal 2 found; some assets could not load";
    return true;
}

void App::LoadFGD() {
    if (portal2Dir_.empty()) {
        fgdLoaded_ = false;
        fgdDoc_ = {};
        return;
    }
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
    if (portal2Dir_.empty()) {
        texturesLoaded_ = false;
        textureStatus_ = "Set the Portal 2 install folder to load textures.";
        return;
    }
    ClearTextureCache();
    std::filesystem::path vpkPath = SteamDetection::Pak01Path(portal2Dir_);
    if (vpkMount_.Open(vpkPath)) {
        const auto dlcVpkPath = portal2Dir_ / "portal2_dlc1" / "pak01_dir.vpk";
        if (std::filesystem::exists(dlcVpkPath)) dlcVpk_.Open(dlcVpkPath);
        textureList_ = vpkMount_.ListTextures("materials/");
        texturesLoaded_ = true;
        fprintf(stderr, "Textures loaded: %zu from %s\n",
                textureList_.size(), vpkPath.string().c_str());
        // Pick a friendly default texture for new brushes
        auto hasTex = [this](const std::string& n) {
            for (const auto& t : textureList_) if (t.name == n) return true;
            return false;
        };
        if (selectedTexture_.empty() || !hasTex(selectedTexture_)) {
            if (hasTex("brick/brickwall001a")) selectedTexture_ = "brick/brickwall001a";
            else if (hasTex("metalwalls/metalwall_office_001")) selectedTexture_ = "metalwalls/metalwall_office_001";
            else if (!textureList_.empty()) selectedTexture_ = textureList_.front().name;
        }
        textureStatus_ = "Loaded " + std::to_string(textureList_.size()) + " textures.";
    } else {
        textureList_.clear();
        texturesLoaded_ = false;
        textureStatus_ = "Could not open " + vpkPath.string();
        fprintf(stderr, "Failed to open VPK: %s\n", vpkPath.string().c_str());
    }
}

std::string App::DefaultMaterial() const {
    if (!selectedTexture_.empty()) return selectedTexture_;
    if (!textureList_.empty()) return textureList_.front().name;
    return "tools/toolstrigger";
}

void App::HandleCompileKey(const SDL_Keysym& key) {
    if (key.sym == SDLK_F9 && !(key.mod & KMOD_CTRL)) {
        OpenCompileDialog();
    }
    if (key.sym == SDLK_F7 && !(key.mod & KMOD_CTRL)) {
        textureApplierOpen_ = !textureApplierOpen_;
    }
}

void App::ProcessInput() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL2_ProcessEvent(&e);
        if (e.type == SDL_QUIT) running_ = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE &&
            window_ && e.window.windowID == SDL_GetWindowID(window_))
            running_ = false;

        if (e.type == SDL_KEYDOWN && !ImGui::GetIO().WantCaptureKeyboard) {
            HandleCompileKey(e.key.keysym);

            const SDL_Keysym& k = e.key.keysym;
            bool ctrl = (k.mod & KMOD_CTRL) != 0;
            if (ctrl && k.sym == SDLK_n) {
                if (e.key.repeat == 0) RequestNewMap();
            } else if (ctrl && k.sym == SDLK_z) {
                if (e.key.repeat == 0 && undoStack_.CanUndo()) undoStack_.Undo();
            } else if (ctrl && k.sym == SDLK_y) {
                if (e.key.repeat == 0 && undoStack_.CanRedo()) undoStack_.Redo();
            } else if (ctrl && k.sym == SDLK_s) {
                if (e.key.repeat == 0) {
                    if (k.mod & KMOD_SHIFT) saveFileDialog_ = true;
                    else SaveCurrentMap();
                }
            } else if (ctrl && k.sym == SDLK_o) {
                if (e.key.repeat == 0) { openFileDialog_ = true; }
            } else if (!ctrl && e.key.repeat == 0 && k.sym == SDLK_f) {
                FrameSelection();
            } else if (!ctrl && !(k.mod & KMOD_ALT) && e.key.repeat == 0 &&
                       (k.sym == SDLK_r || k.sym == SDLK_e) && !gizmo_.dragging) {
                gizmoMode_ = k.sym == SDLK_r ? GizmoMode::Rotate : GizmoMode::Translate;
                setActiveTool(ToolType::Selection);
                gizmo_.active = GizmoAxis::None;
            } else if (!ctrl && e.key.repeat == 0 && k.sym >= SDLK_1 && k.sym <= SDLK_5) {
                int idx = k.sym - SDLK_1;
                ToolType tools[5] = { ToolType::Selection, ToolType::Block, ToolType::Clip, ToolType::Vertex, ToolType::Entity };
                if (idx == 3 && editorMode_ != EditorMode::Advanced) {
                    // Vertex tool is Advanced only
                } else {
                    setActiveTool(tools[idx]);
                }
            } else if (e.key.repeat == 0 && (k.sym == SDLK_DELETE || k.sym == SDLK_BACKSPACE)) {
                DeleteSelection();
            } else if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) {
                if (activeTool_ == ToolType::Block && blockTool_.active) {
                    CommitBlockBrush();
                }
                if (activeTool_ == ToolType::Clip && clipTool_.active) {
                    ApplyClip();
                }
            } else if (k.sym == SDLK_ESCAPE) {
                if (placement_.active) {
                    CancelPlacement();
                } else {
                    blockTool_.active = false;
                    clipTool_.active = false;
                    vertexTool_.dragging = false;
                    if (gizmo_.dragging) {
                        if (gizmoMode_ == GizmoMode::Translate) {
                            if (gizmo_.isBrush) MoveBrushTo(gizmo_.targetId, gizmo_.origin);
                            else MoveEntityTo(gizmo_.targetId, gizmo_.origin);
                        } else if (gizmoMode_ == GizmoMode::Scale) {
                            for (auto& b : brushes_) if (b.id == gizmo_.targetId) b.planes = gizmo_.originalPlanes;
                        } else {
                            float angle = gizmo_.offset[static_cast<int>(gizmo_.active) - 1];
                            if (gizmo_.isBrush) RotateBrush(gizmo_.targetId, gizmo_.origin, gizmo_.active, -angle);
                            else RotateEntity(gizmo_.targetId, gizmo_.active, -angle);
                        }
                        gizmo_.dragging = false;
                        gizmo_.active = GizmoAxis::None;
                    }
                }
            }
        }
    }

}

void App::UpdateInteractions() {
    ImGuiIO& io = ImGui::GetIO();

    if (placement_.active) {
        UpdatePlacementInteraction();
        UpdateSelectionInteraction();  // allow selecting existing objects while not clicking to place? no-op mostly
    } else if (activeTool_ == ToolType::Entity) {
        UpdateEntityToolInteraction();
    } else {
        // Selection tool: gizmo first, then links, then picking
        UpdateGizmoInteraction();
        UpdateEntityLinkInteraction();
        UpdateSelectionInteraction();
        UpdateBlockToolInteraction();
        UpdateClipToolInteraction();
        UpdateVertexToolInteraction();
    }

    prevLeftDown_ = io.MouseDown[0];
    prevRightDown_ = io.MouseDown[1];
}

// --- Viewport helpers -------------------------------------------------------

Viewport* App::HoveredViewport() {
    if (vp3D_ && vp3D_->hovered()) return vp3D_.get();
    if (vpTop_ && vpTop_->hovered()) return vpTop_.get();
    if (vpFront_ && vpFront_->hovered()) return vpFront_.get();
    if (vpSide_ && vpSide_->hovered()) return vpSide_.get();
    return nullptr;
}

Viewport* App::ViewportOfType(Viewport::Type t) {
    switch (t) {
        case Viewport::Type::Perspective3D: return vp3D_.get();
        case Viewport::Type::TopXY: return vpTop_.get();
        case Viewport::Type::FrontYZ: return vpFront_.get();
        case Viewport::Type::SideXZ: return vpSide_.get();
    }
    return vp3D_.get();
}

glm::vec3 App::SnapToGrid(const glm::vec3& p) const {
    float s = (float)std::max(1, gridSnap_);
    return glm::vec3(std::round(p.x / s) * s,
                     std::round(p.y / s) * s,
                     std::round(p.z / s) * s);
}

// Unproject a viewport-local pixel onto the view's ground plane
// (Top: z=0, Front: y=0, Side: x=0, 3D: z=0).
glm::vec3 App::MouseToWorldOnPlane(const glm::vec2& local, const Viewport& vp) const {
    ImVec2 cs = vp.contentSize();
    float w = std::max(1.f, cs.x);
    float h = std::max(1.f, cs.y);
    float ndcX = (2.f * local.x) / w - 1.f;
    float ndcY = 1.f - (2.f * local.y) / h;

    glm::mat4 invProj = glm::inverse(vp.GetProjMatrix());
    glm::vec4 viewPos = invProj * glm::vec4(ndcX, ndcY, -1.f, 1.f);
    if (viewPos.w == 0.f) return vp.eye;
    viewPos /= viewPos.w;
    glm::vec4 worldPos = glm::inverse(vp.GetViewMatrix()) * viewPos;
    if (worldPos.w == 0.f) return vp.target;
    worldPos /= worldPos.w;

    glm::vec3 rayOrigin = vp.type() == Viewport::Type::Perspective3D ? vp.eye : glm::vec3(worldPos);
    glm::vec3 rayDir;
    if (vp.type() == Viewport::Type::Perspective3D) {
        rayDir = glm::normalize(glm::vec3(worldPos) - vp.eye);
    } else {
        // Orthographic: direction is the view forward axis
        glm::vec3 fwd = vp.target - vp.eye;
        if (glm::length(fwd) < 1e-5f) fwd = glm::vec3(0.f, 0.f, -1.f);
        rayDir = glm::normalize(fwd);
    }

    glm::vec3 planeNormal, planePoint;
    if (vp.type() == Viewport::Type::FrontYZ) {
        // Front view looks along X: its picture plane is x = 0
        planeNormal = glm::vec3(1.f, 0.f, 0.f);
        planePoint = glm::vec3(0.f, 0.f, 0.f);
    } else if (vp.type() == Viewport::Type::SideXZ) {
        // Side view looks along Y: its picture plane is y = 0
        planeNormal = glm::vec3(0.f, 1.f, 0.f);
        planePoint = glm::vec3(0.f, 0.f, 0.f);
    } else {
        planeNormal = glm::vec3(0.f, 0.f, 1.f);
        planePoint = glm::vec3(0.f, 0.f, 0.f);
    }

    float denom = glm::dot(planeNormal, rayDir);
    if (std::abs(denom) < 1e-6f) {
        return vp.type() == Viewport::Type::Perspective3D ? vp.target : glm::vec3(worldPos);
    }
    float t = glm::dot(planeNormal, planePoint - rayOrigin) / denom;
    if (vp.type() == Viewport::Type::Perspective3D && t < 0.f) {
        // Looking away from the ground plane: use a point in front of camera
        return vp.eye + rayDir * 256.f;
    }
    return rayOrigin + rayDir * t;
}

glm::vec3 App::MouseToWorldForPlacement(const glm::vec2& local, const Viewport& vp) const {
    ImVec2 cs = vp.contentSize();
    const float w = std::max(1.f, cs.x);
    const float h = std::max(1.f, cs.y);
    const float ndcX = (2.f * local.x) / w - 1.f;
    const float ndcY = 1.f - (2.f * local.y) / h;
    glm::vec4 viewPos = glm::inverse(vp.GetProjMatrix()) * glm::vec4(ndcX, ndcY, -1.f, 1.f);
    if (std::abs(viewPos.w) < 1e-6f) return MouseToWorldOnPlane(local, vp);
    viewPos /= viewPos.w;
    glm::vec4 worldPos = glm::inverse(vp.GetViewMatrix()) * viewPos;
    if (std::abs(worldPos.w) < 1e-6f) return MouseToWorldOnPlane(local, vp);
    worldPos /= worldPos.w;

    glm::vec3 rayOrigin = vp.type() == Viewport::Type::Perspective3D ? vp.eye : glm::vec3(worldPos);
    glm::vec3 rayDir = vp.type() == Viewport::Type::Perspective3D
        ? glm::normalize(glm::vec3(worldPos) - vp.eye)
        : glm::normalize(vp.target - vp.eye);
    float nearestT = std::numeric_limits<float>::max();
    glm::vec3 hit(0.f);
    for (const Brush& brush : brushes_) {
        float enter = -std::numeric_limits<float>::max();
        float leave = std::numeric_limits<float>::max();
        bool intersects = true;
        for (const Plane& plane : brush.planes) {
            const float numer = plane.dist - glm::dot(plane.normal, rayOrigin);
            const float denom = glm::dot(plane.normal, rayDir);
            if (std::abs(denom) < 1e-6f) {
                if (numer < 0.f) { intersects = false; break; }
                continue;
            }
            const float t = numer / denom;
            if (denom < 0.f) enter = std::max(enter, t);
            else leave = std::min(leave, t);
            if (enter > leave) { intersects = false; break; }
        }
        const float t = enter >= 0.f ? enter : leave;
        if (intersects && t >= 0.f && t < nearestT) {
            nearestT = t;
            hit = rayOrigin + rayDir * t;
        }
    }
    return nearestT < std::numeric_limits<float>::max() ? hit : MouseToWorldOnPlane(local, vp);
}

float App::HighestBrushSurfaceZ(float x, float y, float fallbackZ) const {
    float highest = fallbackZ;
    bool found = false;
    for (const Brush& brush : brushes_) {
        for (const Plane& plane : brush.planes) {
            if (plane.normal.z < 0.5f) continue;
            const float z = (plane.dist - plane.normal.x * x - plane.normal.y * y) / plane.normal.z;
            if (z > fallbackZ + 0.5f) continue;
            if (found && z <= highest) continue;
            const glm::vec3 surface(x, y, z);
            // The plane normal points out of the solid; a point just below a
            // top face must still be inside this brush.
            if (!brush.Contains(surface - glm::vec3(0.f, 0.f, 0.25f), 0.05f)) continue;
            highest = z;
            found = true;
        }
    }
    return highest;
}

// --- Placement --------------------------------------------------------------

void App::BeginPlacement(PlacementKind kind, const std::string& label, const std::string& entityClass) {
    placement_.active = true;
    placement_.kind = kind;
    placement_.label = label;
    placement_.entityClass = entityClass;
    hasPlacementPos_ = false;
    blockTool_.active = false;
    clipTool_.active = false;
    fprintf(stderr, "Placement mode: %s%s%s\n", label.c_str(),
            entityClass.empty() ? "" : " -> ", entityClass.c_str());
}

void App::CancelPlacement() {
    placement_.active = false;
    placement_.kind = PlacementKind::None;
    placement_.label.clear();
    placement_.entityClass.clear();
    hasPlacementPos_ = false;
}

std::string App::ResolveEntityClass(const std::vector<std::string>& candidates) const {
    for (const auto& c : candidates) {
        if (fgdLoaded_ && FindEntity(fgdDoc_, c)) return c;
    }
    return candidates.empty() ? std::string() : candidates.front();
}

glm::vec3 App::PlacementPosition() const {
    return placementPos_;
}

void App::UpdatePlacementInteraction() {
    ImGuiIO& io = ImGui::GetIO();
    bool rightPressed = io.MouseDown[1] && !prevRightDown_;
    if (rightPressed) {
        CancelPlacement();
        return;
    }

    Viewport* hv = HoveredViewport();
    if (hv) {
        glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
        const glm::vec3 visibleHit = MouseToWorldForPlacement(local, *hv);
        glm::vec3 world = visibleHit;
        world = SnapToGrid(world);
        if (placement_.kind == PlacementKind::Entity && snapEntitiesToTopSurface_) {
            // Only choose top faces at or below the surface actually hit by
            // the cursor. This skips ceilings and upper floors behind the
            // visible layer while still lifting props out of lower layers.
            const float surfaceZ = HighestBrushSurfaceZ(world.x, world.y, visibleHit.z + 0.5f);
            PlacedEntity preview;
            preview.className = placement_.entityClass.empty() ? "info_null" : placement_.entityClass;
            // Placement origins are centered for editor previews. Use the
            // stable preview half-height here instead of model hitboxes,
            // which can have unusual local origins and send a placed prop
            // below the visible map surface.
            world.z = surfaceZ + EntityPreviewExtent(preview).z;
        }
        placementPos_ = world;
        placementView_ = hv->type();
        hasPlacementPos_ = true;

        bool leftPressed = io.MouseDown[0] && !prevLeftDown_;
        if (leftPressed) {
            const std::string mat = DefaultMaterial();
            if (placement_.kind == PlacementKind::BrushWall || placement_.kind == PlacementKind::BrushCube) {
                glm::vec3 minP, maxP;
                if (placement_.kind == PlacementKind::BrushCube) {
                    float hsz = 32.f;
                    if (hv->type() == Viewport::Type::TopXY || hv->type() == Viewport::Type::Perspective3D) {
                        minP = glm::vec3(world.x - hsz, world.y - hsz, world.z);
                        maxP = glm::vec3(world.x + hsz, world.y + hsz, world.z + 64.f);
                    } else {
                        minP = world - glm::vec3(hsz);
                        maxP = world + glm::vec3(hsz);
                    }
                } else {
                    // Wall panels: 128 x 16 x 128, oriented to the view
                    if (hv->type() == Viewport::Type::FrontYZ) {
                        minP = glm::vec3(world.x - 8.f, world.y - 64.f, world.z - 64.f);
                        maxP = glm::vec3(world.x + 8.f, world.y + 64.f, world.z + 64.f);
                    } else {
                        minP = glm::vec3(world.x - 64.f, world.y - 8.f, world.z - 64.f);
                        maxP = glm::vec3(world.x + 64.f, world.y + 8.f, world.z + 64.f);
                    }
                    if (hv->type() == Viewport::Type::TopXY || hv->type() == Viewport::Type::Perspective3D) {
                        // Stand the wall on the ground plane in Top/3D views
                        minP.z = world.z;
                        maxP.z = world.z + 128.f;
                    }
                }
                CreateBoxBrush(minP, maxP, mat);
                fprintf(stderr, "Placed %s brush: (%.0f %.0f %.0f)-(%.0f %.0f %.0f) mat=%s\n",
                        placement_.label.c_str(), minP.x, minP.y, minP.z, maxP.x, maxP.y, maxP.z, mat.c_str());
                // Hammer-style: keep placement active for rapid building,
                // but the ghost follows the cursor so the user can place again.
            } else if (placement_.kind == PlacementKind::Entity) {
                glm::vec3 origin = world;
                std::string cls = placement_.entityClass;  // may be empty for a "blank" entity
                if (cls.empty()) cls = "info_null";  // replace this class in Properties
                const int cubeType = placement_.cubeType;
                auto idHolder = std::make_shared<uint32_t>(0);
                undoStack_.Push(std::make_unique<LambdaCommand<
                    std::function<void()>,
                    std::function<void()>>>(
                    [this, origin, cls, cubeType, idHolder]() {
                        *idHolder = AddEntity(origin, cls);
                        if (cls == "prop_weighted_cube") {
                            auto& kvs = entityKeyValues_[*idHolder];
                            auto setKv = [&](const char* key, const char* value) {
                                for (auto& kv : kvs) if (kv.first == key) { kv.second = value; return; }
                                kvs.emplace_back(key, value);
                            };
                            setKv("cube_type", std::to_string(cubeType).c_str());
                            setKv("use_new_skin_method", "1");
                        }
                    },
                    [this, idHolder]() {
                        RemoveEntity(*idHolder);
                    },
                    "Place Entity"));
                CancelPlacement();  // entity placement is one-shot
                setActiveTool(ToolType::Selection);
            }
        }
    } else {
        hasPlacementPos_ = false;
    }
}

// --- Selection / picking ----------------------------------------------------

static glm::vec3 EntityPreviewExtent(const App::PlacedEntity& ent) {
    if (ent.className == "prop_weighted_cube" || ent.className == "prop_monster_box")
        return glm::vec3(32.f);
    if (ent.className == "trigger_catapult") return glm::vec3(16.f, 48.f, 4.f);
    if (ent.className == "prop_dynamic" && ent.targetname.rfind("faithplate_", 0) == 0)
        return glm::vec3(64.f, 64.f, 20.f);
    if (ent.className == "info_target" && ent.targetname.rfind("faithplate_", 0) == 0)
        return glm::vec3(8.f);
    if (ent.className == "prop_testchamber_door") return glm::vec3(64.f, 8.f, 64.f);
    if (ent.className.find("door") != std::string::npos) return glm::vec3(32.f, 6.f, 48.f);
    if (ent.className == "prop_floor_button") return glm::vec3(24.f, 24.f, 4.f);
    if (ent.className == "prop_button") return glm::vec3(10.f, 10.f, 8.f);
    if (ent.className.find("funnel") != std::string::npos) return glm::vec3(24.f, 24.f, 24.f);
    if (ent.className.find("light_bridge") != std::string::npos ||
        ent.className == "prop_wall_projector") return glm::vec3(32.f, 8.f, 12.f);
    if (ent.className.find("laser") != std::string::npos) return glm::vec3(12.f, 12.f, 12.f);
    return glm::vec3(16.f);
}

static glm::vec3 EntityAngles(const App::PlacedEntity& ent,
                              const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& keyValues) {
    if (auto it = keyValues.find(ent.id); it != keyValues.end())
        for (const auto& kv : it->second) if (kv.first == "angles") {
            // VMF angles are Pitch Yaw Roll; SourceTransform owns the
            // Source coordinate/order conventions so every renderer path agrees.
            const SourceTransform::Angles parsed = SourceTransform::ParseAngles(kv.second);
            return glm::vec3(parsed.pitch, parsed.yaw, parsed.roll);
        }
    return glm::vec3(0.f);
}

static glm::mat4 EntityTransform(const glm::vec3& origin, const glm::vec3& angles) {
    // Z-up right-handed Source orientation: Rz(yaw) * Ry(pitch) * Rx(roll).
    // The editor renders in Source's own basis, so the basis similarity is
    // identity; it remains explicit for any future coordinate conversion.
    return SourceTransform::EntityWorldTransform(origin, angles);
}

static glm::mat4 EntityModelTransform(const App::PlacedEntity& ent, const glm::vec3& angles,
                                      const std::string& modelPath = {}) {
    // Portal 2 .mdl meshes and VMF entity angles both use +X as forward in
    // Source's Z-up space. Apply no ad-hoc model roll; any model authored on
    // another axis is handled by SourceTransform::ModelAxisCorrection.
    (void)modelPath;
    return SourceTransform::EntityWorldTransform(ent.origin, angles);
}

static std::vector<glm::vec3> EntityPreviewCorners(const App::PlacedEntity& ent,
                                                   const glm::vec3& angles,
                                                   const AABB& local) {
    const glm::mat4 transform = EntityModelTransform(ent, angles);
    std::vector<glm::vec3> corners;
    for (const auto& corner : local.Corners())
        corners.emplace_back(transform * glm::vec4(corner, 1.f));
    return corners;
}

static uint32_t FaithPlateVisualId(const std::vector<App::PlacedEntity>& entities,
                                   const std::vector<IOLink>& links,
                                   const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& keyValues,
                                   uint32_t triggerId) {
    // Prefer the VMF output connection. It survives entity ID compaction when
    // a map is saved and reopened, and it continues to work after renaming.
    for (const auto& link : links) {
        if (link.srcEntityId != triggerId || link.srcOutput != "OnCatapulted" ||
            link.dstInput != "SetAnimation") continue;
        for (const auto& entity : entities) {
            if (entity.id != link.dstEntityId || entity.className != "prop_dynamic") continue;
            auto kvs = keyValues.find(entity.id);
            if (kvs == keyValues.end()) continue;
            for (const auto& [key, value] : kvs->second)
                if (key == "model" && value.find("faith_plate.mdl") != std::string::npos)
                    return entity.id;
        }
    }
    // Older maps from this editor may not contain the animation connection.
    const std::string legacyName = "faithplate_" + std::to_string(triggerId) + "_model";
    for (const auto& entity : entities)
        if (entity.className == "prop_dynamic" && entity.targetname == legacyName)
            return entity.id;
    return 0;
}

static uint32_t FaithPlateTargetId(const std::vector<App::PlacedEntity>& entities,
                                   const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& keyValues,
                                   uint32_t triggerId) {
    std::string targetName;
    if (auto kvs = keyValues.find(triggerId); kvs != keyValues.end()) {
        for (const auto& [key, value] : kvs->second)
            if (key == "launchTarget") { targetName = value; break; }
    }
    if (targetName.empty()) return 0;
    for (const auto& entity : entities)
        if (entity.className == "info_target" && entity.targetname == targetName) return entity.id;
    return 0;
}

static std::vector<uint32_t> FaithPlatePartnerIds(
        const std::vector<App::PlacedEntity>& entities, const std::vector<IOLink>& links,
        const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& keyValues,
        uint32_t triggerId) {
    return {FaithPlateVisualId(entities, links, keyValues, triggerId),
            FaithPlateTargetId(entities, keyValues, triggerId)};
}

static uint32_t FaithPlateOwnerId(
        const std::vector<App::PlacedEntity>& entities, const std::vector<IOLink>& links,
        const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& keyValues,
        uint32_t entityId) {
    for (const auto& entity : entities) {
        if (entity.id == entityId && entity.className == "trigger_catapult") return entityId;
        if (entity.className != "trigger_catapult") continue;
        for (uint32_t partnerId : FaithPlatePartnerIds(entities, links, keyValues, entity.id))
            if (partnerId == entityId) return entity.id;
    }
    return entityId;
}

uint32_t App::PickEntity(Viewport& vp, const glm::vec2& local, float threshold) const {
    uint32_t bestId = 0;
    float bestScore = std::numeric_limits<float>::max();
    for (const auto& e : entities_) {
        const auto corners = EntityPreviewCorners(e, EntityAngles(e, entityKeyValues_), EntityLocalBounds(e));
        float minX = std::numeric_limits<float>::max();
        float minY = std::numeric_limits<float>::max();
        float maxX = -std::numeric_limits<float>::max();
        float maxY = -std::numeric_limits<float>::max();
        bool valid = true;
        for (const glm::vec3& corner : corners) {
            const glm::vec2 projected = vp.ProjectLocal(corner);
            if (!std::isfinite(projected.x) || !std::isfinite(projected.y) ||
                std::abs(projected.x) > 1e5f || std::abs(projected.y) > 1e5f) {
                valid = false;
                break;
            }
            minX = std::min(minX, projected.x);
            minY = std::min(minY, projected.y);
            maxX = std::max(maxX, projected.x);
            maxY = std::max(maxY, projected.y);
        }
        if (!valid) continue;

        const float dx = std::max({minX - local.x, 0.f, local.x - maxX});
        const float dy = std::max({minY - local.y, 0.f, local.y - maxY});
        const float edgeDistance = std::sqrt(dx * dx + dy * dy);
        if (edgeDistance > threshold) continue;

        // Prefer a preview containing the cursor, then the nearest entity origin
        // when two visible previews overlap (common around puzzle mechanisms).
        const glm::vec2 center = vp.ProjectLocal(e.origin);
        const float centerDistance = glm::length(center - local);
        const float score = edgeDistance * 2048.f + centerDistance;
        if (score < bestScore) {
            bestScore = score;
            bestId = FaithPlateOwnerId(entities_, entityIO_.links(), entityKeyValues_, e.id);
        }
    }
    return bestId;
}

uint32_t App::PickBrush(Viewport& vp, const glm::vec2& local) const {
    // Iterate from most recently added (front) to oldest
    for (auto it = brushes_.rbegin(); it != brushes_.rend(); ++it) {
        AABB box = it->ComputeBounds();
        if (box.IsEmpty()) continue;
        auto corners = box.Corners();
        glm::vec2 proj[8];
        bool ok = true;
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (int i = 0; i < 8; ++i) {
            proj[i] = vp.ProjectLocal(corners[i]);
            if (proj[i].x < -1e5f || proj[i].x > 1e5f) { ok = false; break; }
            minX = std::min(minX, proj[i].x); maxX = std::max(maxX, proj[i].x);
            minY = std::min(minY, proj[i].y); maxY = std::max(maxY, proj[i].y);
        }
        if (!ok) continue;
        // Face-interior pick: mouse inside the projected 2D bounding box.
        if (local.x >= minX && local.x <= maxX && local.y >= minY && local.y <= maxY) return it->id;
        if (vp.type() == Viewport::Type::Perspective3D) {
            // In 3D view also snap to nearby projected edges for precise grabbing.
            int edges[12][2] = {{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
            for (auto& e : edges) {
                glm::vec2 d = proj[e[1]] - proj[e[0]];
                float len2 = glm::dot(d, d);
                float t = len2 > 0.f ? glm::clamp(glm::dot(local - proj[e[0]], d) / len2, 0.f, 1.f) : 0.f;
                if (glm::length(local - (proj[e[0]] + d * t)) < 8.f) return it->id;
            }
        }
    }
    return 0;
}

bool App::UpdateSelectionInteraction() {
    if (placement_.active) return false;
    if (activeTool_ != ToolType::Selection) return false;
    ImGuiIO& io = ImGui::GetIO();
    bool leftPressed = io.MouseDown[0] && !prevLeftDown_;
    if (gizmo_.dragging || linkDragging_) return false;

    Viewport* hv = HoveredViewport();
    if (!hv) return false;
    glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);

    if (io.MouseDown[1] && !prevRightDown_) {
        uint32_t id = PickEntity(*hv, local, 16.f);
        if (id) {
            selection_.Clear();
            selection_.Select(id);
            selectedEntityId_ = id;
            for (const auto& e : entities_) if (e.id == id) selectedEntityClass_ = e.className;
            return true;
        }
    }
    if (!leftPressed) return false;
    bool shift = io.KeyShift;
    uint32_t entId = PickEntity(*hv, local, 16.f);
    if (entId != 0) {
        if (shift) selection_.Toggle(entId);
        else { selection_.Clear(); selection_.Select(entId); }
        selectedEntityId_ = entId;
        for (const auto& e : entities_) {
            if (e.id == entId) { selectedEntityClass_ = e.className; break; }
        }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            entityPropertiesRequested_ = true;
        return true;
    }
    uint32_t brushId = PickBrush(*hv, local);
    if (brushId != 0) {
        if (shift) selection_.Toggle(brushId);
        else { selection_.Clear(); selection_.Select(brushId); }
        selectedEntityId_ = 0;
        gizmo_.targetId = 0;
        return true;
    }
    // Keep right-click as a quick entity selection gesture. Double left-click
    // opens the property editor after the normal first-click selection.
    if (io.MouseDown[1] && !prevRightDown_) {
        uint32_t rEnt = PickEntity(*hv, local, 16.f);
        if (rEnt != 0) {
            selection_.Clear();
            selection_.Select(rEnt);
            selectedEntityId_ = rEnt;
            for (const auto& e : entities_) {
                if (e.id == rEnt) { selectedEntityClass_ = e.className; break; }
            }
            gizmo_.targetId = 0;
            return true;
        }
    }
    if (!shift) {
        selection_.Clear();
        selectedEntityId_ = 0;
        gizmo_.targetId = 0;
    }
    return false;
}

bool App::UpdateEntityToolInteraction() {
    if (activeTool_ != ToolType::Entity) return false;
    ImGuiIO& io = ImGui::GetIO();
    Viewport* hv = HoveredViewport();
    if (hv) {
        glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
        glm::vec3 world = SnapToGrid(MouseToWorldForPlacement(local, *hv));
        placementPos_ = world;
        placementView_ = hv->type();
        hasPlacementPos_ = true;
        if (!selectedEntityClass_.empty() &&
            io.MouseDown[0] && !prevLeftDown_) {
            std::string cls = selectedEntityClass_;
            glm::vec3 origin = world;
            auto idHolder = std::make_shared<uint32_t>(0);
            undoStack_.Push(std::make_unique<LambdaCommand<
                std::function<void()>,
                std::function<void()>>>(
                [this, origin, cls, idHolder]() {
                    *idHolder = AddEntity(origin, cls);
                },
                [this, idHolder]() {
                    RemoveEntity(*idHolder);
                },
                "Place Entity"));
        }
    } else {
        hasPlacementPos_ = false;
    }
    return false;
}

void App::DeleteSelection() {
    if (selection_.Count() == 0) return;
    auto ids = selection_.GetSelected();
    std::vector<size_t> brushIndices;
    for (uint32_t id : ids) {
        for (size_t i = 0; i < brushes_.size(); ++i) {
            if (brushes_[i].id == id) { brushIndices.push_back(i); break; }
        }
    }
    std::sort(brushIndices.begin(), brushIndices.end(), std::greater<size_t>());
    std::vector<uint32_t> entIds;
    for (uint32_t id : ids) {
        for (const auto& e : entities_) {
            if (e.id == id) { entIds.push_back(id); break; }
        }
    }
    if (brushIndices.empty() && entIds.empty()) return;

    auto removedBrushes = std::make_shared<std::vector<Brush>>();
    for (size_t idx : brushIndices) removedBrushes->push_back(brushes_[idx]);
    // Include the generated Faith Plate mesh whenever its invisible launch
    // trigger is deleted; the two entities form one user-facing object.
    for (uint32_t id : std::vector<uint32_t>(entIds)) {
        for (const auto& entity : entities_) if (entity.id == id && entity.className == "trigger_catapult") {
            for (uint32_t partnerId : FaithPlatePartnerIds(entities_, entityIO_.links(), entityKeyValues_, id))
                if (partnerId != 0) entIds.push_back(partnerId);
        }
    }
    std::sort(entIds.begin(), entIds.end());
    entIds.erase(std::unique(entIds.begin(), entIds.end()), entIds.end());

    auto removedEntities = std::make_shared<std::vector<PlacedEntity>>();
    auto removedEntityKvs = std::make_shared<std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>>();
    const auto removedLinks = std::make_shared<std::vector<IOLink>>(entityIO_.links());
    for (uint32_t id : entIds) {
        for (const auto& e : entities_) if (e.id == id) removedEntities->push_back(e);
        if (auto kv = entityKeyValues_.find(id); kv != entityKeyValues_.end())
            (*removedEntityKvs)[id] = kv->second;
    }

    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>,
        std::function<void()>>>(
        [this, brushIndices, removedEntities]() {
            for (size_t idx : brushIndices) {
                if (idx < brushes_.size()) brushes_.erase(brushes_.begin() + (std::ptrdiff_t)idx);
            }
            for (const auto& e : *removedEntities) RemoveEntity(e.id);
            selection_.Clear();
            selectedEntityId_ = 0;
        },
        [this, removedBrushes, removedEntities, removedEntityKvs, removedLinks]() {
            for (const auto& b : *removedBrushes) { brushes_.push_back(b); selection_.Select(b.id); }
            for (const auto& e : *removedEntities) {
                entities_.push_back(e);
                selection_.Select(e.id);
            }
            for (const auto& [id, kvs] : *removedEntityKvs) entityKeyValues_[id] = kvs;
            entityIO_.Clear();
            for (const auto& link : *removedLinks) entityIO_.AddLink(link);
        },
        "Delete Selection"));

    fprintf(stderr, "Deleted %zu brush(es), %zu entity(ies)\n",
            brushIndices.size(), removedEntities->size());
}

bool App::UpdateBlockToolInteraction() {
    if (activeTool_ != ToolType::Block) {
        return false;
    }
    ImGuiIO& io = ImGui::GetIO();
    Viewport* hv = HoveredViewport();
    bool leftDown = io.MouseDown[0];
    bool leftPressed = leftDown && !prevLeftDown_;

    if (leftPressed && hv && hv->type() != Viewport::Type::Perspective3D) {
        glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
        glm::vec3 world = SnapToGrid(MouseToWorldOnPlane(local, *hv));
        blockTool_.active = true;
        blockTool_.viewType = hv->type();
        blockTool_.dragStart = world;
        blockTool_.dragEnd = world;
        // Extrusion along the view axis
        float halfT = blockThickness_ * 0.5f;
        if (hv->type() == Viewport::Type::TopXY) {
            blockTool_.minZ = glm::vec3(0.f, 0.f, world.z);
            blockTool_.maxZ = glm::vec3(0.f, 0.f, world.z + blockThickness_);
        } else if (hv->type() == Viewport::Type::FrontYZ) {
            blockTool_.minZ = glm::vec3(world.x - halfT, 0.f, 0.f);
            blockTool_.maxZ = glm::vec3(world.x + halfT, 0.f, 0.f);
        } else {
            blockTool_.minZ = glm::vec3(0.f, world.y - halfT, 0.f);
            blockTool_.maxZ = glm::vec3(0.f, world.y + halfT, 0.f);
        }
        return true;
    }

    if (blockTool_.active) {
        if (leftDown && hv && hv->type() == blockTool_.viewType) {
            glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
            blockTool_.dragEnd = SnapToGrid(MouseToWorldOnPlane(local, *hv));
        }
        // Commit on release
        if (!leftDown) {
            CommitBlockBrush();
        }
        return true;
    }
    return false;
}

// --- Texture pipeline -------------------------------------------------------

unsigned int App::GetTextureGL(const std::string& name) {
    auto it = glTextures_.find(name);
    if (it != glTextures_.end()) return it->second;
    unsigned int tex = 0;

    std::vector<unsigned char> bytes;
    std::string vtfPath = "materials/" + name + ".vtf";
    if (vpkMount_.IsOpen()) {
        auto data = vpkMount_.ReadEntry(vtfPath);
        if (!data && dlcVpk_.IsOpen()) data = dlcVpk_.ReadEntry(vtfPath);
        if (data) bytes = std::move(*data);
    }
    if (bytes.empty() && !portal2Dir_.empty()) {
        // Loose file fallback (mods / loose materials)
        const std::filesystem::path candidates[] = {
            portal2Dir_ / "portal2" / vtfPath,
            portal2Dir_ / "hl2" / vtfPath,
            portal2Dir_ / vtfPath,
        };
        for (const auto& c : candidates) {
            std::error_code ec;
            if (std::filesystem::exists(c, ec)) {
                std::ifstream f(c, std::ios::binary | std::ios::ate);
                if (f) {
                    std::streamsize sz = f.tellg();
                    if (sz > 0) {
                        bytes.resize((size_t)sz);
                        f.seekg(0);
                        f.read(reinterpret_cast<char*>(bytes.data()), sz);
                    }
                }
                if (!bytes.empty()) break;
            }
        }
    }

    if (!bytes.empty()) {
        VTFImage img = DecodeVTF(bytes);
        if (img.ok()) {
            textureDims_[name] = {img.width, img.height};
            // Downscale to max 256 for editing previews
            const int maxDim = 256;
            int dstW = img.width, dstH = img.height;
            if (img.width > maxDim || img.height > maxDim) {
                float s = (float)maxDim / (float)std::max(img.width, img.height);
                dstW = std::max(1, (int)(img.width * s));
                dstH = std::max(1, (int)(img.height * s));
            }
            std::vector<unsigned char> pixels((size_t)dstW * dstH * 4);
            if (dstW == img.width && dstH == img.height) {
                pixels = img.rgba;
            } else {
                for (int y = 0; y < dstH; ++y) {
                    int sy0 = y * img.height / dstH;
                    int sy1 = std::max(sy0 + 1, (y + 1) * img.height / dstH);
                    for (int x = 0; x < dstW; ++x) {
                        int sx0 = x * img.width / dstW;
                        int sx1 = std::max(sx0 + 1, (x + 1) * img.width / dstW);
                        uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
                        for (int sy = sy0; sy < sy1; ++sy) {
                            const unsigned char* row = &img.rgba[((size_t)sy * img.width) * 4];
                            for (int sx = sx0; sx < sx1; ++sx) {
                                r += row[sx * 4 + 0]; g += row[sx * 4 + 1];
                                b += row[sx * 4 + 2]; a += row[sx * 4 + 3]; ++n;
                            }
                        }
                        if (n == 0) n = 1;
                        size_t o = ((size_t)y * dstW + x) * 4;
                        pixels[o + 0] = (unsigned char)(r / n);
                        pixels[o + 1] = (unsigned char)(g / n);
                        pixels[o + 2] = (unsigned char)(b / n);
                        pixels[o + 3] = (unsigned char)(a / n);
                    }
                }
            }
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dstW, dstH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x2901 /*GL_REPEAT*/);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x2901 /*GL_REPEAT*/);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    }

    glTextures_[name] = tex;
    return tex;
}

void App::ClearTextureCache() {
    for (auto& kv : glTextures_) {
        if (kv.second != 0) {
            GLuint t = kv.second;
            glDeleteTextures(1, &t);
        }
    }
    glTextures_.clear();
    textureDims_.clear();
}

void App::ApplyTextureToSelection(int faceSel) {
    if (selectedTexture_.empty()) {
        textureStatus_ = "No texture selected.";
        return;
    }
    const auto& sel = selection_.GetSelected();
    if (sel.empty()) {
        textureStatus_ = "Select one or more brushes first.";
        return;
    }

    struct BrushChange {
        size_t index;
        std::vector<std::string> before;
        std::vector<std::string> after;
    };
    auto changes = std::make_shared<std::vector<BrushChange>>();
    int affected = 0;
    int faces = 0;
    for (size_t i = 0; i < brushes_.size(); ++i) {
        Brush& b = brushes_[i];
        if (!sel.count(b.id)) continue;
        if (b.faceTextures.size() < b.planes.size()) {
            b.faceTextures.resize(b.planes.size(), DefaultMaterial());
        }
        BrushChange c;
        c.index = i;
        c.before = b.faceTextures;
        c.after = b.faceTextures;
        if (faceSel == 0) {
            for (auto& t : c.after) t = selectedTexture_;
            faces += (int)c.after.size();
        } else {
            int fi = faceSel - 1;
            if (fi >= 0 && fi < (int)c.after.size()) {
                c.after[fi] = selectedTexture_;
                faces++;
            }
        }
        b.faceTextures = c.after;
        changes->push_back(std::move(c));
        affected++;
    }
    if (affected == 0) {
        textureStatus_ = "No selected brushes found.";
        return;
    }

    std::string texName = selectedTexture_;
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>,
        std::function<void()>>>(
        [this, changes]() {
            for (const auto& c : *changes) {
                if (c.index < brushes_.size()) brushes_[c.index].faceTextures = c.after;
            }
        },
        [this, changes]() {
            for (const auto& c : *changes) {
                if (c.index < brushes_.size()) brushes_[c.index].faceTextures = c.before;
            }
        },
        "Apply Texture"));

    textureStatus_ = "Applied '" + texName + "' to " + std::to_string(affected) +
                     " brush(es), " + std::to_string(faces) + " face(s).";
    fprintf(stderr, "Texture applied: %s -> %d brush(es), %d face(s)\n",
            texName.c_str(), affected, faces);
}

void App::RenderTopBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Map", "Ctrl+N")) {
                RequestNewMap();
            }
            if (ImGui::MenuItem("Open...", "Ctrl+O")) { openFileDialog_ = true; }
            if (ImGui::MenuItem("Save", "Ctrl+S")) { SaveCurrentMap(); }
            if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) { saveFileDialog_ = true; }
            if (ImGui::MenuItem("Settings...")) settingsWindowOpen_ = true;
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
            }
            if (ImGui::MenuItem("Entity Tool", "5")) setActiveTool(ToolType::Entity);
            ImGui::Separator();
            if (ImGui::MenuItem("Delete Selected", "Del", nullptr, selection_.Count() > 0)) DeleteSelection();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Grid", nullptr, &showGrid_);
            ImGui::MenuItem("Axes", nullptr, &showAxes_);
            if (ImGui::MenuItem("Frame Selection", "F", nullptr, selection_.Count() > 0)) FrameSelection();
            ImGui::Separator();
            ImGui::MenuItem("Wireframe", nullptr, &showWireframe_);
            if (ImGui::MenuItem("Cordon Bounds", nullptr, &cordonEnabled_)) {}
            ImGui::Separator();
            ImGui::MenuItem("Texture Applier", nullptr, &textureApplierOpen_);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Assets")) {
            if (ImGui::MenuItem("Auto-detect Portal 2")) { AutoDetectPortal2(); LoadFGD(); LoadTextures(); }
            if (ImGui::MenuItem("Load FGD...")) { openFileDialog_ = true; }
            if (ImGui::MenuItem("Reload Textures")) { LoadTextures(); }
            if (ImGui::MenuItem("Texture Applier")) { textureApplierOpen_ = true; }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Map")) {
            if (ImGui::MenuItem("Run Map", "F9")) { OpenCompileDialog(); }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Mode")) {
            bool beginner = (editorMode_ == EditorMode::Beginner);
            bool advanced = (editorMode_ == EditorMode::Advanced);
            if (ImGui::MenuItem("Beginner", nullptr, &beginner)) setEditorMode(EditorMode::Beginner);
            if (ImGui::MenuItem("Advanced", nullptr, &advanced)) setEditorMode(EditorMode::Advanced);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            ImGui::TextDisabled("Viewport controls");
            ImGui::BulletText("3D: hold RMB and move mouse to look");
            ImGui::BulletText("3D: hold RMB + WASD to fly; Q/E down/up");
            ImGui::BulletText("3D: mouse wheel zooms; Shift moves faster");
            ImGui::BulletText("2D: wheel zooms to cursor; middle drag pans");
            ImGui::BulletText("F frames the selected object in 3D");
            ImGui::Separator();
            ImGui::TextDisabled("Editing");
            ImGui::BulletText("Click a palette item, then click a viewport");
            ImGui::BulletText("Faith Plate: select it to edit the launch target in Properties");
            ImGui::BulletText("Esc cancels placement; Ctrl+Z/Y undo/redo");
            ImGui::BulletText("Ctrl+S saves; F9 compiles and runs the map");
            ImGui::Separator();
            if (ImGui::MenuItem("Open Base Map")) {
                LoadBaseMap();
            }
            ImGui::MenuItem("About", nullptr, nullptr, false);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Texture Applier", "F7", &textureApplierOpen_)) {}
        if (ImGui::MenuItem("Run Map", "F9")) { OpenCompileDialog(); }
        ImGui::EndMainMenuBar();
    }
}

void App::RenderSettingsWindow() {
    if (!settingsWindowOpen_) return;
    ImGui::SetNextWindowSize(ImVec2(560.f, 360.f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Settings", &settingsWindowOpen_)) { ImGui::End(); return; }
    const char* categories[] = {"General", "Editing", "Viewports", "Assets", "MCP Server"};
    ImGui::BeginChild("SettingsCategories", ImVec2(140.f, 0.f), true);
    for (int i = 0; i < IM_ARRAYSIZE(categories); ++i)
        if (ImGui::Selectable(categories[i], settingsCategory_ == i)) settingsCategory_ = i;
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("SettingsContents", ImVec2(0.f, 0.f), false);
    ImGui::TextUnformatted(categories[settingsCategory_]);
    ImGui::Separator();
    if (settingsCategory_ == 1) {
        ImGui::Checkbox("Snap rotation to 90 degrees", &rotationSnap_);
        ImGui::Checkbox("Snap entities to upper surface", &snapEntitiesToTopSurface_);
        ImGui::SliderInt("Grid snap", &gridSnap_, 1, 64, "%d units");
        ImGui::SliderFloat("Block depth", &blockThickness_, 16.f, 512.f, "%.0f units");
    } else if (settingsCategory_ == 2) {
        ImGui::Checkbox("Show grid", &showGrid_);
        ImGui::Checkbox("Show axes", &showAxes_);
        ImGui::Checkbox("Wireframe overlay", &showWireframe_);
        ImGui::Checkbox("Cordon bounds", &cordonEnabled_);
    } else if (settingsCategory_ == 3) {
        ImGui::Checkbox("SmartEdit entity properties", &entitySmartEdit_);
        ImGui::TextWrapped("Portal 2 assets: %s", portal2Dir_.empty() ? "not configured" : portal2Dir_.string().c_str());
        if (ImGui::Button("Reload Portal 2 assets")) { LoadFGD(); LoadTextures(); }
    } else if (settingsCategory_ == 4) {
        ImGui::TextWrapped("Run the MCP server inside EasyHammer so connected AI clients can inspect and edit VMF maps.");
        if (ImGui::Checkbox("MCP server running", &mcpServerEnabled_)) {
            if (mcpServerEnabled_) {
                std::string error;
                if (!StartMCPHttpServer(static_cast<unsigned short>(mcpServerPort_), error)) {
                    mcpServerEnabled_ = false;
                    snprintf(mcpServerStatus_, sizeof(mcpServerStatus_), "Could not start: %s", error.c_str());
                } else snprintf(mcpServerStatus_, sizeof(mcpServerStatus_), "Running at http://127.0.0.1:%d/mcp", mcpServerPort_);
            } else {
                StopMCPHttpServer();
                snprintf(mcpServerStatus_, sizeof(mcpServerStatus_), "Stopped");
            }
        }
        ImGui::BeginDisabled(mcpServerEnabled_);
        ImGui::InputInt("Local port", &mcpServerPort_);
        ImGui::EndDisabled();
        ImGui::TextWrapped("Connection: http://127.0.0.1:%d/mcp", mcpServerPort_);
        ImGui::TextWrapped("Status: %s", mcpServerStatus_);
        if (ImGui::Button("Copy connection URL")) {
            char url[96]; snprintf(url, sizeof(url), "http://127.0.0.1:%d/mcp", mcpServerPort_);
            SDL_SetClipboardText(url);
        }
        if (ImGui::Button("Add to Codex")) {
            std::string error; char url[96]; snprintf(url,sizeof(url),"http://127.0.0.1:%d/mcp",mcpServerPort_);
            if (RegisterCodexMCP(url,error)) snprintf(mcpRegistrationStatus_,sizeof(mcpRegistrationStatus_),"Added to Codex. Fully restart Codex to connect.");
            else snprintf(mcpRegistrationStatus_,sizeof(mcpRegistrationStatus_),"Codex registration failed: %s",error.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Add to Claude Code")) {
            std::string error; char url[96]; snprintf(url,sizeof(url),"http://127.0.0.1:%d/mcp",mcpServerPort_);
            if (RegisterClaudeMCP(url,error)) snprintf(mcpRegistrationStatus_,sizeof(mcpRegistrationStatus_),"Added to Claude Code. Fully restart Claude Code to connect.");
            else snprintf(mcpRegistrationStatus_,sizeof(mcpRegistrationStatus_),"Claude Code registration failed: %s",error.c_str());
        }
        ImGui::TextWrapped("%s",mcpRegistrationStatus_);
        ImGui::Separator();
        ImGui::TextUnformatted("Tools: get_map_info, list_entities, get_entity, set_entity_property, add_entity, move_entity, rotate_entity, screenshot, ...");
        ImGui::TextWrapped("AI clients can inspect and edit the live open map, capture viewport screenshots, and save with save_map. Headless --mcp mode edits the VMF path supplied to each tool.");
        if (ImGui::Button("Test VMF edit and read")) {
            try {
                if (mcpServerEnabled_) {
                    std::string result;
                    if (!TestMCPHttpServer(static_cast<unsigned short>(mcpServerPort_), result)) throw std::runtime_error(result);
                    snprintf(mcpTestStatus_, sizeof(mcpTestStatus_), "%s", result.c_str());
                    ImGui::EndChild(); ImGui::End(); return;
                }
                const auto testPath = std::filesystem::temp_directory_path() / "easyhammer_mcp_roundtrip.vmf";
                KVDocument original;
                KVElement entity("entity", {});
                AddChild(entity, "id", "1");
                AddChild(entity, "classname", "info_player_start");
                AddChild(entity, "targetname", "mcp_roundtrip");
                original.root.push_back(std::move(entity));
                if (!::SaveVMF(testPath, original)) throw std::runtime_error("could not write test VMF");
                KVDocument edited;
                if (!::LoadVMF(testPath, edited)) throw std::runtime_error("could not read test VMF");
                auto it = std::find_if(edited.root.begin(), edited.root.end(), [](const KVElement& e) { return e.key == "entity"; });
                if (it == edited.root.end()) throw std::runtime_error("test entity missing after read");
                AddChild(*it, "mcp_test_value", "written by launcher");
                if (!::SaveVMF(testPath, edited)) throw std::runtime_error("could not save edited test VMF");
                KVDocument verified;
                if (!::LoadVMF(testPath, verified)) throw std::runtime_error("could not read edited test VMF");
                auto check = std::find_if(verified.root.begin(), verified.root.end(), [](const KVElement& e) { return e.key == "entity"; });
                const auto* value = check == verified.root.end() ? nullptr : FindChild(*check, "mcp_test_value");
                if (!value || value->value != "written by launcher") throw std::runtime_error("edited property did not round-trip");
                std::filesystem::remove(testPath);
                snprintf(mcpTestStatus_, sizeof(mcpTestStatus_), "Passed: edited and read back VMF property.");
            } catch (const std::exception& e) {
                snprintf(mcpTestStatus_, sizeof(mcpTestStatus_), "Test failed: %s", e.what());
            }
        }
        ImGui::TextWrapped("%s", mcpTestStatus_);
    } else {
        ImGui::TextDisabled("Editor settings and preferences.");
    }
    ImGui::EndChild();
    ImGui::End();
}

void App::RenderToolPalette() {
    if (!ImGui::Begin("Tools")) { ImGui::End(); return; }
    ImGui::Text("Build");
    ImGui::Separator();

    if (brushes_.empty() && entities_.empty()) {
        ImGui::TextWrapped("New to EasyHammer? Start with a sealed room, then add a player start and puzzle objects.");
        if (ImGui::Button("Create starter chamber", ImVec2(-1.f, 30.f))) CreateStarterRoom();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Makes a 512-unit room with floor, walls, ceiling, player spawn, and light.");
        ImGui::Separator();
    }

    const char* toolLabels[] = { "Selection (1)", "Block Tool (2)", "Clipping Tool (3)", "Vertex Tool (4)", "Entity Tool (5)" };
    for (int i = 0; i < 5; ++i) {
        ToolType t = (ToolType)i;
        bool advancedOnly = (t == ToolType::Vertex);
        if (advancedOnly && editorMode_ == EditorMode::Beginner) {
            ImGui::BeginDisabled();
        }
        bool selected = (activeTool_ == t && !placement_.active);
        if (ImGui::Selectable(toolLabels[i], selected)) {
            setActiveTool(t);
        }
        if (advancedOnly && editorMode_ == EditorMode::Beginner) {
            ImGui::EndDisabled();
        }
    }
    ImGui::Separator();

    if (placement_.active) {
        ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.f, 1.f), "Placing: %s", placement_.label.c_str());
        if (!placement_.entityClass.empty()) {
            ImGui::TextDisabled("class: %s", placement_.entityClass.c_str());
        }
        ImGui::TextWrapped("Click in any viewport to place. Right-click or Esc to cancel.");
    } else if (activeTool_ == ToolType::Block) {
        ImGui::TextWrapped("Block Tool: drag a rectangle in a 2D view to create a brush.");
        if (blockTool_.active) {
            ImGui::TextColored(ImVec4(0.f, 0.8f, 0.f, 1.f), "Drag in progress...");
            ImGui::SameLine();
            if (ImGui::SmallButton("Create")) CommitBlockBrush();
        }
    } else if (activeTool_ == ToolType::Clip) {
        ImGui::TextWrapped("Clipping Tool: drag line in 2D view, Enter to apply");
        ImGui::SameLine();
        if (ImGui::SmallButton("Flip Side")) {
            clipTool_.keepFront = !clipTool_.keepFront;
        }
        if (clipTool_.active) {
            ImGui::TextColored(ImVec4(1.f, 0.8f, 0.f, 1.f), "Drag in progress...");
        }
        ImGui::Text("Keep: %s", clipTool_.keepFront ? "Front" : "Back");
    } else if (activeTool_ == ToolType::Vertex) {
        ImGui::Text("Vertex Tool (Advanced): drag corner to move");
        if (editorMode_ != EditorMode::Advanced) {
            ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Switch to Advanced mode");
        }
        if (vertexTool_.dragging) {
            ImGui::TextColored(ImVec4(1.f, 0.f, 0.f, 1.f), "Vertex #%d moving...", vertexTool_.vertexIdx);
        }
    } else if (activeTool_ == ToolType::Entity) {
        ImGui::TextWrapped("Entity Tool: pick an entity class in the Assets panel, then click in a viewport to place it.");
        if (!selectedEntityClass_.empty()) {
            ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.f, 1.f), "Class: %s", selectedEntityClass_.c_str());
        }
    } else if (activeTool_ == ToolType::Selection) {
    ImGui::TextWrapped("Click to select. Move uses arrows, Rotate uses rings, and Scale uses square handles. Right-click an entity for properties. Alt+drag connects entities. Del deletes.");
    }

    ImGui::Separator();
    ImGui::Text("Grid Snap");
    ImGui::SetNextItemWidth(-1.f);
    ImGui::SliderInt("##snap", &gridSnap_, 1, 64, "%d units");
    if (gridSnap_ != 1 && gridSnap_ != 2 && gridSnap_ != 4 && gridSnap_ != 8 &&
        gridSnap_ != 16 && gridSnap_ != 32 && gridSnap_ != 64) {
        // keep free value (slider allows any), no snapping to power of two
    }
    ImGui::SetNextItemWidth(-1.f);
    ImGui::SliderFloat("##thickness", &blockThickness_, 16.f, 512.f, "Block depth %.0f");
    ImGui::Separator();
    ImGui::TextUnformatted("Transform");
    const char* gizmoNames[] = { "Move", "Rotate", "Scale" };
    int cur = (int)gizmoMode_;
    if (ImGui::Combo("##gizmo", &cur, gizmoNames, 3)) {
        gizmoMode_ = (GizmoMode)cur;
        gizmo_.dragging = false;
        gizmo_.active = GizmoAxis::None;
    }
    if (gizmoMode_ == GizmoMode::Scale) ImGui::TextWrapped("Select a brush. Drag a colored handle to scale that axis, or drag the center handle to scale uniformly.");

    ImGui::Separator();
    ImGui::Text("Beginner Palette");
    ImGui::TextDisabled("Choose a tool, then click a viewport. Esc cancels.");
    struct PaletteBtn { const char* label; PlacementKind kind; std::vector<std::string> classes; };
    static const PaletteBtn buttons[] = {
        { "Wall",         PlacementKind::BrushWall, {} },
        { "Cube",         PlacementKind::Entity, {"prop_weighted_cube"} },
        { "Button",       PlacementKind::Entity, {"prop_floor_button", "prop_button"} },
        { "Faith Plate",  PlacementKind::Entity, {"trigger_catapult"} },
        { "Laser",        PlacementKind::Entity, {"env_portal_laser", "prop_laser_catcher", "prop_laser_relay"} },
        { "Funnel",       PlacementKind::Entity, {"prop_tractor_beam", "prop_survival_funnel"} },
        { "Light Bridge", PlacementKind::Entity, {"prop_wall_projector", "prop_light_bridge", "light_bridge"} },
        { "Exit Door",    PlacementKind::Entity, {"prop_testchamber_door", "prop_door_rotating_checkpoint", "prop_door_rotating"} },
        { "Blank",        PlacementKind::Entity, {} },
    };
    // Icon colors for each palette tool (Hammer-style colored icons)
    static const ImVec4 iconColors[] = {
        ImVec4(0.9f, 0.4f, 0.4f, 1.f),  // Wall - red
        ImVec4(0.4f, 0.6f, 0.9f, 1.f),  // Cube - blue
        ImVec4(0.9f, 0.8f, 0.3f, 1.f),  // Button - yellow
        ImVec4(0.9f, 0.5f, 0.2f, 1.f),  // Faith Plate - orange
        ImVec4(0.9f, 0.2f, 0.2f, 1.f),  // Laser - red
        ImVec4(0.2f, 0.8f, 0.9f, 1.f),  // Funnel - cyan
        ImVec4(0.4f, 0.7f, 0.9f, 1.f),  // Light Bridge - light blue
        ImVec4(0.4f, 0.9f, 0.4f, 1.f),  // Exit Door - green
        ImVec4(0.6f, 0.6f, 0.6f, 1.f),  // Blank - grey
    };
    for (int i = 0; i < (int)(sizeof(buttons) / sizeof(buttons[0])); ++i) {
        const auto& b = buttons[i];
        bool active = placement_.active && placement_.label == b.label;
        ImVec2 cursor = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // Draw icon square
        float iconSize = 18.f;
        ImVec2 iconPos(cursor.x + 6.f, cursor.y + 3.f);
        dl->AddRectFilled(iconPos, ImVec2(iconPos.x + iconSize, iconPos.y + iconSize),
                          ImGui::ColorConvertFloat4ToU32(iconColors[i]));
        dl->AddRect(iconPos, ImVec2(iconPos.x + iconSize, iconPos.y + iconSize),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(0.3f, 0.3f, 0.3f, 1.f)));
        // Small symbol inside icon
        const char* symbols[] = {"W", "C", "B", "F", "L", "N", "R", "D", "?"};
        ImVec2 ts = ImGui::CalcTextSize(symbols[i]);
        dl->AddText(ImVec2(iconPos.x + (iconSize - ts.x) * 0.5f, iconPos.y + (iconSize - ts.y) * 0.5f),
                    IM_COL32(255, 255, 255, 255), symbols[i]);
        // Offset cursor past the icon
        ImGui::Dummy(ImVec2(iconSize + 12.f, 0.f));
        ImGui::SameLine(0.f, 0.f);
        ImGui::SetCursorScreenPos(ImVec2(cursor.x, cursor.y));
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.45f, 0.65f, 1.f));
        if (ImGui::Button(b.label, ImVec2(-1, 24))) {
            if (active) {
                CancelPlacement();
            } else if (b.kind == PlacementKind::Entity) {
                std::string cls = ResolveEntityClass(b.classes);
                BeginPlacement(PlacementKind::Entity, b.label, cls);
                selectedEntityClass_ = cls;
            } else {
                BeginPlacement(b.kind, b.label);
            }
        }
        if (ImGui::IsItemHovered() && std::string(b.label) == "Faith Plate")
            ImGui::SetTooltip("Places a working assembly: launch trigger, animated plate model, and a named destination 512 units above it.");
        if (active) ImGui::PopStyleColor();
    }
    ImGui::End();
}

void App::RenderAssetBrowser() {
    ImGui::Text("Portal 2 install folder:");
    if (portal2Dir_.empty()) {
        ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Not detected");
    } else {
        ImGui::TextWrapped("%s", portal2Dir_.string().c_str());
    }
    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputTextWithHint("##portal2path", "Folder containing portal2.exe", manualSteamPath_, IM_ARRAYSIZE(manualSteamPath_));
    if (ImGui::Button("Use this folder")) SetPortal2Path(manualSteamPath_);
    ImGui::SameLine();
    if (ImGui::Button("Auto-detect")) { AutoDetectPortal2(); LoadFGD(); LoadTextures(); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Find Portal 2 in your Steam libraries.");

    ImGui::Separator();
    ImGui::Text("FGD Entities: %s (%zu)", fgdLoaded_ ? "loaded" : "not loaded", fgdDoc_.entities.size());
    if (ImGui::Button("Reload FGD")) { LoadFGD(); }

    ImGui::Text("Entity Tool (from FGD):");
    if (fgdLoaded_) {
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputTextWithHint("##entfilter", "Filter entities...", assetEntityFilter_, IM_ARRAYSIZE(assetEntityFilter_));

        ImGui::BeginChild("EntityList", ImVec2(0, 130), true);
        int shownEnts = 0;
        std::string flt = assetEntityFilter_;
        std::transform(flt.begin(), flt.end(), flt.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        for (const auto& ent : fgdDoc_.entities) {
            if (!flt.empty()) {
                std::string low = ent.classType;
                std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c){ return (char)std::tolower(c); });
                if (low.find(flt) == std::string::npos) continue;
            }
            bool selected = (selectedEntityClass_ == ent.classType);
            if (ImGui::Selectable(ent.classType.c_str(), selected)) {
                selectedEntityClass_ = ent.classType;
                setActiveTool(ToolType::Entity);
            }
            if (ImGui::IsItemHovered() && !ent.description.empty()) {
                ImGui::SetTooltip("%s", ent.description.c_str());
            }
            if (++shownEnts >= 500) { ImGui::TextDisabled("... refine filter ..."); break; }
        }
        ImGui::EndChild();

        if (!selectedEntityClass_.empty()) {
            ImGui::TextWrapped("Selected class: %s", selectedEntityClass_.c_str());
            if (ImGui::Button("Use with Entity Tool")) {
                setActiveTool(ToolType::Entity);
            }
            ImGui::SameLine();
            if (ImGui::Button("Place at Origin")) {
                PlaceEntityAt(glm::vec3(0.f, 0.f, 0.f), selectedEntityClass_);
            }
        }
    } else {
        ImGui::TextColored(ImVec4(0.8f, 0.3f, 0.3f, 1.f), "Load portal2.fgd first");
    }

    ImGui::Separator();
    ImGui::Text("Textures: %s (%zu)", texturesLoaded_ ? "loaded" : "not loaded", textureList_.size());
    if (ImGui::Button("Reload Textures")) { LoadTextures(); }
    ImGui::SameLine();
    if (ImGui::Button("Open Texture Applier")) { textureApplierOpen_ = true; }

    // Selected texture preview
    {
        GLuint previewGL = selectedTexture_.empty() ? 0 : GetTextureGL(selectedTexture_);
        ImVec2 boxPos = ImGui::GetCursorScreenPos();
        ImVec2 boxSize(96.f, 96.f);
        ImGui::GetWindowDrawList()->AddRectFilled(boxPos, ImVec2(boxPos.x + boxSize.x, boxPos.y + boxSize.y),
                                                  IM_COL32(20, 20, 20, 255));
        if (previewGL != 0) {
            ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)previewGL, boxPos,
                                                 ImVec2(boxPos.x + boxSize.x, boxPos.y + boxSize.y));
        } else {
            ImGui::GetWindowDrawList()->AddText(ImVec2(boxPos.x + 8, boxPos.y + 40),
                                                IM_COL32(140, 140, 140, 255), "No preview");
        }
        ImGui::GetWindowDrawList()->AddRect(boxPos, ImVec2(boxPos.x + boxSize.x, boxPos.y + boxSize.y),
                                            IM_COL32(90, 90, 90, 255));
        ImGui::Dummy(boxSize);
        ImGui::SameLine();
        ImGui::BeginGroup();
        if (selectedTexture_.empty()) ImGui::TextDisabled("(no texture selected)");
        else ImGui::TextWrapped("%s", selectedTexture_.c_str());
        auto dimIt = textureDims_.find(selectedTexture_);
        if (dimIt != textureDims_.end()) {
            ImGui::TextDisabled("%dx%d", dimIt->second.first, dimIt->second.second);
        }
        if (!selectedTexture_.empty() && ImGui::Button("Apply to Selected")) {
            ApplyTextureToSelection(applyFaceSel_);
        }
        ImGui::EndGroup();
    }

    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputTextWithHint("##texfilter", "Filter textures...", assetTexFilter_, IM_ARRAYSIZE(assetTexFilter_));

    ImGui::BeginChild("TextureList", ImVec2(0, 210), true);
    {
        std::string flt = assetTexFilter_;
        std::transform(flt.begin(), flt.end(), flt.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        int shown = 0;
        const int kMaxThumbs = 80;
        for (size_t i = 0; i < textureList_.size(); ++i) {
            const auto& tex = textureList_[i];
            if (!flt.empty()) {
                std::string low = tex.name;
                std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c){ return (char)std::tolower(c); });
                if (low.find(flt) == std::string::npos) continue;
            }
            if (shown >= kMaxThumbs) { ImGui::TextDisabled("... more matches, refine filter ..."); break; }
            ImGui::PushID((int)i);
            // VTF decoding is synchronous, so only decode thumbnails that are
            // actually within the scroll viewport. Offscreen rows stay cheap
            // until the user scrolls to them.
            const bool thumbnailVisible = ImGui::IsRectVisible(ImVec2(36.f, 36.f));
            GLuint gl = thumbnailVisible ? GetTextureGL(tex.name) : 0;
            bool clicked = false;
            ImVec2 thumbPos = ImGui::GetCursorScreenPos();
            if (gl != 0) {
                clicked = ImGui::ImageButton("##thumb", (ImTextureID)(intptr_t)gl, ImVec2(36.f, 36.f));
            } else {
                clicked = ImGui::Button("?", ImVec2(36.f, 36.f));
            }
            if (selectedTexture_ == tex.name) {
                ImGui::GetWindowDrawList()->AddRect(ImVec2(thumbPos.x - 2, thumbPos.y - 2),
                                                    ImVec2(thumbPos.x + 38, thumbPos.y + 38),
                                                    IM_COL32(255, 170, 40, 255), 0.f, 0, 2.f);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tex.name.c_str());
            if (clicked) selectedTexture_ = tex.name;
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(tex.name.c_str(), selectedTexture_ == tex.name, 0, ImVec2(0, 36.f))) {
                selectedTexture_ = tex.name;
            }
            ImGui::PopID();
            ++shown;
        }
    }
    ImGui::EndChild();
}

void App::RenderTextureApplier() {
    if (!textureApplierOpen_) return;
    ImGuiViewport* mv = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(mv->WorkPos.x + mv->WorkSize.x * 0.5f,
                                   mv->WorkPos.y + mv->WorkSize.y * 0.5f),
                            ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(780.f, 480.f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Texture Applier / Viewer", &textureApplierOpen_)) {
        ImGui::End();
        return;
    }

    // ---------------- Left column: texture viewer + applier ----------------
    ImGui::BeginChild("TexViewerCol", ImVec2(250.f, 0.f), true);
    ImGui::Text("Texture Viewer");
    ImGui::Separator();

    {
        const float boxSize = 226.f;
        ImVec2 boxPos = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(boxPos, ImVec2(boxPos.x + boxSize, boxPos.y + boxSize), IM_COL32(18, 18, 18, 255));
        GLuint gl = selectedTexture_.empty() ? 0 : GetTextureGL(selectedTexture_);
        if (gl != 0) {
            // Aspect-fit the texture inside the preview box
            float aspect = 1.f;
            auto dimIt = textureDims_.find(selectedTexture_);
            if (dimIt != textureDims_.end() && dimIt->second.second > 0) {
                aspect = (float)dimIt->second.first / (float)dimIt->second.second;
            }
            float w = boxSize, h = boxSize;
            if (aspect >= 1.f) h = boxSize / aspect; else w = boxSize * aspect;
            ImVec2 p0(boxPos.x + (boxSize - w) * 0.5f, boxPos.y + (boxSize - h) * 0.5f);
            dl->AddImage((ImTextureID)(intptr_t)gl, p0, ImVec2(p0.x + w, p0.y + h));
        } else {
            const char* msg = selectedTexture_.empty() ? "No texture selected" : "Preview unavailable";
            dl->AddText(ImVec2(boxPos.x + 12.f, boxPos.y + boxSize * 0.5f - 8.f),
                        IM_COL32(150, 150, 150, 255), msg);
        }
        dl->AddRect(boxPos, ImVec2(boxPos.x + boxSize, boxPos.y + boxSize), IM_COL32(110, 110, 110, 255));
        ImGui::Dummy(ImVec2(boxSize, boxSize));
    }

    if (selectedTexture_.empty()) {
        ImGui::TextDisabled("(none)");
    } else {
        ImGui::TextWrapped("%s", selectedTexture_.c_str());
        auto dimIt = textureDims_.find(selectedTexture_);
        if (dimIt != textureDims_.end()) {
            ImGui::TextDisabled("Size: %d x %d", dimIt->second.first, dimIt->second.second);
        }
    }

    ImGui::Separator();
    ImGui::Text("Applier");
    const char* faceNames[] = { "All Faces", "-X (West)", "+X (East)", "-Y (South)", "+Y (North)", "-Z (Bottom)", "+Z (Top)" };
    ImGui::SetNextItemWidth(-1.f);
    ImGui::Combo("##applyface", &applyFaceSel_, faceNames, 7);

    size_t selectedBrushes = 0;
    for (const auto& b : brushes_) if (selection_.IsSelected(b.id)) selectedBrushes++;
    ImGui::Text("Selected brushes: %zu", selectedBrushes);
    ImGui::BeginDisabled(selectedTexture_.empty() || selectedBrushes == 0);
    if (ImGui::Button("Apply Texture", ImVec2(-1.f, 30.f))) {
        ApplyTextureToSelection(applyFaceSel_);
    }
    ImGui::EndDisabled();
    if (!textureStatus_.empty()) {
        ImGui::TextWrapped("%s", textureStatus_.c_str());
    }
    ImGui::EndChild();

    // ---------------- Right column: texture browser ----------------
    ImGui::SameLine();
    ImGui::BeginChild("TexBrowserCol", ImVec2(0.f, 0.f), true);
    ImGui::Text("Texture Browser (%zu total)", textureList_.size());
    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputTextWithHint("##applierfilter", "Filter textures...", textureFilter_, IM_ARRAYSIZE(textureFilter_));

    ImGui::BeginChild("TexGrid", ImVec2(0.f, 0.f), true);
    {
        std::string flt = textureFilter_;
        std::transform(flt.begin(), flt.end(), flt.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        const float cell = 82.f;
        float availW = std::max(1.f, ImGui::GetContentRegionAvail().x);
        int cols = std::max(1, (int)(availW / cell));
        int col = 0;
        int shown = 0;
        const int kMaxThumbs = 160;
        for (size_t i = 0; i < textureList_.size(); ++i) {
            const auto& tex = textureList_[i];
            if (!flt.empty()) {
                std::string low = tex.name;
                std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c){ return (char)std::tolower(c); });
                if (low.find(flt) == std::string::npos) continue;
            }
            if (shown >= kMaxThumbs) {
                ImGui::TextDisabled("Showing first %d matches - refine the filter for more.", kMaxThumbs);
                break;
            }
            ImGui::PushID((int)i);
            ImVec2 thumbSize(64.f, 64.f);
            ImVec2 p = ImGui::GetCursorScreenPos();
            // Avoid decompressing a batch of VTF files just to populate cells
            // that the scroll panel clips out of view.
            const bool thumbnailVisible = ImGui::IsRectVisible(thumbSize);
            GLuint gl = thumbnailVisible ? GetTextureGL(tex.name) : 0;
            bool clicked = false;
            if (gl != 0) {
                clicked = ImGui::ImageButton("##tex", (ImTextureID)(intptr_t)gl, thumbSize);
            } else {
                clicked = ImGui::Button("no tex", thumbSize);
            }
            if (selectedTexture_ == tex.name) {
                ImGui::GetWindowDrawList()->AddRect(ImVec2(p.x - 2, p.y - 2),
                                                    ImVec2(p.x + thumbSize.x + 2, p.y + thumbSize.y + 2),
                                                    IM_COL32(255, 170, 40, 255), 0.f, 0, 2.f);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tex.name.c_str());
            if (clicked) selectedTexture_ = tex.name;
            ImGui::PopID();

            // Short label below the thumbnail
            std::string shortName = tex.name;
            size_t slash = shortName.rfind('/');
            if (slash != std::string::npos) shortName = shortName.substr(slash + 1);
            if (shortName.size() > 10) shortName = shortName.substr(0, 9) + ".";
            ImVec2 lp = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + 1.f, p.y + thumbSize.y + 3.f),
                                                IM_COL32(200, 200, 200, 255), shortName.c_str());

            if (++col < cols) {
                ImGui::SameLine(0.f, 14.f);
            } else {
                col = 0;
                ImGui::Dummy(ImVec2(0.f, 14.f));
            }
            ++shown;
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::End();
}

uint32_t App::AddEntity(const glm::vec3& origin, const std::string& className) {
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
    selectedEntityClass_ = className;

    // Initialize keyvalues from FGD defaults (SmartEdit-friendly)
    if (const FGDEntity* fgdEnt = FindEntity(fgdDoc_, className)) {
        auto& kvs = entityKeyValues_[newId];
        kvs.emplace_back("classname", className);
        kvs.emplace_back("targetname", entities_.back().targetname);
        kvs.emplace_back("origin",
            std::to_string((int)origin.x) + " " + std::to_string((int)origin.y) + " " +
            std::to_string((int)origin.z));
        for (const auto& f : fgdEnt->fields) {
            if (!f.defaultValue.empty()) {
                kvs.emplace_back(f.name, f.defaultValue);
            }
        }
    }
    if (className == "trigger_catapult") EnsureFaithPlateAssembly(newId, true);

    fprintf(stderr, "Placed entity: %s at (%.1f, %.1f, %.1f)\n",
            className.c_str(), origin.x, origin.y, origin.z);
    return newId;
}

bool App::EnsureFaithPlateAssembly(uint32_t triggerId, bool enablePlayerAndPhysics) {
    auto triggerIt = std::find_if(entities_.begin(), entities_.end(), [triggerId](const PlacedEntity& entity) {
        return entity.id == triggerId && entity.className == "trigger_catapult";
    });
    if (triggerIt == entities_.end()) return false;

    bool changed = false;
    const glm::vec3 triggerOrigin = triggerIt->origin;
    auto& triggerKvs = entityKeyValues_[triggerId];
    auto findValue = [&triggerKvs](const char* key) -> std::string* {
        for (auto& kv : triggerKvs) if (kv.first == key) return &kv.second;
        return nullptr;
    };
    auto setIfMissing = [&triggerKvs, &changed](const char* key, const std::string& value) {
        for (auto& kv : triggerKvs) if (kv.first == key) return &kv.second;
        triggerKvs.emplace_back(key, value);
        changed = true;
        return &triggerKvs.back().second;
    };

    if (triggerIt->solids.empty()) {
        Brush volume(nextBrushId_++);
        const glm::vec3 lo = triggerOrigin + glm::vec3(-16.f, -48.f, -4.f);
        const glm::vec3 hi = triggerOrigin + glm::vec3( 16.f,  48.f,  4.f);
        volume.planes = {
            Plane(glm::vec3(-1.f, 0.f, 0.f), -lo.x), Plane(glm::vec3(1.f, 0.f, 0.f), hi.x),
            Plane(glm::vec3(0.f, -1.f, 0.f), -lo.y), Plane(glm::vec3(0.f, 1.f, 0.f), hi.y),
            Plane(glm::vec3(0.f, 0.f, -1.f), -lo.z), Plane(glm::vec3(0.f, 0.f, 1.f), hi.z)
        };
        volume.faceTextures.assign(6, "tools/toolstrigger");
        triggerIt->solids.push_back(std::move(volume));
        changed = true;
    }

    setIfMissing("playerSpeed", "450");
    setIfMissing("physicsSpeed", "450");
    setIfMissing("useThresholdCheck", "0");
    setIfMissing("launchDirection", "-90 0 0");
    std::string* spawnflags = findValue("spawnflags");
    if (!spawnflags) {
        spawnflags = setIfMissing("spawnflags", "4105");
    } else {
        char* end = nullptr;
        const long value = std::strtol(spawnflags->c_str(), &end, 10);
        if (end != spawnflags->c_str() && *end == '\0' && value >= 0) {
            const long massAwareValue = value | 4096L | (enablePlayerAndPhysics ? 9L : 0L);
            if (massAwareValue != value) {
                *spawnflags = std::to_string(massAwareValue);
                changed = true;
            }
        }
    }

    std::string* targetNameValue = findValue("launchTarget");
    std::string targetName = targetNameValue ? *targetNameValue : std::string{};
    uint32_t targetId = targetName.empty() ? 0 : FaithPlateTargetId(entities_, entityKeyValues_, triggerId);
    if (!targetId) {
        if (targetName.empty()) {
            targetName = "faithplate_" + std::to_string(triggerId) + "_target";
            for (const auto& entity : entities_) {
                if (entity.targetname == targetName && entity.className != "info_target") {
                    targetName += "_catapult";
                    break;
                }
            }
            targetNameValue = setIfMissing("launchTarget", targetName);
            if (targetNameValue && *targetNameValue != targetName) {
                *targetNameValue = targetName;
                changed = true;
            }
        }
        PlacedEntity target;
        target.id = nextBrushId_++;
        target.className = "info_target";
        target.origin = triggerOrigin + glm::vec3(0.f, 0.f, 512.f);
        target.targetname = targetName;
        const uint32_t newTargetId = target.id;
        const glm::vec3 targetOrigin = target.origin;
        entities_.push_back(std::move(target));
        entityKeyValues_[newTargetId] = {
            {"classname", "info_target"}, {"targetname", targetName},
            {"origin", std::to_string((int)targetOrigin.x) + " " +
                std::to_string((int)targetOrigin.y) + " " + std::to_string((int)targetOrigin.z)}
        };
        changed = true;
    }

    uint32_t visualId = FaithPlateVisualId(entities_, entityIO_.links(), entityKeyValues_, triggerId);
    if (!visualId) {
        float nearestPlate = std::numeric_limits<float>::max();
        for (const auto& entity : entities_) {
            if (entity.className != "prop_dynamic" ||
                entity.targetname.rfind("faithplate_", 0) != 0 ||
                entity.targetname.size() < 6 || entity.targetname.substr(entity.targetname.size() - 6) != "_model")
                continue;
            const bool pairedElsewhere = std::any_of(entityIO_.links().begin(), entityIO_.links().end(),
                [triggerId, &entity](const IOLink& link) {
                    return link.srcOutput == "OnCatapulted" && link.dstInput == "SetAnimation" &&
                        link.dstEntityId == entity.id && link.srcEntityId != triggerId;
                });
            if (pairedElsewhere) continue;
            auto kvs = entityKeyValues_.find(entity.id);
            if (kvs == entityKeyValues_.end()) continue;
            bool isFaithPlateModel = false;
            for (const auto& [key, value] : kvs->second)
                if (key == "model" && value.find("faith_plate.mdl") != std::string::npos)
                    isFaithPlateModel = true;
            if (!isFaithPlateModel) continue;
            const glm::vec3 offset = entity.origin - triggerOrigin;
            const float distance = glm::dot(offset, offset);
            if (distance < nearestPlate) {
                nearestPlate = distance;
                visualId = entity.id;
            }
        }
    }
    if (!visualId) {
        PlacedEntity plate;
        plate.id = nextBrushId_++;
        plate.className = "prop_dynamic";
        plate.origin = triggerOrigin;
        plate.targetname = "faithplate_" + std::to_string(triggerId) + "_model";
        const glm::vec3 plateOrigin = plate.origin;
        const glm::vec3 plateAngles = EntityAngles(*triggerIt, entityKeyValues_);
        const std::string plateTarget = plate.targetname;
        char angleText[96];
        std::snprintf(angleText, sizeof(angleText), "%.2f %.2f %.2f",
            plateAngles.x, plateAngles.y, plateAngles.z);
        visualId = plate.id;
        entities_.push_back(std::move(plate));
        entityKeyValues_[visualId] = {
            {"classname", "prop_dynamic"}, {"targetname", plateTarget},
            {"origin", std::to_string((int)plateOrigin.x) + " " +
                std::to_string((int)plateOrigin.y) + " " + std::to_string((int)plateOrigin.z)},
            {"angles", angleText}, {"model", "models/props/faith_plate.mdl"}, {"solid", "0"}
        };
        changed = true;
    }

    const bool animationLinked = std::any_of(entityIO_.links().begin(), entityIO_.links().end(),
        [triggerId, visualId](const IOLink& link) {
            return link.srcEntityId == triggerId && link.srcOutput == "OnCatapulted" &&
                link.dstEntityId == visualId && link.dstInput == "SetAnimation";
        });
    if (!animationLinked) {
        IOLink animatePlate;
        animatePlate.srcEntityId = triggerId;
        animatePlate.srcOutput = "OnCatapulted";
        animatePlate.dstEntityId = visualId;
        animatePlate.dstInput = "SetAnimation";
        animatePlate.parameter = "angled";
        entityIO_.AddLink(animatePlate);
        changed = true;
    }
    return changed;
}

void App::RemoveEntity(uint32_t id) {
    // The Faith Plate's visual model is a separate prop_dynamic. Keep it tied
    // to the launch trigger for delete/undo and placement undo.
    bool isCatapult = false;
    uint32_t plateId = 0;
    for (const auto& entity : entities_) if (entity.id == id) {
        isCatapult = entity.className == "trigger_catapult";
        break;
    }
    std::vector<uint32_t> partnerIds;
    if (isCatapult) partnerIds = FaithPlatePartnerIds(entities_, entityIO_.links(), entityKeyValues_, id);
    for (uint32_t partnerId : partnerIds) {
        if (partnerId == 0) continue;
        entityKeyValues_.erase(partnerId);
        entities_.erase(std::remove_if(entities_.begin(), entities_.end(), [partnerId](const PlacedEntity& entity) {
            return entity.id == partnerId;
        }), entities_.end());
    }
    for (auto it = entities_.begin(); it != entities_.end(); ++it) {
        if (it->id == id) {
            entities_.erase(it);
            break;
        }
    }
    entityKeyValues_.erase(id);
    // Remove links referencing this entity
    std::vector<IOLink> keep;
    for (const auto& l : entityIO_.links()) {
        bool referencesRemoved = l.srcEntityId == id || l.dstEntityId == id;
        for (uint32_t partnerId : partnerIds)
            referencesRemoved = referencesRemoved || l.srcEntityId == partnerId || l.dstEntityId == partnerId;
        if (!referencesRemoved) keep.push_back(l);
    }
    entityIO_.Clear();
    for (const auto& l : keep) entityIO_.AddLink(l);
    selection_.Deselect(id);
    for (const auto& e : entities_) {
        if (selection_.IsSelected(e.id)) selectedEntityId_ = e.id;
    }
    if (selectedEntityId_ == id) selectedEntityId_ = 0;
}

void App::ChangeEntityClass(uint32_t id, const std::string& newClass) {
    PlacedEntity* ent = nullptr;
    for (auto& e : entities_) {
        if (e.id == id) { ent = &e; break; }
    }
    if (!ent) return;
    if (ent->className == newClass) return;

    std::string oldClass = ent->className;
    const std::vector<uint32_t> oldPartners = oldClass == "trigger_catapult"
        ? FaithPlatePartnerIds(entities_, entityIO_.links(), entityKeyValues_, id) : std::vector<uint32_t>{};
    ent->className = newClass;
    if (oldClass == "trigger_catapult" && newClass != "trigger_catapult") ent->solids.clear();
    // Keep an existing targetname stable so other connections continue to work.

    // Update the classname keyvalue
    auto& kvs = entityKeyValues_[id];
    bool found = false;
    for (auto& kv : kvs) {
        if (kv.first == "classname") { kv.second = newClass; found = true; break; }
    }
    if (!found) kvs.emplace_back("classname", newClass);

    // Re-initialize keyvalues from FGD defaults for the new class
    if (fgdLoaded_) {
        if (const FGDEntity* fgdEnt = FindEntity(fgdDoc_, newClass)) {
            for (const auto& f : fgdEnt->fields) {
                if (!f.defaultValue.empty()) {
                    bool has = false;
                    for (auto& kv : kvs) {
                        if (kv.first == f.name) { has = true; break; }
                    }
                    if (!has) kvs.emplace_back(f.name, f.defaultValue);
                }
            }
        }
    }

    if (newClass != "trigger_catapult") {
        std::vector<IOLink> keep;
        for (const auto& link : entityIO_.links()) {
            bool removeLink = false;
            for (uint32_t partnerId : oldPartners)
                removeLink = removeLink || link.srcEntityId == partnerId || link.dstEntityId == partnerId;
            if (!removeLink) keep.push_back(link);
        }
        entityIO_.Clear();
        for (const auto& link : keep) entityIO_.AddLink(link);
        for (uint32_t partnerId : oldPartners) {
            if (partnerId == 0) continue;
            entityKeyValues_.erase(partnerId);
            entities_.erase(std::remove_if(entities_.begin(), entities_.end(), [partnerId](const PlacedEntity& entity) {
                return entity.id == partnerId;
            }), entities_.end());
        }
    }

    if (newClass == "trigger_catapult") EnsureFaithPlateAssembly(id, true);

    // Refresh the displayed selected class
    if (selectedEntityId_ == id) selectedEntityClass_ = newClass;

    fprintf(stderr, "Changed entity #%u class: %s -> %s\n", id, oldClass.c_str(), newClass.c_str());
}

void App::PlaceEntityAt(const glm::vec3& origin, const std::string& className) {
    auto idHolder = std::make_shared<uint32_t>(0);
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>, std::function<void()>>>(
        [this, origin, className, idHolder]() { *idHolder = AddEntity(origin, className); },
        [this, idHolder]() { RemoveEntity(*idHolder); },
        "Place Entity"));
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
    if (vp.type() != Viewport::Type::Perspective3D) return;
    // Render Faith Plate (trigger_catapult) trajectory arcs
    const int segments = 32;
    const float duration = 1.5f;
    const glm::vec3 gravity(0.f, 0.f, -600.f);

    for (const auto& ent : entities_) {
        if (ent.className != "trigger_catapult") continue;
        glm::vec3 velocity(0.f, 0.f, 450.f);
        float arcDuration = duration;
        float speed = 450.f;
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
            glm::vec3 launchAngles(-90.f, 0.f, 0.f);
            for (const auto& kv : it->second) {
                if (kv.first == "launchDirection") std::sscanf(kv.second.c_str(), "%f %f %f", &launchAngles.x, &launchAngles.y, &launchAngles.z);
                else if (kv.first == "playerSpeed") speed = std::strtof(kv.second.c_str(), nullptr);
            }
            float pitch = glm::radians(launchAngles.x), yaw = glm::radians(launchAngles.y);
            velocity = speed * glm::vec3(cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), -sinf(pitch));
        }
        const uint32_t targetId = FaithPlateTargetId(entities_, entityKeyValues_, ent.id);
        for (const auto& target : entities_) if (target.id == targetId && target.className == "info_target") {
            const glm::vec3 delta = target.origin - ent.origin;
            const glm::vec2 horizontal(delta.x, delta.y);
            const float horizontalDistance = glm::length(horizontal);
            speed = std::max(speed, 1.f);
            if (horizontalDistance > 1.f) {
                arcDuration = horizontalDistance / speed;
                const glm::vec2 horizontalDirection = horizontal / horizontalDistance;
                velocity.x = horizontalDirection.x * speed;
                velocity.y = horizontalDirection.y * speed;
            } else {
                arcDuration = 1.5f;
                velocity.x = 0.f;
                velocity.y = 0.f;
            }
            velocity.z = delta.z / arcDuration + 0.5f * 600.f * arcDuration;
            break;
        }
        glm::vec3 pos = ent.origin;
        glLineWidth(2.f);
        glColor3f(1.0f, 0.7f, 0.0f);
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= segments; ++i) {
            float t = arcDuration * (float)i / (float)segments;
            glm::vec3 p = pos + velocity * t + 0.5f * gravity * t * t;
            glVertex3fv(glm::value_ptr(p));
        }
        glEnd();
    }
}

void App::RenderLaserBeams(Viewport& vp) {
    if (vp.type() != Viewport::Type::Perspective3D) return;
    // Clip the preview to the nearest solid face or laser receiver so beams
    // don't visibly pass through chamber walls or their target devices.
    for (const auto& ent : entities_) {
        if (ent.className != "env_portal_laser" && ent.className != "env_laser" && ent.className != "prop_laser_emitter") continue;
        glm::vec3 angles(0.f);
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end())
            for (const auto& kv : it->second) if (kv.first == "angles")
                std::sscanf(kv.second.c_str(), "%f %f %f", &angles.x, &angles.y, &angles.z);
        glm::vec3 direction = SourceTransform::ForwardDirection(
            SourceTransform::Angles{ angles.x, angles.y, angles.z });
        if (glm::length(direction) < 0.001f) direction = glm::vec3(1.f, 0.f, 0.f);
        direction = glm::normalize(direction);
        const glm::vec3 start = ent.origin + direction * 16.f;
        float beamLength = 768.f;
        for (const auto& brush : brushes_) {
            for (const auto& plane : brush.planes) {
                const float denominator = glm::dot(plane.normal, direction);
                if (std::abs(denominator) < 1e-5f) continue;
                const float distance = (plane.dist - glm::dot(plane.normal, start)) / denominator;
                if (distance <= 0.5f || distance >= beamLength) continue;
                if (brush.Contains(start + direction * distance, 0.1f)) beamLength = distance;
            }
        }
        for (const auto& target : entities_) {
            if (target.id == ent.id || (target.className != "prop_laser_catcher" &&
                target.className != "prop_laser_relay")) continue;
            const glm::vec3 offset = target.origin - start;
            const float distance = glm::dot(offset, direction);
            if (distance <= 0.5f || distance >= beamLength) continue;
            const glm::vec3 perpendicular = offset - direction * distance;
            const glm::vec3 extent = EntityLocalBounds(target).Size() * 0.5f;
            const float hitRadius = std::max({extent.x, extent.y, extent.z, 16.f});
            if (glm::length(perpendicular) <= hitRadius) beamLength = distance;
        }
        const glm::vec3 end = start + direction * beamLength;
        glLineWidth(3.f);
        glColor3f(1.0f, 0.08f, 0.04f);
        glBegin(GL_LINES);
        glVertex3fv(glm::value_ptr(start));
        glVertex3fv(glm::value_ptr(end));
        glEnd();
    }
}

void App::RenderFunnelBridgePreviews(Viewport& vp) {
    if (vp.type() != Viewport::Type::Perspective3D) return;
    // Render funnel (prop_survival_funnel) and light_bridge previews
    glLineWidth(1.0f);

    for (const auto& ent : entities_) {
        glm::vec3 angles(0.f);
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end())
            for (const auto& kv : it->second) if (kv.first == "angles")
                std::sscanf(kv.second.c_str(), "%f %f %f", &angles.x, &angles.y, &angles.z);
        const glm::mat4 transform = EntityTransform(ent.origin, angles);
        const auto point = [&transform](const glm::vec3& local) {
            return glm::vec3(transform * glm::vec4(local, 1.f));
        };
        if (ent.className == "prop_survival_funnel" || ent.className == "prop_funnel" || ent.className == "prop_tractor_beam") {
            // The tractor-beam emitter's mesh faces along local +Z; the other
            // funnel classes use local +X. Keep the beam preview on the same
            // axis as the visible emitter model.
            const bool tractorBeam = ent.className == "prop_tractor_beam";
            glColor3f(0.0f, 0.8f, 1.0f);
            const int segments = 16;
            for (int ring = 0; ring < 5; ++ring) {
                float distance = 16.f + ring * 48.f;
                float radius = 18.f + ring * 14.f;
                glBegin(GL_LINE_LOOP);
                for (int i = 0; i < segments; ++i) {
                    float angle = 2.f * 3.14159f * (float)i / (float)segments;
                    const glm::vec3 local = tractorBeam
                        ? glm::vec3(cosf(angle) * radius, sinf(angle) * radius, distance)
                        : glm::vec3(distance, cosf(angle) * radius, sinf(angle) * radius);
                    glVertex3fv(glm::value_ptr(point(local)));
                }
                glEnd();
            }
        } else if (ent.className.find("light_bridge") != std::string::npos || ent.className == "prop_wall_projector") {
            // Bright plane plus boundary makes the projected bridge visible at a glance.
            glColor3f(0.2f, 0.6f, 1.0f);
            glBegin(GL_QUADS);
            glVertex3fv(glm::value_ptr(point(glm::vec3(-64.f, -8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(64.f, -8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(64.f, 8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(-64.f, 8.f, 0.f))));
            glEnd();
            glBegin(GL_LINE_LOOP);
            glVertex3fv(glm::value_ptr(point(glm::vec3(-64.f, -8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(64.f, -8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(64.f, 8.f, 0.f))));
            glVertex3fv(glm::value_ptr(point(glm::vec3(-64.f, 8.f, 0.f))));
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
    return vp.ProjectLocal(world);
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
    if (!gizmo_.targetId || selection_.Count() != 1 || !selection_.IsSelected(gizmo_.targetId)) return;
    // Determine gizmo origin: current dragged position if dragging, else target origin
    glm::vec3 origin = gizmo_.origin;
    if (gizmo_.dragging && gizmoMode_ == GizmoMode::Translate) {
        int component = static_cast<int>(gizmo_.active) - 1;
        if (component >= 0 && component < 3)
            origin[component] += std::round(gizmo_.offset[component] / std::max(1, gridSnap_)) * std::max(1, gridSnap_);
    }

    const float axisLen = 64.f;

    // Save matrix state, switch to viewport-local pixel space
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    ImVec2 cs = vp.contentSize();
    glOrtho(0.0, cs.x, cs.y, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glLineWidth(gizmoMode_ == GizmoMode::Rotate ? 7.f : 3.5f);

    // Draw axes as screen-space lines / rotation rings
    glm::vec2 sOrigin = ProjectToScreen(origin, vp);
    if (sOrigin.x < -1e4f || sOrigin.x > 1e4f) {
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW); glPopMatrix();
        return;
    }

    if (gizmoMode_ == GizmoMode::Rotate) {
        // Draw rotation rings: for each axis, a circle in the plane perpendicular
        // to that axis, centered on the gizmo origin.
        const int segments = 32;
        for (int i = 0; i < 3; ++i) {
            GizmoAxis axis = static_cast<GizmoAxis>(i + 1);
            glm::vec3 dir = GizmoAxisDir(axis);
            // Two screen-space tangent vectors spanning the ring plane
            glm::vec3 worldUp = std::abs(dir.z) > 0.9f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(0.f, 0.f, 1.f);
            glm::vec3 t1 = glm::normalize(glm::cross(dir, worldUp));
            if (glm::length(t1) < 1e-4f) t1 = glm::vec3(1.f, 0.f, 0.f);
            glm::vec3 t2 = glm::normalize(glm::cross(dir, t1));
            glm::vec2 sT1 = ProjectToScreen(origin + t1 * axisLen, vp);
            glm::vec2 sT2 = ProjectToScreen(origin + t2 * axisLen, vp);
            glm::vec2 r1 = sT1 - sOrigin;
            glm::vec2 r2 = sT2 - sOrigin;

            glm::vec3 color;
            switch (axis) {
                case GizmoAxis::X: color = (gizmo_.active == axis) ? glm::vec3(1.f, 0.6f, 0.f) : glm::vec3(1.f, 0.f, 0.f); break;
                case GizmoAxis::Y: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 1.f, 0.f) : glm::vec3(0.f, 1.f, 0.f); break;
                case GizmoAxis::Z: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 0.6f, 1.f) : glm::vec3(0.f, 0.f, 1.f); break;
                default: color = glm::vec3(0.5f); break;
            }
            glColor3f(color.x, color.y, color.z);
            // A generous stroke makes the rings read clearly and gives the
            // mouse target a visual width that matches its hit tolerance.
            glLineWidth(gizmo_.active == axis ? 9.f : 7.f);
            glBegin(GL_LINE_LOOP);
            for (int s = 0; s < segments; ++s) {
                float ang = 2.f * 3.1415926f * (float)s / (float)segments;
                glm::vec2 pt = sOrigin + r1 * cosf(ang) + r2 * sinf(ang);
                glVertex2f(pt.x, pt.y);
            }
            glEnd();
        }
    } else {
        // Translate mode: draw axis lines
        for (int i = 0; i < 3; ++i) {
            GizmoAxis axis = static_cast<GizmoAxis>(i + 1);
            glm::vec3 dir = GizmoAxisDir(axis);
            glm::vec2 sEnd = ProjectToScreen(origin + dir * axisLen, vp);
            if (sEnd.x < -1e4f || sEnd.x > 1e4f) continue;

            glm::vec3 color;
            switch (axis) {
                case GizmoAxis::X: color = (gizmo_.active == axis) ? glm::vec3(1.f, 0.6f, 0.f) : glm::vec3(1.f, 0.f, 0.f); break;
                case GizmoAxis::Y: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 1.f, 0.f) : glm::vec3(0.f, 1.f, 0.f); break;
                case GizmoAxis::Z: color = (gizmo_.active == axis) ? glm::vec3(0.6f, 0.6f, 1.f) : glm::vec3(0.f, 0.f, 1.f); break;
                default: break;
            }
            glColor3f(color.x, color.y, color.z);
            if (gizmoMode_ == GizmoMode::Scale) glLineWidth(gizmo_.active == axis ? 7.f : 5.f);
            glBegin(GL_LINES);
            glVertex2f(sOrigin.x, sOrigin.y);
            glVertex2f(sEnd.x, sEnd.y);
            glEnd();
            glm::vec2 along = sEnd - sOrigin;
            if (gizmoMode_ == GizmoMode::Scale) {
                // Unity-style scale handles: fixed-size squares stay easy to
                // see at every camera distance and match the pick region.
                const float half = gizmo_.active == axis ? 9.f : 8.f;
                glBegin(GL_QUADS);
                glVertex2f(sEnd.x - half, sEnd.y - half);
                glVertex2f(sEnd.x + half, sEnd.y - half);
                glVertex2f(sEnd.x + half, sEnd.y + half);
                glVertex2f(sEnd.x - half, sEnd.y + half);
                glEnd();
                glLineWidth(1.5f);
                glColor3f(0.08f, 0.08f, 0.08f);
                glBegin(GL_LINE_LOOP);
                glVertex2f(sEnd.x - half, sEnd.y - half);
                glVertex2f(sEnd.x + half, sEnd.y - half);
                glVertex2f(sEnd.x + half, sEnd.y + half);
                glVertex2f(sEnd.x - half, sEnd.y + half);
                glEnd();
            } else if (glm::length(along) > 12.f) {
                along = glm::normalize(along);
                glm::vec2 across(-along.y, along.x);
                glm::vec2 base = sEnd - along * 10.f;
                glBegin(GL_TRIANGLES);
                glVertex2f(sEnd.x, sEnd.y);
                glVertex2f(base.x + across.x * 4.f, base.y + across.y * 4.f);
                glVertex2f(base.x - across.x * 4.f, base.y - across.y * 4.f);
                glEnd();
            }
        }
        if (gizmoMode_ == GizmoMode::Scale) {
            const float half = gizmo_.active == GizmoAxis::Uniform ? 10.f : 8.f;
            glColor3f(0.95f, 0.95f, 0.95f);
            glBegin(GL_QUADS);
            glVertex2f(sOrigin.x - half, sOrigin.y - half);
            glVertex2f(sOrigin.x + half, sOrigin.y - half);
            glVertex2f(sOrigin.x + half, sOrigin.y + half);
            glVertex2f(sOrigin.x - half, sOrigin.y + half);
            glEnd();
            glColor3f(0.08f, 0.08f, 0.08f);
            glBegin(GL_LINE_LOOP);
            glVertex2f(sOrigin.x - half, sOrigin.y - half);
            glVertex2f(sOrigin.x + half, sOrigin.y - half);
            glVertex2f(sOrigin.x + half, sOrigin.y + half);
            glVertex2f(sOrigin.x - half, sOrigin.y + half);
            glEnd();
        }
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
}

void App::MoveBrushTo(uint32_t id, const glm::vec3& center) {
    for (auto& brush : brushes_) {
        if (brush.id != id) continue;
        AABB bounds = brush.ComputeBounds();
        if (bounds.IsEmpty()) return;
        glm::vec3 delta = center - bounds.Center();
        for (auto& plane : brush.planes) plane.dist += glm::dot(plane.normal, delta);
        return;
    }
}
void App::MoveEntityTo(uint32_t id, const glm::vec3& pos) {
    for (auto& e : entities_) {
        if (e.id != id) continue;
        const glm::vec3 delta = pos - e.origin;
        const auto partnerIds = FaithPlatePartnerIds(entities_, entityIO_.links(), entityKeyValues_, id);
        e.origin = pos;
        auto updateOrigin = [this](PlacedEntity& entity) {
            auto& kvs = entityKeyValues_[entity.id];
            const std::string val = std::to_string((int)entity.origin.x) + " " +
                std::to_string((int)entity.origin.y) + " " + std::to_string((int)entity.origin.z);
            for (auto& kv : kvs) if (kv.first == "origin") { kv.second = val; return; }
            kvs.emplace_back("origin", val);
        };
        updateOrigin(e);
        for (uint32_t partnerId : partnerIds) if (partnerId != 0)
            for (auto& partner : entities_) if (partner.id == partnerId) {
                partner.origin += delta;
                updateOrigin(partner);
                break;
            }
        return;
    }
}

// Rotate a vector around an axis by angleDeg (Rodrigues' rotation formula).
static glm::vec3 RotateVecAroundAxis(const glm::vec3& v, const glm::vec3& axis, float angleDeg) {
    float a = glm::radians(angleDeg);
    float ca = cosf(a), sa = sinf(a);
    glm::vec3 k = glm::normalize(axis);
    return v * ca + glm::cross(k, v) * sa + k * glm::dot(k, v) * (1.f - ca);
}

// Rotate a point around a center by angleDeg around an axis.
static glm::vec3 RotatePointAround(const glm::vec3& p, const glm::vec3& center,
                                   const glm::vec3& axis, float angleDeg) {
    return center + RotateVecAroundAxis(p - center, axis, angleDeg);
}

void App::RotateBrush(uint32_t id, const glm::vec3& center, GizmoAxis axis, float angleDeg) {
    for (auto& b : brushes_) {
        if (b.id != id) continue;
        glm::vec3 dir = GizmoAxisDir(axis);
        if (glm::length(dir) < 1e-4f) return;
        std::vector<Plane> newPlanes;
        newPlanes.reserve(b.planes.size());
        for (const auto& pl : b.planes) {
            glm::vec3 n = RotateVecAroundAxis(pl.normal, dir, angleDeg);
            // Pick a point on the plane closest to the brush center, rotate it
            // around the center, then recompute dist from the rotated normal.
            glm::vec3 pOnPlane = center - pl.normal * pl.Evaluate(center);
            glm::vec3 pRot = RotatePointAround(pOnPlane, center, dir, angleDeg);
            newPlanes.emplace_back(n, glm::dot(n, pRot));
        }
        b.planes = std::move(newPlanes);
        // Rebuild faceTextures to match plane count if needed
        if (b.faceTextures.size() != b.planes.size()) {
            std::vector<std::string> fresh;
            fresh.reserve(b.planes.size());
            for (size_t i = 0; i < b.planes.size(); ++i)
                fresh.push_back(i < b.faceTextures.size() ? b.faceTextures[i] : DefaultMaterial());
            b.faceTextures = std::move(fresh);
        }
        return;
    }
}

void App::RotateEntity(uint32_t id, GizmoAxis axis, float angleDeg) {
    for (auto& e : entities_) {
        if (e.id != id) continue;
        const auto partnerIds = FaithPlatePartnerIds(entities_, entityIO_.links(), entityKeyValues_, id);
        auto& kvs = entityKeyValues_[e.id];
        // Apply the gizmo's world-axis rotation to the entity orientation.
        // Source stores angles as pitch/yaw/roll, whose axes differ from the
        // editor's world X/Y/Z axes. Updating Euler components directly made
        // the model, preview bounds and picker disagree after rotation.
        glm::vec3 rotateAxis(0.f);
        switch (axis) {
            case GizmoAxis::X: rotateAxis.x = 1.f; break;
            case GizmoAxis::Y: rotateAxis.y = 1.f; break;
            case GizmoAxis::Z: rotateAxis.z = 1.f; break;
            default: return;
        }
        float cur[3] = {0.f, 0.f, 0.f};
        bool found = false;
        for (auto& kv : kvs) {
            if (kv.first == "angles") {
                std::sscanf(kv.second.c_str(), "%f %f %f", &cur[0], &cur[1], &cur[2]);
                found = true;
                break;
            }
        }
        const glm::mat4 current = SourceTransform::AnglesToMatrix(
            SourceTransform::Angles{ cur[0], cur[1], cur[2] });
        const glm::mat4 rotated = glm::rotate(glm::mat4(1.f), glm::radians(angleDeg), rotateAxis) * current;
        const glm::vec3 decomposed = SourceTransform::MatrixToAngles(rotated);
        cur[0] = decomposed.x;
        cur[1] = decomposed.y;
        cur[2] = decomposed.z;
        for (float& value : cur) {
            value = std::remainder(value, 360.f);
            if (value <= -180.f) value += 360.f;
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "%.2f %.2f %.2f", cur[0], cur[1], cur[2]);
        if (found) {
            for (auto& kv : kvs) {
                if (kv.first == "angles") { kv.second = buf; break; }
            }
        } else {
            kvs.emplace_back("angles", buf);
        }
        const glm::vec3 partnerRotateAxis = GizmoAxisDir(axis);
        for (uint32_t partnerId : partnerIds) if (partnerId != 0)
            for (auto& partner : entities_) if (partner.id == partnerId) {
                partner.origin = RotatePointAround(partner.origin, e.origin, partnerRotateAxis, angleDeg);
                auto& partnerKvs = entityKeyValues_[partner.id];
                bool partnerHasAngles = false;
                for (auto& kv : partnerKvs) if (kv.first == "angles") {
                    kv.second = buf;
                    partnerHasAngles = true;
                    break;
                }
                if (!partnerHasAngles) partnerKvs.emplace_back("angles", buf);
                bool originUpdated = false;
                for (auto& kv : partnerKvs) if (kv.first == "origin") {
                    kv.second = std::to_string((int)partner.origin.x) + " " +
                        std::to_string((int)partner.origin.y) + " " + std::to_string((int)partner.origin.z);
                    originUpdated = true;
                    break;
                }
                if (!originUpdated) partnerKvs.emplace_back("origin", std::to_string((int)partner.origin.x) + " " +
                    std::to_string((int)partner.origin.y) + " " + std::to_string((int)partner.origin.z));
                break;
            }
        return;
    }
}

bool App::UpdateGizmoInteraction() {
    if (activeTool_ != ToolType::Selection || placement_.active) {
        gizmo_ = GizmoState();
        return false;
    }
    const auto& selected = selection_.GetSelected();
    if (selected.size() != 1) { gizmo_ = GizmoState(); return false; }
    uint32_t id = *selected.begin();
    bool brush = false, found = false;
    glm::vec3 center(0.f);
    for (const auto& b : brushes_) {
        if (b.id != id) continue;
        AABB bounds = b.ComputeBounds();
        if (!bounds.IsEmpty()) { center = bounds.Center(); brush = true; found = true; }
        break;
    }
    if (!found) for (const auto& e : entities_) {
        if (e.id == id) { center = e.origin; found = true; break; }
    }
    if (!found) { gizmo_ = GizmoState(); return false; }
    if (!gizmo_.dragging) {
        gizmo_.targetId = id;
        gizmo_.isBrush = brush;
        gizmo_.origin = center;
        gizmo_.offset = glm::vec3(0.f);
    }
    Viewport* vp = gizmo_.dragging ? ViewportOfType(gizmo_.view) : HoveredViewport();
    if (!vp) return false;
    const auto& io = ImGui::GetIO();
    glm::vec2 mouse(io.MousePos.x - vp->screenPos().x, io.MousePos.y - vp->screenPos().y);
    constexpr float length = 64.f;
    auto ringPoint = [&](GizmoAxis axis, float angle) {
        glm::vec3 dir = GizmoAxisDir(axis);
        glm::vec3 ref = std::abs(dir.z) > 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
        glm::vec3 u = glm::normalize(glm::cross(dir, ref));
        glm::vec3 v = glm::cross(dir, u);
        return ProjectToScreen(gizmo_.origin + length * (u * std::cos(angle) + v * std::sin(angle)), *vp);
    };
    if (!gizmo_.dragging && io.MouseDown[0] && !prevLeftDown_ && !io.KeyAlt) {
        GizmoAxis best = GizmoAxis::None;
        float bestDistance = gizmoMode_ == GizmoMode::Rotate ? 21.f : 18.f;
        glm::vec2 origin = ProjectToScreen(center, *vp);
        if (gizmoMode_ == GizmoMode::Scale && glm::length(mouse - origin) <= 15.f) {
            best = GizmoAxis::Uniform;
            bestDistance = glm::length(mouse - origin);
        }
        for (int i = 1; i <= 3; ++i) {
            if (best == GizmoAxis::Uniform) break;
            auto axis = static_cast<GizmoAxis>(i);
            if (gizmoMode_ != GizmoMode::Rotate) {
                if (gizmoMode_ == GizmoMode::Scale && !brush) continue;
                glm::vec2 end = ProjectToScreen(center + GizmoAxisDir(axis) * length, *vp);
                float t = 0.f;
                if (glm::length(end - origin) < 8.f) continue;
                if (ScreenPointToAxisDistance(origin, end, mouse, bestDistance, t) && t > 0.15f) {
                    bestDistance = glm::length(mouse - (origin + (end - origin) * t));
                    best = axis;
                }
            } else {
                for (int n = 0; n < 48; ++n) {
                    glm::vec2 a = ringPoint(axis, 6.2831853f * n / 48.f);
                    glm::vec2 b = ringPoint(axis, 6.2831853f * (n + 1) / 48.f);
                    float t = 0.f;
                    if (ScreenPointToAxisDistance(a, b, mouse, bestDistance, t)) {
                        bestDistance = glm::length(mouse - (a + (b - a) * t));
                        best = axis;
                    }
                }
            }
        }
        if (best != GizmoAxis::None) {
            gizmo_.dragging = true;
            gizmo_.active = best;
            gizmo_.view = vp->type();
            gizmo_.dragStartScreen = mouse;
            gizmo_.origin = center;
            if (gizmoMode_ == GizmoMode::Scale && brush)
                for (const auto& b : brushes_) if (b.id == id) gizmo_.originalPlanes = b.planes;
        }
    }
    if (!gizmo_.dragging) return false;
    GizmoAxis axis = gizmo_.active;
    glm::vec3 dir = GizmoAxisDir(axis);
    uint32_t target = gizmo_.targetId;
    bool isBrush = gizmo_.isBrush;
    glm::vec3 pivot = gizmo_.origin;
    if (gizmoMode_ == GizmoMode::Translate) {
        glm::vec2 start = ProjectToScreen(pivot, *vp);
        glm::vec2 end = ProjectToScreen(pivot + dir * length, *vp);
        glm::vec2 projected = end - start;
        float squared = glm::dot(projected, projected);
        if (squared > 1.f) {
            float distance = glm::dot(mouse - gizmo_.dragStartScreen, projected) / squared * length;
            gizmo_.offset = dir * distance;
            glm::vec3 pos = pivot + dir * (std::round(distance / std::max(1, gridSnap_)) * std::max(1, gridSnap_));
            if (isBrush) MoveBrushTo(target, pos); else MoveEntityTo(target, pos);
        }
    } else if (gizmoMode_ == GizmoMode::Scale) {
        if (isBrush) {
            glm::vec3 scale(1.f);
            if (axis == GizmoAxis::Uniform) {
                scale = glm::vec3(std::clamp(std::exp(-(mouse.y - gizmo_.dragStartScreen.y) / 100.f), 0.02f, 100.f));
            } else {
                glm::vec2 start = ProjectToScreen(pivot, *vp);
                glm::vec2 end = ProjectToScreen(pivot + dir * length, *vp);
                glm::vec2 projected = end - start;
                float squared = glm::dot(projected, projected);
                if (squared <= 1.f) return true;
                float factor = std::max(0.02f, 1.f + glm::dot(mouse - gizmo_.dragStartScreen, projected) / squared);
                scale[static_cast<int>(axis) - 1] = factor;
            }
            for (auto& b : brushes_) if (b.id == target) {
                b.planes = gizmo_.originalPlanes;
                for (auto& p : b.planes) {
                    glm::vec3 n = p.normal / scale;
                    float len = glm::length(n);
                    p.dist = (p.dist - glm::dot(p.normal, pivot) + glm::dot(n, pivot)) / len;
                    p.normal = n / len;
                }
            }
        }
    } else {
        glm::vec3 ref = std::abs(dir.z) > 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
        glm::vec3 u = glm::normalize(glm::cross(dir, ref));
        glm::vec3 v = glm::cross(dir, u);
        glm::vec2 o = ProjectToScreen(pivot, *vp);
        glm::vec2 a = ProjectToScreen(pivot + u * length, *vp) - o;
        glm::vec2 b = ProjectToScreen(pivot + v * length, *vp) - o;
        float det = a.x * b.y - a.y * b.x;
        if (std::abs(det) > 1.f) {
            auto angleAt = [&](glm::vec2 p) {
                p -= o;
                return std::atan2((a.x * p.y - a.y * p.x) / det,
                                  (p.x * b.y - p.y * b.x) / det);
            };
            float angle = glm::degrees(angleAt(mouse) - angleAt(gizmo_.dragStartScreen));
            while (angle > 180.f) angle -= 360.f;
            while (angle < -180.f) angle += 360.f;
            if (rotationSnap_ && !(SDL_GetModState() & KMOD_SHIFT))
                angle = std::round(angle / 90.f) * 90.f;
            float& previous = gizmo_.offset[static_cast<int>(axis) - 1];
            float delta = angle - previous;
            if (isBrush) RotateBrush(target, pivot, axis, delta); else RotateEntity(target, axis, delta);
            previous = angle;
        }
    }
    if (!io.MouseDown[0]) {
        if (gizmoMode_ == GizmoMode::Translate) {
            glm::vec3 end = pivot + dir * (std::round(glm::dot(gizmo_.offset, dir) / std::max(1, gridSnap_)) * std::max(1, gridSnap_));
            if (glm::length(end - pivot) > 0.001f) {
                auto apply = [this, target, isBrush](glm::vec3 p) {
                    if (isBrush) MoveBrushTo(target, p); else MoveEntityTo(target, p);
                };
                undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                    [apply, end]() { apply(end); }, [apply, pivot]() { apply(pivot); }, "Move Selection"));
            }
        } else if (gizmoMode_ == GizmoMode::Scale) {
            std::vector<Plane> before = gizmo_.originalPlanes, after;
            for (const auto& b : brushes_) if (b.id == target) after = b.planes;
            auto apply = [this, target](const std::vector<Plane>& planes) {
                for (auto& b : brushes_) if (b.id == target) { b.planes = planes; break; }
            };
            if (!after.empty() && !before.empty())
                undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                    [apply, after]() { apply(after); }, [apply, before]() { apply(before); }, "Scale Block"));
        } else {
            float angle = gizmo_.offset[static_cast<int>(axis) - 1];
            if (std::abs(angle) > 0.01f) {
                // Undo the preview before the command executes its first Do().
                if (isBrush) RotateBrush(target, pivot, axis, -angle);
                else RotateEntity(target, axis, -angle);
                auto rotate = [this, target, isBrush, pivot, axis](float amount) {
                    if (isBrush) RotateBrush(target, pivot, axis, amount);
                    else RotateEntity(target, axis, amount);
                };
                undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                    [rotate, angle]() { rotate(angle); }, [rotate, angle]() { rotate(-angle); }, "Rotate Selection"));
            }
        }
        gizmo_.dragging = false;
        gizmo_.active = GizmoAxis::None;
        return false;
    }

    return gizmo_.dragging;
}
// --- Entity link drag-to-connect (Beginner mode) ---------------------------

// Find the placed entity whose projected origin is closest to the local mouse
// position in the currently hovered viewport.
uint32_t App::FindEntityUnderMouse(const glm::vec2& local, float threshold) {
    Viewport* hv = HoveredViewport();
    if (!hv) return 0;
    uint32_t bestId = 0;
    float bestDist = threshold;
    for (const auto& e : entities_) {
        glm::vec2 s = hv->ProjectLocal(e.origin);
        if (s.x < -1e4f || s.x > 1e4f) continue;
        float d = glm::length(s - local);
        if (d < bestDist) { bestDist = d; bestId = e.id; }
    }
    return bestId;
}

bool App::UpdateEntityLinkInteraction() {
    if (activeTool_ != ToolType::Selection || placement_.active) {
        linkDragging_ = false;
        linkSourceId_ = 0;
        return false;
    }
    const ImGuiIO& io = ImGui::GetIO();
    Viewport* hv = HoveredViewport();
    glm::vec2 local(0.f);
    if (hv) local = glm::vec2(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);

    if (io.MouseDown[0] && io.KeyAlt) {
        if (io.KeyAlt && !linkDragging_ && !prevLeftDown_ && !gizmo_.dragging && hv) {
            uint32_t src = FindEntityUnderMouse(local, 14.f);
            if (src != 0) {
                linkDragging_ = true;
                linkSourceId_ = src;
                linkStartScreen_ = local;
                linkView_ = hv->type();
            }
        }
    } else {
        if (linkDragging_) {
            uint32_t dst = hv ? FindEntityUnderMouse(local, 20.f) : 0;
            if (dst != 0 && dst != linkSourceId_) {
                IOLink link;
                link.srcEntityId = linkSourceId_;
                link.dstEntityId = dst;
                link.srcOutput = "OnTrigger";
                link.dstInput = "Trigger";
                for (auto& ent : entities_) {
                    if (ent.id == linkSourceId_) {
                        if (ent.className.find("button") != std::string::npos) link.srcOutput = "OnPressed";
                        else if (ent.className == "trigger_multiple") link.srcOutput = "OnStartTouch";
                        if (const auto* fgd = FindEntity(fgdDoc_, ent.className); fgd && !fgd->outputs.empty())
                            link.srcOutput = fgd->outputs.front().name;
                    }
                    if (ent.id == dst) {
                        if (ent.targetname.empty()) ent.targetname = ent.className + "_" + std::to_string(ent.id);
                        if (ent.className.find("door") != std::string::npos) link.dstInput = "Open";
                        if (const auto* fgd = FindEntity(fgdDoc_, ent.className); fgd && !fgd->inputs.empty() &&
                            ent.className.find("door") == std::string::npos)
                            link.dstInput = fgd->inputs.front().name;
                    }
                }
                EntityIO before = entityIO_, after = before;
                after.AddLink(link);
                undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                    [this, after]() { entityIO_ = after; },
                    [this, before]() { entityIO_ = before; }, "Connect Entities"));
            }
            linkDragging_ = false;
            linkSourceId_ = 0;
        }
    }
    return linkDragging_;
}

void App::RenderEntityLinkDrag(Viewport& vp) {
    if (!linkDragging_ || vp.type() != linkView_) return;

    const ImGuiIO& io = ImGui::GetIO();
    ImVec2 cs = vp.contentSize();
    glm::vec2 mouse(io.MousePos.x - vp.screenPos().x, io.MousePos.y - vp.screenPos().y);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, cs.x, cs.y, 0.0, -1.0, 1.0);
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
    return MouseToWorldOnPlane(screen, vp);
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
    if (brush.faceTextures.size() == 6) newBrush.faceTextures = brush.faceTextures;
    else for (int i = 0; i < 6; ++i) newBrush.faceTextures.push_back(DefaultMaterial());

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
    if (kept.planes.empty()) {
        clipTool_.active = false;
        fprintf(stderr, "Clip discarded entire brush #%u\n", brushId);
        return;
    }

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
    Viewport* hv = HoveredViewport();
    bool leftDown = io.MouseDown[0];

    if (leftDown) {
        if (!clipTool_.active) {
            if (!hv || hv->type() == Viewport::Type::Perspective3D) return false;
            glm::vec2 local(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
            clipTool_.viewType = hv->type();
            clipTool_.dragStart = SnapToGrid(UnprojectToViewportPlane(local, *hv));
            clipTool_.dragEnd = clipTool_.dragStart;
            clipTool_.active = true;
        } else {
            Viewport* v = ViewportOfType(clipTool_.viewType);
            glm::vec2 local(io.MousePos.x - v->screenPos().x, io.MousePos.y - v->screenPos().y);
            clipTool_.dragEnd = SnapToGrid(UnprojectToViewportPlane(local, *v));
        }
    } else {
        if (clipTool_.active) {
            // Releasing without pressing Enter discards the drag; press Enter to apply.
            // Keep drag state only while the mouse button is held.
            // (Enter is handled in ProcessInput; here we keep the last line visible
            // until Enter/Esc.) For a smooth workflow, auto-apply if line is long enough.
            float len = glm::length(clipTool_.dragEnd - clipTool_.dragStart);
            if (len > 4.f && activeTool_ == ToolType::Clip) {
                // Keep the drag alive for Enter; nothing to do here.
            }
        }
    }
    return clipTool_.active;
}

void App::RenderClipLine(Viewport& vp) {
    if (!clipTool_.active) return;
    if (vp.type() != clipTool_.viewType) return;  // only draw in the active viewport

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    ImVec2 cs = vp.contentSize();
    glOrtho(0.0, cs.x, cs.y, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.f);
    glColor3f(1.0f, 0.8f, 0.0f);  // orange clip line

    glm::vec2 s1 = ProjectToScreen(clipTool_.dragStart, vp);
    glm::vec2 s2 = ProjectToScreen(clipTool_.dragEnd, vp);
    if (s1.x > -1e4f && s2.x > -1e4f) {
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
    Viewport* hv = HoveredViewport();
    if (!hv) return -1;

    int bestIdx = -1;
    float bestDist = threshold;
    for (int i = 0; i < 8; ++i) {
        glm::vec2 s = ProjectToScreen(corners[i], *hv);
        if (s.x < -1e4f) continue;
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
    Viewport* hv = HoveredViewport();

    if (io.MouseDown[0]) {
        if (!vertexTool_.dragging) {
            if (!hv) return false;
            glm::vec2 mouse(io.MousePos.x - hv->screenPos().x, io.MousePos.y - hv->screenPos().y);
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
                vertexUndoPushed_ = false;
            }
        } else {
            Viewport* v = ViewportOfType(hv ? hv->type() : Viewport::Type::TopXY);
            glm::vec2 local(io.MousePos.x - v->screenPos().x, io.MousePos.y - v->screenPos().y);
            glm::vec3 newPos = SnapToGrid(MouseToWorldOnPlane(local, *v));
            if (v->type() == Viewport::Type::TopXY) {
                newPos.x = newPos.x;
                newPos.y = newPos.y;
                newPos.z = vertexTool_.dragStart.z;
            } else if (v->type() == Viewport::Type::FrontYZ) {
                newPos.x = vertexTool_.dragStart.x;
            } else {
                newPos.y = vertexTool_.dragStart.y;
            }
            vertexTool_.dragOffset = newPos - vertexTool_.dragStart;
            ApplyVertexMove();
        }
    } else {
        if (vertexTool_.dragging && vertexUndoPushed_) {
            // Push a single undo step for the completed vertex move
            uint32_t brushId = vertexTool_.brushId;
            Brush before = vertexUndoBrush_;
            Brush after;
            bool found = false;
            for (auto& b : brushes_) {
                if (b.id == brushId) { after = b; found = true; break; }
            }
            if (found) {
                undoStack_.Push(std::make_unique<LambdaCommand<
                    std::function<void()>,
                    std::function<void()>>>(
                    [this, brushId, after]() {
                        for (auto& b : brushes_) if (b.id == brushId) { b = after; break; }
                    },
                    [this, brushId, before]() {
                        for (auto& b : brushes_) if (b.id == brushId) { b = before; break; }
                    },
                    "Move Vertex"));
            }
            vertexUndoPushed_ = false;
        }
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

    Brush* brush = &brushes_[brushIdx];
    // Snapshot the brush once at drag start for a single undo step
    if (!vertexUndoPushed_) {
        vertexUndoBrush_ = *brush;
        vertexUndoPushed_ = true;
    }
    AABB box = brush->ComputeBounds();
    auto corners = box.Corners();

    corners[vertexTool_.vertexIdx] += vertexTool_.dragOffset;

    AABB newBox;
    for (const auto& p : corners) newBox.AddPoint(p);
    if (newBox.IsEmpty()) return;

    glm::vec3 minP = newBox.min;
    glm::vec3 maxP = newBox.max;
    std::vector<std::string> oldTex = brush->faceTextures;
    brush->planes.clear();
    brush->faceTextures.clear();
    brush->planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    brush->planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    brush->planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));
    if (oldTex.size() == 6) brush->faceTextures = oldTex;
    else for (int i = 0; i < 6; ++i) brush->faceTextures.push_back(DefaultMaterial());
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

    glPointSize(7.f);
    glBegin(GL_POINTS);
    for (int i = 0; i < 8; ++i) {
        if (vertexTool_.dragging && vertexTool_.vertexIdx == i)
            glColor3f(1.f, 0.2f, 0.1f);
        else
            glColor3f(0.2f, 1.f, 0.3f);
        glVertex3fv(glm::value_ptr(corners[i]));
    }
    glEnd();
    glPointSize(1.f);
}

// Helper: 12 edges of an axis-aligned box
static const int kBoxEdges[12][2] = {
    {0,1},{1,2},{2,3},{3,0},
    {4,5},{5,6},{6,7},{7,4},
    {0,4},{1,5},{2,6},{3,7},
};

void App::RenderBrushInViewport(Brush& brush, Viewport& vp) {
    if (vp.type() == Viewport::Type::Perspective3D) DrawBrush3D(brush, vp);
    else DrawBrush2D(brush, vp);
}

void App::DrawBrush2D(Brush& brush, Viewport& vp) {
    bool selected = selection_.IsSelected(brush.id);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glLineWidth(selected ? 2.4f : 1.3f);
    if (selected) glColor3f(1.f, 0.65f, 0.15f);
    else glColor3f(0.62f, 0.66f, 0.72f);
    glBegin(GL_LINES);
    for (size_t i = 0; i < brush.planes.size(); ++i) {
        auto face = brush.FaceVertices(i);
        for (size_t j = 0; j < face.size(); ++j) {
            glVertex3fv(glm::value_ptr(face[j]));
            glVertex3fv(glm::value_ptr(face[(j + 1) % face.size()]));
        }
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void App::DrawBrush3D(Brush& brush, Viewport& vp) {
    bool selected = selection_.IsSelected(brush.id);
    auto mode = vp.drawMode();
    for (size_t i = 0; i < brush.planes.size(); ++i) {
        auto face = brush.FaceVertices(i);
        if (face.size() < 3) continue;
        glm::vec3 n = brush.planes[i].normal;
        if (mode != Viewport::DrawMode::Wireframe) {
            GLuint texture = 0;
            if (mode == Viewport::DrawMode::Textured && i < brush.faceTextures.size())
                texture = GetTextureGL(brush.faceTextures[i]);
            float shade = 0.65f + 0.3f * std::max(0.f, n.z);
            if (texture) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, texture);
                glColor3f(shade, shade, shade);
            } else {
                glDisable(GL_TEXTURE_2D);
                glColor3f(0.58f * shade, 0.62f * shade, 0.70f * shade);
            }
            glBegin(GL_TRIANGLES);
            for (size_t j = 1; j + 1 < face.size(); ++j) {
                for (size_t k : {size_t(0), j, j + 1}) {
                    const auto& p = face[k];
                    glm::vec3 a = glm::abs(n);
                    if (a.x > a.y && a.x > a.z) glTexCoord2f(p.y / 64.f, p.z / 64.f);
                    else if (a.y > a.z) glTexCoord2f(p.x / 64.f, p.z / 64.f);
                    else glTexCoord2f(p.x / 64.f, p.y / 64.f);
                    glVertex3fv(glm::value_ptr(p));
                }
            }
            glEnd();
            glDisable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        if (selected || mode == Viewport::DrawMode::Wireframe) {
            glColor3f(selected ? 1.f : 0.75f, selected ? 0.65f : 0.80f, selected ? 0.15f : 0.88f);
            glLineWidth(selected ? 2.4f : 1.2f);
            glBegin(GL_LINES);
            for (size_t j = 0; j < face.size(); ++j) {
                glVertex3fv(glm::value_ptr(face[j]));
                glVertex3fv(glm::value_ptr(face[(j + 1) % face.size()]));
            }
            glEnd();
        }
    }
}
std::string App::ResolveEntityModel(const PlacedEntity& ent) const {
    auto modelFromText = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        size_t start = text.find("models/");
        size_t end = text.find(".mdl", start);
        if (start == std::string::npos || end == std::string::npos) return std::string{};
        return text.substr(start, end + 4 - start);
    };
    if (ent.className == "prop_weighted_cube") {
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
            for (const auto& kv : it->second) if (kv.first == "cube_type" && std::atoi(kv.second.c_str()) == 2)
                return "models/props/reflection_cube.mdl";
        }
        return "models/props/metal_box.mdl";
    }
    if (ent.className == "prop_tractor_beam") {
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
            for (const auto& kv : it->second) {
                std::string key = kv.first;
                std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                std::string value = kv.second;
                std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                if (key == "use128model" &&
                    (value == "1" || value == "true" || value == "yes"))
                    return "models/props_ingame/tractor_beam_128.mdl";
            }
        }
    }
    if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
        for (const auto& kv : it->second) if (kv.first == "model") {
            std::string model = modelFromText(kv.second);
            if (!model.empty()) return model;
        }
    }
    if (const FGDEntity* fgd = FindEntity(fgdDoc_, ent.className)) {
        for (const auto& [name, value] : fgd->classProperties) {
            std::string key = name;
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            if (key.find("studio") == std::string::npos && key.find("model") == std::string::npos) continue;
            std::string model = modelFromText(value);
            if (!model.empty()) return model;
        }
    }
    return {};
}

AABB App::EntityLocalBounds(const PlacedEntity& ent) const {
    // Portal 2's floor button is a ground-mounted disk. Its studio reference
    // mesh has a vertical axis in the opposite direction from the in-game
    // placed model, so use a flat local footprint and then apply entity angles.
    if (ent.className == "prop_floor_button") {
        AABB buttonBounds;
        buttonBounds.AddPoint(glm::vec3(-64.f, -64.f, -8.f));
        buttonBounds.AddPoint(glm::vec3(64.f, 64.f, 24.f));
        return buttonBounds;
    }
    const std::string modelPath = ResolveEntityModel(ent);
    if (!modelPath.empty()) {
        const auto model = studioModelCache_.find(modelPath);
        if (model != studioModelCache_.end() && !model->second.hitboxBounds.IsEmpty())
            return model->second.hitboxBounds;
    }
    const glm::vec3 extent = EntityPreviewExtent(ent);
    AABB fallback;
    fallback.AddPoint(-extent);
    fallback.AddPoint(extent);
    return fallback;
}

bool App::DrawStudioModel(const PlacedEntity& ent, const std::string& modelOverride) {
    if (!vpkMount_.IsOpen()) return false;
    std::string modelPath = modelOverride.empty() ? ResolveEntityModel(ent) : modelOverride;
    if (modelPath.empty()) return false;
    auto& cached = studioModelCache_[modelPath];
    if (!cached.attempted) {
        cached.attempted = true;
        auto mdl = vpkMount_.ReadEntry(modelPath);
        if (!mdl && dlcVpk_.IsOpen()) mdl = dlcVpk_.ReadEntry(modelPath);
        std::string base = modelPath.substr(0, modelPath.size() - 4);
        std::optional<std::vector<unsigned char>> vtx;
        for (const char* suffix : {".dx90.vtx", ".dx80.vtx", ".sw.vtx", ".vtx"}) {
            vtx = vpkMount_.ReadEntry(base + suffix);
            if (!vtx && dlcVpk_.IsOpen()) vtx = dlcVpk_.ReadEntry(base + suffix);
            if (vtx) break;
        }
        auto vvd = vpkMount_.ReadEntry(base + ".vvd");
        if (!vvd && dlcVpk_.IsOpen()) vvd = dlcVpk_.ReadEntry(base + ".vvd");
        if (!mdl || !vtx || !vvd) return false;
        mdlpp::StudioModel studio;
        if (!studio.open(*mdl, *vtx, *vvd)) return false;
        mdlpp::BakedModel baked = studio.processModelData();

        cached.boneParents.reserve(studio.mdl.bones.size());
        cached.poseToBone.reserve(studio.mdl.bones.size());
        glm::vec4 identityRotation(0.f, 0.f, 0.f, 1.f);
        CachedStudioModel::Pose bindPose;
        for (const auto& bone : studio.mdl.bones) {
            glm::mat4 poseToBone(1.f);
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 4; ++col)
                    poseToBone[col][row] = bone.poseToBone[row][col];
            cached.boneParents.push_back(bone.parent);
            cached.poseToBone.push_back(poseToBone);
            bindPose.positions.emplace_back(bone.position[0], bone.position[1], bone.position[2]);
            bindPose.rotations.emplace_back(bone.rotationQuat[0], bone.rotationQuat[1],
                                            bone.rotationQuat[2], bone.rotationQuat[3]);
        }
        cached.poses.emplace("bindpose", bindPose);

        for (const auto& sequence : studio.mdl.sequences) {
            if (sequence.label.empty() || sequence.animIndices.empty()) continue;
            CachedStudioModel::Pose pose = bindPose;
            for (int16_t animIndex : sequence.animIndices) {
                if (animIndex < 0 || static_cast<size_t>(animIndex) >= studio.mdl.animations.size()) continue;
                const auto& animation = studio.mdl.animations[static_cast<size_t>(animIndex)];
                for (const auto& animBone : animation.boneAnimations) {
                    const size_t boneIndex = animBone.bone;
                    if (boneIndex >= pose.rotations.size()) continue;
                    if (std::holds_alternative<sourcepp::math::QuatCompressed48>(animBone.staticRotation)) {
                        const auto q = std::get<sourcepp::math::QuatCompressed48>(animBone.staticRotation).decompress();
                        pose.rotations[boneIndex] = glm::vec4(q[0], q[1], q[2], q[3]);
                    } else if (std::holds_alternative<sourcepp::math::QuatCompressed64>(animBone.staticRotation)) {
                        // sourcepp currently models this packed 64-bit value as
                        // 12 bytes on MSVC. Decode the actual eight-byte disk format.
                        const auto& packedValue = std::get<sourcepp::math::QuatCompressed64>(animBone.staticRotation);
                        uint64_t packed = 0;
                        std::memcpy(&packed, &packedValue, sizeof(packed));
                        const glm::quat q = StudioSkinning::DecodeCompressedQuat64(packed);
                        pose.rotations[boneIndex] = glm::vec4(q.x, q.y, q.z, q.w);
                    }
                    if (animBone.staticPosition) {
                        const auto p = animBone.staticPosition->decompress();
                        pose.positions[boneIndex] = glm::vec3(p[0], p[1], p[2]);
                    }
                }
            }
            std::string label = sequence.label;
            std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            cached.poses[label] = std::move(pose);
        }
        cached.positions.reserve(baked.vertices.size());
        cached.normals.reserve(baked.vertices.size());
        cached.texcoords.reserve(baked.vertices.size());
        cached.boneWeights.reserve(baked.vertices.size());
        cached.vertexBones.reserve(baked.vertices.size());
        for (const auto& vertex : baked.vertices) {
            cached.positions.emplace_back(vertex.position[0], vertex.position[1], vertex.position[2]);
            cached.normals.emplace_back(vertex.normal[0], vertex.normal[1], vertex.normal[2]);
            cached.texcoords.emplace_back(vertex.uv[0], vertex.uv[1]);
            cached.boneWeights.push_back({ vertex.boneWeight.weight[0], vertex.boneWeight.weight[1], vertex.boneWeight.weight[2] });
            cached.vertexBones.push_back({ vertex.boneWeight.bones[0], vertex.boneWeight.bones[1], vertex.boneWeight.bones[2] });
        }
        // Derive the editor bounds from the same skinned reference-pose mesh
        // vertices that DrawStudioModel renders. Studio hitboxes are bone-local
        // and can be offset or oversized for gameplay; treating them as model
        // coordinates makes floor and wall props display a misplaced box.
        const auto bindMatrices = StudioSkinning::BuildSkinMatrices(cached.boneParents,
            cached.poseToBone, bindPose.positions, bindPose.rotations);
        for (size_t i = 0; i < cached.positions.size(); ++i) {
            cached.hitboxBounds.AddPoint(StudioSkinning::SkinPosition(cached.positions[i],
                cached.boneWeights[i], cached.vertexBones[i], bindMatrices));
        }
        auto textureForMaterial = [&](int materialIndex) {
            std::string textureName;
            if (materialIndex < 0 || (size_t)materialIndex >= studio.mdl.materials.size()) return textureName;
            const std::string& material = studio.mdl.materials[(size_t)materialIndex].name;
            std::vector<std::string> candidates;
            for (const auto& directory : studio.mdl.materialDirectories) {
                std::string path = directory;
                if (!path.empty() && path.back() != '/') path.push_back('/');
                path += material;
                candidates.push_back(std::move(path));
            }
            candidates.push_back(material);
            for (std::string path : candidates) {
                if (path.size() >= 4 && path.substr(path.size() - 4) == ".vmt") path.resize(path.size() - 4);
                auto vmt = vpkMount_.ReadEntry("materials/" + path + ".vmt");
                if (!vmt && dlcVpk_.IsOpen()) vmt = dlcVpk_.ReadEntry("materials/" + path + ".vmt");
                if (!vmt) continue;
                std::string text(vmt->begin(), vmt->end());
                std::string lower = text;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                size_t key = lower.find("$basetexture");
                if (key == std::string::npos) continue;
                size_t start = key + 12;
                while (start < text.size() && (std::isspace((unsigned char)text[start]) || text[start] == '"')) ++start;
                size_t end = start;
                while (end < text.size() && !std::isspace((unsigned char)text[end]) && text[end] != '"') ++end;
                if (end > start) { textureName = text.substr(start, end - start); break; }
            }
            return textureName;
        };
        for (const auto& mesh : baked.meshes) {
            CachedStudioModel::Mesh out;
            out.indices.assign(mesh.indices.begin(), mesh.indices.end());
            out.textureName = textureForMaterial(mesh.materialIndex);
            // The DLC reflection cube's material lookup can resolve through a
            // similarly named legacy shell VMT. Portal 2's clean redirection
            // cube shell is this dedicated texture in the DLC VPK.
            if (modelPath == "models/props/reflection_cube.mdl")
                out.textureName = "models/props/reflecto_cube_shell";
            for (const auto& family : studio.mdl.skins) {
                int familyMaterial = mesh.materialIndex;
                if (mesh.materialIndex >= 0 && (size_t)mesh.materialIndex < family.size())
                    familyMaterial = family[(size_t)mesh.materialIndex];
                out.skinTextureNames.push_back(textureForMaterial(familyMaterial));
            }
            if (modelPath == "models/props/reflection_cube.mdl")
                for (auto& skinTexture : out.skinTextureNames)
                    skinTexture = "models/props/reflecto_cube_shell";
            cached.meshes.push_back(std::move(out));
        }
    }
    if (cached.positions.empty() || cached.meshes.empty()) return false;

    // Studio vertices in VVD are authored in the model's bind space. Source
    // renders them through the current bone pose and each bone's poseToBone
    // matrix; drawing the raw positions leaves moving props visibly assembled
    // differently from the game.
    const CachedStudioModel::Pose* activePose = nullptr;
    if (ent.className == "prop_tractor_beam") {
        bool forward = true; // prop_tractor_beam's default linearForce is +250.
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
            for (const auto& [key, value] : it->second) {
                std::string lowerKey = key;
                std::transform(lowerKey.begin(), lowerKey.end(), lowerKey.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                if (lowerKey != "linearforce") continue;
                char* end = nullptr;
                const float force = std::strtof(value.c_str(), &end);
                if (end != value.c_str()) forward = force >= 0.f;
                break;
            }
        }
        const auto pose = cached.poses.find(forward ? "forward" : "backwards");
        if (pose != cached.poses.end()) activePose = &pose->second;
    }
    if (!activePose) {
        const auto bindPose = cached.poses.find("bindpose");
        if (bindPose != cached.poses.end()) activePose = &bindPose->second;
    }

    std::vector<glm::mat4> skinMatrices(cached.boneParents.size(), glm::mat4(1.f));
    if (activePose && activePose->positions.size() == cached.boneParents.size() &&
        activePose->rotations.size() == cached.boneParents.size() && cached.poseToBone.size() == cached.boneParents.size()) {
        skinMatrices = StudioSkinning::BuildSkinMatrices(cached.boneParents, cached.poseToBone,
            activePose->positions, activePose->rotations);
    }

    std::vector<glm::vec3> skinnedPositions(cached.positions.size());
    std::vector<glm::vec3> skinnedNormals(cached.normals.size());
    for (size_t i = 0; i < cached.positions.size(); ++i) {
        skinnedPositions[i] = StudioSkinning::SkinPosition(
            cached.positions[i], cached.boneWeights[i], cached.vertexBones[i], skinMatrices);
        skinnedNormals[i] = StudioSkinning::SkinNormal(
            cached.normals[i], cached.boneWeights[i], cached.vertexBones[i], skinMatrices);
    }

    const glm::mat4 transform = EntityModelTransform(ent, EntityAngles(ent, entityKeyValues_), modelPath);
    glm::mat3 normalTransform = glm::transpose(glm::inverse(glm::mat3(transform)));
    glm::vec3 baseColor = selection_.IsSelected(ent.id) ? glm::vec3(1.f, 0.58f, 0.28f) : glm::vec3(0.78f, 0.84f, 0.9f);
    const glm::vec3 lightDir = glm::normalize(glm::vec3(-0.4f, -0.5f, 0.8f));
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    int modelSkin = 0;
    if (ent.className == "prop_weighted_cube") {
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end())
            for (const auto& kv : it->second) if (kv.first == "cube_type") {
                if (std::atoi(kv.second.c_str()) == 1) modelSkin = 1;
                break;
            }
    }
    for (const auto& mesh : cached.meshes) {
        const std::string& textureName = modelSkin >= 0 && (size_t)modelSkin < mesh.skinTextureNames.size()
            ? mesh.skinTextureNames[(size_t)modelSkin] : mesh.textureName;
        unsigned int texture = textureName.empty() ? 0 : GetTextureGL(textureName);
        if (texture) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, texture); }
        else glDisable(GL_TEXTURE_2D);
        glBegin(GL_TRIANGLES);
        for (uint32_t index : mesh.indices) {
            if (index >= skinnedPositions.size()) continue;
            glm::vec3 normal = glm::normalize(normalTransform * skinnedNormals[index]);
            float shade = 0.38f + 0.62f * std::max(0.f, glm::dot(normal, lightDir));
            if (texture) glColor3f(shade, shade, shade);
            else glColor3f(baseColor.r * shade, baseColor.g * shade, baseColor.b * shade);
            glTexCoord2f(cached.texcoords[index].x, cached.texcoords[index].y);
            glm::vec3 position = glm::vec3(transform * glm::vec4(skinnedPositions[index], 1.f));
            glVertex3fv(glm::value_ptr(position));
        }
        glEnd();
        if (texture) glBindTexture(GL_TEXTURE_2D, 0);
    }
    glDisable(GL_TEXTURE_2D);
    return true;
}

void App::DrawEntity(Viewport& vp, const PlacedEntity& ent) {
    bool selected = selection_.IsSelected(ent.id);
    glm::vec3 o = ent.origin;
    const glm::vec3 angles = EntityAngles(ent, entityKeyValues_);
    const glm::mat4 previewTransform = EntityTransform(o, angles);
    const auto previewPoint = [&previewTransform](const glm::vec3& local) {
        return glm::vec3(previewTransform * glm::vec4(local, 1.f));
    };

    const bool hasStudioModel = vp.type() == Viewport::Type::Perspective3D && DrawStudioModel(ent);
    const AABB localBounds = EntityLocalBounds(ent);
    const glm::vec3 extent = glm::max(glm::abs(localBounds.min), glm::abs(localBounds.max));

    const auto corners = EntityPreviewCorners(ent, angles, localBounds);

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glLineWidth(selected ? 3.f : 2.f);
    if (selected) glColor3f(1.0f, 0.42f, 0.25f);
    else if (ent.className.find("laser") != std::string::npos) glColor3f(1.f, 0.25f, 0.18f);
    else if (ent.className == "info_target" && ent.targetname.rfind("faithplate_", 0) == 0)
        glColor3f(1.f, 0.72f, 0.2f);
    else if (ent.className.find("door") != std::string::npos) glColor3f(0.85f, 0.85f, 0.9f);
    else if (ent.className.find("funnel") != std::string::npos) glColor3f(0.1f, 0.85f, 1.f);
    else if (ent.className.find("light_bridge") != std::string::npos) glColor3f(0.2f, 0.65f, 1.f);
    else glColor3f(0.28f, 0.84f, 0.94f);
    glBegin(GL_LINES);
    for (auto& e : kBoxEdges) {
        glVertex3fv(glm::value_ptr(corners[e[0]]));
        glVertex3fv(glm::value_ptr(corners[e[1]]));
    }
    glEnd();

    if (vp.type() == Viewport::Type::Perspective3D && ent.className == "trigger_catapult") {
        // Brush entities are easy to miss in a point-entity editor. Outline the
        // actual trigger volume so users can see what will launch the player.
        glColor3f(1.f, 0.48f, 0.08f);
        glLineWidth(selected ? 3.f : 2.f);
        for (const auto& solid : ent.solids) {
            const AABB volume = solid.ComputeBounds();
            if (volume.IsEmpty()) continue;
            const auto volumeCorners = volume.Corners();
            glBegin(GL_LINES);
            for (const auto& edge : kBoxEdges) {
                glVertex3fv(glm::value_ptr(volumeCorners[edge[0]]));
                glVertex3fv(glm::value_ptr(volumeCorners[edge[1]]));
            }
            glEnd();
        }
    }

    if (vp.type() == Viewport::Type::Perspective3D) {
        // Distinct schematic previews make common Portal entities readable
        // before a full game compile, while retaining the same pick bounds.
        if (hasStudioModel) {
            // The real game mesh is the visual; the colored bounds above stay as an editor selection aid.
        } else if (ent.className.find("door") != std::string::npos) {
            glColor3f(0.75f, 0.78f, 0.82f);
            glBegin(GL_LINES);
            const float width = extent.x * 0.9f;
            const float height = extent.z * 0.9f;
            const float depth = -extent.y;
            for (float x : {-width, width}) {
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(x, depth, -height))));
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(x, depth, height))));
            }
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-width, depth, -height)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(width, depth, -height))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-width, depth, height)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(width, depth, height))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0.f, depth, -height * 0.9f)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0.f, depth, height * 0.9f))));
            glEnd();
        } else if (ent.className == "trigger_catapult") {
            glColor3f(1.f, 0.55f, 0.16f);
            glBegin(GL_LINE_LOOP);
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-16, -48, 4)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(16, -48, 4))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(16, 48, 4)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-16, 48, 4))));
            glEnd();
            glBegin(GL_LINES);
            for (float x : {-18.f, 18.f}) for (float y : {-18.f, 18.f}) {
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(x, y, -3))));
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(x * 0.65f, y * 0.65f, 3))));
            }
            glEnd();
        } else if (ent.className.find("button") != std::string::npos) {
            glColor3f(1.f, 0.78f, 0.22f);
            glBegin(GL_LINE_LOOP);
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-18, -18, 5)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(18, -18, 5))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(18, 18, 5)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-18, 18, 5))));
            glEnd();
        } else if (ent.className.find("laser") != std::string::npos) {
            glColor3f(1.f, 0.25f, 0.18f);
            glBegin(GL_LINES);
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-10, 0, 0)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(10, 0, 0))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, -10, 0)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, 10, 0))));
            glEnd();
        } else if (ent.className == "prop_portal") {
            glColor3f(0.25f, 0.6f, 1.f);
            for (float radius : {12.f, 18.f}) {
                glBegin(GL_LINE_LOOP);
                for (int i = 0; i < 32; ++i) {
                    float a = 6.2831853f * i / 32.f;
                    glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(cosf(a) * radius, 0, sinf(a) * radius * 2.f))));
                }
                glEnd();
            }
        } else if (ent.className == "light" || ent.className == "light_spot") {
            glColor3f(1.f, 0.9f, 0.45f);
            glBegin(GL_LINES);
            for (int i = 0; i < 8; ++i) {
                float a = 6.2831853f * i / 8.f;
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0.f))));
                glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(cosf(a) * 28.f, sinf(a) * 28.f, (i % 2 ? 18.f : -18.f)))));
            }
            glEnd();
        } else if (ent.className.find("cube") != std::string::npos) {
            glColor3f(0.55f, 0.8f, 1.f);
            glBegin(GL_LINES);
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(-12, 0, 0)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(12, 0, 0))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, -12, 0)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, 12, 0))));
            glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, 0, -12)))); glVertex3fv(glm::value_ptr(previewPoint(glm::vec3(0, 0, 12))));
            glEnd();
        }
    }

    glDisable(GL_DEPTH_TEST);
    glPointSize(6.f);
    glColor3f(selected ? 1.0f : 0.95f, selected ? 0.8f : 0.85f, 0.3f);
    glBegin(GL_POINTS);
    glVertex3fv(glm::value_ptr(o));
    glEnd();
    glPointSize(1.f);
}

void App::RenderPlacementGhost(Viewport& vp) {
    if (!placement_.active || !hasPlacementPos_) return;
    glm::vec3 p = placementPos_;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.0f);
    glColor4f(0.25f, 1.0f, 0.9f, 0.9f);

    if (placement_.kind == PlacementKind::Entity) {
        bool modelPreview = false;
        if (vp.type() == Viewport::Type::Perspective3D) {
            PlacedEntity ghost;
            ghost.id = 0;
            ghost.className = placement_.entityClass;
            ghost.origin = p;
            const std::string modelOverride = placement_.entityClass == "trigger_catapult"
                ? "models/props/faith_plate.mdl" : std::string{};
            glEnable(GL_DEPTH_TEST);
            modelPreview = DrawStudioModel(ghost, modelOverride);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_DEPTH_TEST);
        }
        AABB box;
        glm::vec3 half(16.f);
        if (placement_.entityClass == "trigger_catapult") half = glm::vec3(16.f, 48.f, 4.f);
        else if (modelPreview) half = glm::vec3(24.f);
        box.AddPoint(p - half);
        box.AddPoint(p + half);
        auto corners = box.Corners();
        glBegin(GL_LINES);
        for (auto& e : kBoxEdges) {
            glVertex3fv(glm::value_ptr(corners[e[0]]));
            glVertex3fv(glm::value_ptr(corners[e[1]]));
        }
        // Crosshair at origin
        glVertex3f(p.x - 24.f, p.y, p.z); glVertex3f(p.x + 24.f, p.y, p.z);
        glVertex3f(p.x, p.y - 24.f, p.z); glVertex3f(p.x, p.y + 24.f, p.z);
        glVertex3f(p.x, p.y, p.z - 24.f); glVertex3f(p.x, p.y, p.z + 24.f);
        glEnd();
        return;
    }

    glm::vec3 minP, maxP;
    if (placement_.kind == PlacementKind::BrushCube) {
        float hsz = 32.f;
        if (placementView_ == Viewport::Type::TopXY || placementView_ == Viewport::Type::Perspective3D) {
            minP = glm::vec3(p.x - hsz, p.y - hsz, p.z);
            maxP = glm::vec3(p.x + hsz, p.y + hsz, p.z + 64.f);
        } else {
            minP = p - glm::vec3(hsz);
            maxP = p + glm::vec3(hsz);
        }
    } else {
        if (placementView_ == Viewport::Type::FrontYZ) {
            minP = glm::vec3(p.x - 8.f, p.y - 64.f, p.z - 64.f);
            maxP = glm::vec3(p.x + 8.f, p.y + 64.f, p.z + 64.f);
        } else {
            minP = glm::vec3(p.x - 64.f, p.y - 8.f, p.z - 64.f);
            maxP = glm::vec3(p.x + 64.f, p.y + 8.f, p.z + 64.f);
        }
        if (placementView_ == Viewport::Type::Perspective3D || placementView_ == Viewport::Type::TopXY) {
            minP.z = p.z;
            maxP.z = p.z + 128.f;
        }
    }

    AABB box;
    box.AddPoint(minP);
    box.AddPoint(maxP);
    auto corners = box.Corners();
    glBegin(GL_LINES);
    for (auto& e : kBoxEdges) {
        glVertex3fv(glm::value_ptr(corners[e[0]]));
        glVertex3fv(glm::value_ptr(corners[e[1]]));
    }
    glEnd();
}

void App::RenderScene(Viewport& vp) {
    bool is3D = (vp.type() == Viewport::Type::Perspective3D);

    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);

    for (auto& brush : brushes_) {
        if (is3D) DrawBrush3D(brush, vp);
        else DrawBrush2D(brush, vp);
    }

    for (const auto& ent : entities_) {
        DrawEntity(vp, ent);
    }

    glDisable(GL_TEXTURE_2D);
    RenderEntityLinks(vp);
    RenderTrajectoryArcs(vp);
    RenderLaserBeams(vp);
    RenderFunnelBridgePreviews(vp);
    RenderCordonBounds(vp);
    RenderPointfileLeaks(vp);

    // Block tool drag preview (draw in every viewport)
    if (blockTool_.active) {
        glm::vec3 a = blockTool_.dragStart;
        glm::vec3 b = blockTool_.dragEnd;
        glm::vec3 lo = glm::min(a, b);
        glm::vec3 hi = glm::max(a, b);
        if (blockTool_.viewType == Viewport::Type::TopXY) {
            lo.z = blockTool_.minZ.z; hi.z = blockTool_.maxZ.z;
        } else if (blockTool_.viewType == Viewport::Type::FrontYZ) {
            lo.x = blockTool_.minZ.x; hi.x = blockTool_.maxZ.x;
        } else {
            lo.y = blockTool_.minZ.y; hi.y = blockTool_.maxZ.y;
        }
        AABB box;
        box.AddPoint(lo);
        box.AddPoint(hi);
        auto corners = box.Corners();
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_DEPTH_TEST);
        glLineWidth(2.0f);
        glColor3f(0.2f, 1.0f, 0.3f);
        glBegin(GL_LINES);
        for (auto& e : kBoxEdges) {
            glVertex3fv(glm::value_ptr(corners[e[0]]));
            glVertex3fv(glm::value_ptr(corners[e[1]]));
        }
        glEnd();
    }

    RenderPlacementGhost(vp);

    if (activeTool_ == ToolType::Clip) RenderClipLine(vp);
    if (activeTool_ == ToolType::Vertex) RenderVertexPoints(vp);

    if (activeTool_ == ToolType::Selection && !placement_.active) {
        RenderTransformGizmo(vp);
    }
    if (linkDragging_) {
        RenderEntityLinkDrag(vp);
    }

    // Restore matrices for the viewport before returning to the caller
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    glPointSize(1.f);
}

void App::RenderViewportOverlays(Viewport& vpRef) {
    Viewport* vp = &vpRef;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    {
        ImVec2 cs = vp->contentSize();
        if (cs.x < 8.f || cs.y < 8.f) return;
        ImVec2 sp = vp->screenPos();
        dl->PushClipRect(sp, ImVec2(sp.x + cs.x, sp.y + cs.y), true);

        // Entity class labels
        for (const auto& ent : entities_) {
        const bool faithPlateModel = ent.className == "prop_dynamic" &&
            ent.targetname.rfind("faithplate_", 0) == 0;
        if (faithPlateModel) continue;
            glm::vec2 p = vp->ProjectLocal(ent.origin);
            if (p.x < -200.f || p.x > cs.x + 200.f || p.y < -100.f || p.y > cs.y + 100.f) continue;
            ImVec2 tp(sp.x + p.x + 12.f, sp.y + p.y - 16.f);
            if (tp.x < sp.x + 2.f || tp.y < sp.y + 2.f) continue;
            const bool faithPlateTarget = ent.className == "info_target" &&
                ent.targetname.rfind("faithplate_", 0) == 0;
            const char* label = ent.className == "trigger_catapult" ? "Faith Plate" :
                (faithPlateTarget ? "Launch target" : ent.className.c_str());
            ImVec2 ts = ImGui::CalcTextSize(label);
            dl->AddRectFilled(ImVec2(tp.x - 2.f, tp.y - 1.f),
                              ImVec2(tp.x + ts.x + 2.f, tp.y + ts.y + 1.f), IM_COL32(15, 15, 15, 180));
            dl->AddText(tp, selection_.IsSelected(ent.id) ? IM_COL32(255, 180, 90, 255)
                                                          : IM_COL32(120, 220, 235, 255),
                        label);
        }

        // Selected brush size/material label (first selected brush)
        if (selection_.Count() > 0) {
            for (const auto& b : brushes_) {
                if (!selection_.IsSelected(b.id)) continue;
                AABB box = b.ComputeBounds();
                if (box.IsEmpty()) continue;
                glm::vec2 p = vp->ProjectLocal(box.Center());
                if (p.x > -100.f && p.x < cs.x + 100.f && p.y > -100.f && p.y < cs.y + 100.f) {
                    glm::vec3 sz = box.Size();
                    char buf[160];
                    const char* mat = (!b.faceTextures.empty() && !b.faceTextures[0].empty())
                                          ? b.faceTextures[0].c_str() : "";
                    snprintf(buf, sizeof(buf), "%.0f x %.0f x %.0f  [%s]",
                             sz.x, sz.y, sz.z, mat);
                    ImVec2 tp(sp.x + p.x + 12.f, sp.y + p.y + 8.f);
                    ImVec2 ts = ImGui::CalcTextSize(buf);
                    dl->AddRectFilled(ImVec2(tp.x - 2.f, tp.y - 1.f),
                                      ImVec2(tp.x + ts.x + 2.f, tp.y + ts.y + 1.f), IM_COL32(15, 15, 15, 170));
                    dl->AddText(tp, IM_COL32(255, 190, 100, 255), buf);
                }
                break;
            }
        }

        // Active placement hint
        if (placement_.active) {
            std::string hint = "Placing: " + placement_.label;
            if (!placement_.entityClass.empty()) hint += " (" + placement_.entityClass + ")";
            hint += "  |  LMB place, RMB/Esc cancel";
            dl->AddText(ImVec2(sp.x + 8.f, sp.y + 6.f), IM_COL32(90, 240, 230, 255), hint.c_str());
        }
        dl->PopClipRect();
    }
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
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, std::max(1.f, viewport->WorkSize.y - 22.f)));
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin("DockSpace", &dockspaceOpen, dockspace_flags);
    ImGui::PopStyleVar(3);

    ImGuiID dock_id = ImGui::GetID("EasyHammerDockSpaceV2");

    // Build the default docking layout once (2x2 viewports, Tools left, Sidebar right)
    if (ImGui::DockBuilderGetNode(dock_id) == nullptr) {
        ImGuiViewport* mv = ImGui::GetMainViewport();
        ImGui::DockBuilderRemoveNode(dock_id);
        ImGui::DockBuilderAddNode(dock_id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dock_id, mv->WorkSize);

        ImGuiID center = dock_id;
        dockLeft_ = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.19f, nullptr, &center);
        dockRight_ = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.27f, nullptr, &center);

        ImGuiID topDock = ImGui::DockBuilderSplitNode(center, ImGuiDir_Up, 0.5f, nullptr, &center);
        dockTop_ = ImGui::DockBuilderSplitNode(topDock, ImGuiDir_Right, 0.5f, nullptr, &topDock);
        dock3D_ = topDock;
        dockSide_ = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.5f, nullptr, &center);
        dockFront_ = center;

        ImGui::DockBuilderDockWindow("Tools", dockLeft_);
        ImGui::DockBuilderDockWindow("Sidebar", dockRight_);
        ImGui::DockBuilderDockWindow("3D Perspective", dock3D_);
        ImGui::DockBuilderDockWindow("Top X/Y", dockTop_);
        ImGui::DockBuilderDockWindow("Front Y/Z", dockFront_);
        ImGui::DockBuilderDockWindow("Side X/Z", dockSide_);
        ImGui::DockBuilderFinish(dock_id);
    }

    ImGui::DockSpace(dock_id, ImVec2(0.f, 0.f), ImGuiDockNodeFlags_PassthruCentralNode);

    // Sync global view toggles into the viewports
    for (Viewport* vp : { vp3D_.get(), vpTop_.get(), vpFront_.get(), vpSide_.get() }) {
        vp->showGrid = showGrid_;
        vp->showAxes = showAxes_;
        vp->gridSize = (float)std::max(1, gridSnap_);
        if (showWireframe_) vp->setDrawMode(Viewport::DrawMode::Wireframe);
        else if (vp->drawMode() == Viewport::DrawMode::Wireframe) vp->setDrawMode(Viewport::DrawMode::Textured);
    }

    auto drawScene = [this](Viewport& vp) { RenderScene(vp); };
    auto drawOverlay = [this](Viewport& vp) { RenderViewportOverlays(vp); };

    // Pin windows to their Hammer-style slots every frame so Tools stays left
    // and Sidebar stays right (like Hammer).  Only apply when dock IDs are
    // valid (non-zero) to avoid ImGui docking asserts/crashes.
    if (dockLeft_ != 0) {
        ImGui::SetNextWindowDockID(dockLeft_, ImGuiCond_FirstUseEver);
    }
    RenderToolPalette();
    if (dockRight_ != 0) {
        ImGui::SetNextWindowDockID(dockRight_, ImGuiCond_FirstUseEver);
    }
    RenderRightSidebar();

    if (dock3D_ != 0) ImGui::SetNextWindowDockID(dock3D_, ImGuiCond_FirstUseEver);
    vp3D_->RenderUI(drawScene, drawOverlay);

    if (dockTop_ != 0) ImGui::SetNextWindowDockID(dockTop_, ImGuiCond_FirstUseEver);
    vpTop_->RenderUI(drawScene, drawOverlay);

    if (dockFront_ != 0) ImGui::SetNextWindowDockID(dockFront_, ImGuiCond_FirstUseEver);
    vpFront_->RenderUI(drawScene, drawOverlay);

    if (dockSide_ != 0) ImGui::SetNextWindowDockID(dockSide_, ImGuiCond_FirstUseEver);
    vpSide_->RenderUI(drawScene, drawOverlay);

    ImGui::End();
}

void App::OpenCompileDialog() {
    if (!currentMapPath_.empty() && !compiling_) {
        std::string name = currentMapPath_.stem().string();
        for (char& character : name) {
            const unsigned char value = static_cast<unsigned char>(character);
            if (!std::isalnum(value) && character != '_' && character != '-') character = '_';
        }
        if (name.empty()) name = "chapter0";
        snprintf(compileMapName_, sizeof(compileMapName_), "%s", name.c_str());
    }
    compileDialogOpen_ = true;
}

void App::CompleteCompileIfReady() {
    if (!compiling_ || !compileTask_.valid() ||
        compileTask_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;

    try {
        compileResults_ = compileTask_.get();
    } catch (const std::exception& error) {
        compileLog_ += std::string("Compile task failed: ") + error.what() + "\n";
        compiling_ = false;
        return;
    } catch (...) {
        compileLog_ += "Compile task failed with an unknown error.\n";
        compiling_ = false;
        return;
    }
    for (const auto& result : compileResults_) {
        compileLog_ += result.stdoutLog;
        if (!result.stderrLog.empty()) compileLog_ += "\nSTDERR:\n" + result.stderrLog;
        compileLog_ += "\n--- exit code: " + std::to_string(result.exitCode) + " ---\n";
        if (result.leakDetected) {
            compileLog_ += ">>> LEAK DETECTED: VVIS/VRAD skipped. Seal the map with world brushes; use the .lin pointfile to locate the opening. <<<\n";
            if (pointfilePath_[0] == '\0') {
                const auto autoLin = compileWorkDir_ / (activeCompileMapName_ + ".lin");
                if (std::filesystem::exists(autoLin)) {
                    pointfile_ = ReadPointfile(autoLin);
                    snprintf(pointfilePath_, sizeof(pointfilePath_), "%s", autoLin.string().c_str());
                    compileLog_ += "Pointfile auto-loaded: " + autoLin.string() + "\n";
                }
            }
        }
    }

    bool succeeded = runVbsp_ && !compileResults_.empty();
    for (const auto& result : compileResults_)
        succeeded = succeeded && result.success && !result.leakDetected;
    if (succeeded) {
        const auto bsp = compileWorkDir_ / (activeCompileMapName_ + ".bsp");
        const auto maps = activeCompileGameDir_ / "portal2" / "maps";
        std::error_code ec;
        std::filesystem::create_directories(maps, ec);
        if (!ec) std::filesystem::copy_file(bsp, maps / bsp.filename(),
            std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            compileLog_ += "Could not publish BSP to Portal 2 maps: " + ec.message() + "\n";
        } else {
            compileLog_ += "Published " + (maps / bsp.filename()).string() + "\n";
            compileLog_ += mapCompiler_.LaunchGame(activeCompileGameDir_, activeCompileMapName_)
                ? "Game launch requested.\n" : "Game launch failed.\n";
        }
    }
    compiling_ = false;
}

void App::RenderCompileDialog() {
    CompleteCompileIfReady();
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
    ImGui::BeginDisabled(compiling_);
    ImGui::Checkbox("vbsp.exe", &runVbsp_);
    ImGui::SameLine();
    ImGui::Checkbox("vvis.exe", &runVvis_);
    ImGui::SameLine();
    ImGui::Checkbox("vrad.exe", &runVrad_);
    ImGui::EndDisabled();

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
    const bool noCompileToolSelected = !runVbsp_ && !runVvis_ && !runVrad_;
    ImGui::BeginDisabled(compiling_ || noCompileToolSelected);
    const bool compileClicked = ImGui::Button("Compile", ImVec2(100, 0));
    ImGui::EndDisabled();
    if (noCompileToolSelected) {
        ImGui::SameLine();
        ImGui::TextDisabled("Select at least one compile tool.");
    }
    if (compileClicked) {
        compiling_ = true;
        compileResults_.clear();
        compileLog_ = "";

        if (!portal2Dir_.empty()) {
            auto preset = presets[compilePresetIdx_];
            std::string mapName = compileMapName_;
            if (mapName.empty() || !std::all_of(mapName.begin(), mapName.end(), [](unsigned char c) {
                    return std::isalnum(c) || c == '_' || c == '-';
                })) {
                compileLog_ = "Use letters, numbers, underscores or hyphens for the map name.";
                compiling_ = false;
                ImGui::End();
                return;
            }
            std::error_code ec;
            // Current Portal 2 tools restrict filesystem writes to the
            // installation tree. VBSP creates its log beside the VMF.
            auto temp = std::filesystem::absolute(portal2Dir_, ec) / "sdk_content" / "maps";
            if (!ec) std::filesystem::create_directories(temp, ec);
            if (ec) {
                compileLog_ = "Cannot create Portal 2 SDK map folder: " + temp.string() + "\n" + ec.message();
                compiling_ = false;
                ImGui::End();
                return;
            }
            auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            auto work = temp / ("EasyHammer-" + std::to_string(stamp));
            if (!std::filesystem::create_directory(work, ec)) {
                compileLog_ = "Cannot create compile directory inside Portal 2 SDK maps: " + work.string();
                if (ec) compileLog_ += "\n" + ec.message();
                compiling_ = false;
                ImGui::End();
                return;
            }
            auto mapFile = work / (std::filesystem::path(compileMapName_).filename().string() + ".vmf");
            if (!SaveVMF(mapFile)) {
                compileLog_ = "Cannot save the temporary VMF: " + mapFile.string();
                compiling_ = false;
                ImGui::End();
                return;
            }

            for (const auto& entity : entities_) {
                if (entity.className != "info_player_start") continue;
                bool floorBelow = false;
                float nearestTop = std::numeric_limits<float>::max();
                for (const auto& brush : brushes_) {
                    float bottom = -std::numeric_limits<float>::max();
                    float top = std::numeric_limits<float>::max();
                    bool intersects = true;
                    for (const auto& p : brush.planes) {
                        float remaining = p.dist - p.normal.x * entity.origin.x - p.normal.y * entity.origin.y;
                        if (std::abs(p.normal.z) < 0.00001f) {
                            if (remaining < -0.01f) { intersects = false; break; }
                        } else if (p.normal.z > 0) top = std::min(top, remaining / p.normal.z);
                        else bottom = std::max(bottom, remaining / p.normal.z);
                    }
                    if (!intersects || bottom > top || top == std::numeric_limits<float>::max()) continue;
                    if (top <= entity.origin.z + 0.1f) floorBelow = true;
                    else if (bottom > entity.origin.z) nearestTop = std::min(nearestTop, top);
                }
                if (!floorBelow && nearestTop != std::numeric_limits<float>::max()) {
                    compileLog_ += "Warning: player start has no world brush below it. A brush above ends at Z "
                        + std::to_string(nearestTop) + ". Check the player height.\n";
                }
            }

            activeCompileGameDir_ = portal2Dir_;
            compileWorkDir_ = work;
            activeCompileMapName_ = mapName;
            compileResults_.clear();
            try {
                compileTask_ = std::async(std::launch::async,
                    [this, gameDir = activeCompileGameDir_, mapFile, preset,
                     runVbsp = runVbsp_, runVvis = runVvis_, runVrad = runVrad_]() {
                        return mapCompiler_.RunCompile(gameDir, mapFile, preset,
                            runVbsp, runVvis, runVrad);
                    });
                compileLog_ += "Compile started. You can keep editing while the map builds.\n";
            } catch (const std::exception& error) {
                compileLog_ += std::string("Could not start compile: ") + error.what() + "\n";
                compiling_ = false;
            }
        } else {
            compileLog_ = "Set the Portal 2 install folder in Assets before compiling.\n";
            compiling_ = false;
        }
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(compiling_);
    if (ImGui::Button("Launch Game")) {
        if (!portal2Dir_.empty()) {
            mapCompiler_.LaunchGame(portal2Dir_, compileMapName_);
        }
    }
    ImGui::EndDisabled();

    if (compiling_) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.9f, 0.95f, 1.f), "Compiling in background...");
    }

    ImGui::Separator();
    ImGui::Text("Compile Log:");
    ImGui::BeginChild("CompileLog", ImVec2(0, 200), true);
    ImGui::TextWrapped("%s", compileLog_.c_str());
    ImGui::EndChild();

    ImGui::End();
}

void App::RenderRightSidebar() {
    if (!ImGui::Begin("Sidebar")) { ImGui::End(); return; }
    ImGui::TextUnformatted("Properties");
    ImGui::Separator();
    if (selection_.Count() == 0) ImGui::TextDisabled("Select an object to edit it.");
    RenderEntityProperties();
    for (auto& brush : brushes_) {
        if (selection_.GetSelected().count(brush.id) == 0) continue;
        const AABB bounds = brush.ComputeBounds();
        if (bounds.IsEmpty()) continue;
        glm::vec3 size = bounds.Size();
        if (size.x <= 0 || size.y <= 0 || size.z <= 0) continue;
        ImGui::PushID(static_cast<int>(brush.id));
        ImGui::TextUnformatted("Block dimensions");
        static uint32_t editingId = 0;
        static glm::vec3 dimensions;
        if (editingId != brush.id) { editingId = brush.id; dimensions = size; }
        ImGui::DragFloat3("Size XYZ", &dimensions.x, 1.f, 1.f, 65536.f, "%.1f");
        if (ImGui::Button("Apply scale")) {
            const auto before = brush.planes;
            auto after = before;
            const glm::vec3 scale = glm::clamp(dimensions, glm::vec3(1.f), glm::vec3(65536.f)) / size;
            const glm::vec3 center = bounds.Center();
            for (auto& plane : after) {
                glm::vec3 n = plane.normal / scale;
                float len = glm::length(n);
                plane.dist = (plane.dist - glm::dot(plane.normal, center) + glm::dot(n, center)) / len;
                plane.normal = n / len;
            }
            const uint32_t id = brush.id;
            auto apply = [this, id](const std::vector<Plane>& planes) {
                for (auto& b : brushes_) if (b.id == id) { b.planes = planes; break; }
            };
            undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                [apply, after]() { apply(after); }, [apply, before]() { apply(before); }, "Scale Block"));
        }
        ImGui::PopID();
        break;
    }
    if (ImGui::Button("Open connection graph")) connectionGraphOpen_ = true;

    if (entityPropertiesRequested_) {
        ImGui::OpenPopup("Entity properties");
        entityPropertiesRequested_ = false;
    }
    if (ImGui::IsPopupOpen("Entity properties")) {
        ImGui::SetNextWindowSize(ImVec2(360.f, 0.f), ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints(ImVec2(360.f, 0.f),
            ImVec2(360.f, std::max(200.f, ImGui::GetMainViewport()->WorkSize.y - 30.f)));
    }
    if (ImGui::BeginPopup("Entity properties")) {
        RenderEntityProperties();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Assets")) RenderAssetBrowser();
    if (ImGui::CollapsingHeader("Editor settings")) {
        ImGui::Text("Mode: %s", editorMode_ == EditorMode::Beginner ? "Beginner" : "Advanced");
        if (ImGui::Button("Toggle mode"))
            setEditorMode(editorMode_ == EditorMode::Beginner ? EditorMode::Advanced : EditorMode::Beginner);
        ImGui::Text("Brushes: %zu", brushes_.size());
        ImGui::Text("Entities: %zu", entities_.size());
        ImGui::Text("Connections: %zu", entityIO_.links().size());
        ImGui::Text("Undo: %s", undoStack_.UndoName().empty() ? "-" : undoStack_.UndoName().c_str());
        ImGui::Text("Redo: %s", undoStack_.RedoName().empty() ? "-" : undoStack_.RedoName().c_str());
    }
    ImGui::End();
}
void App::RenderEntityProperties() {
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
            const PlacedEntity entityBefore = *selEnt;
            const auto keyValuesBefore = entityKeyValues_[selectedEntityId_];
            const auto entitiesBefore = entities_;
            const auto allKeyValuesBefore = entityKeyValues_;
            const EntityIO linksBefore = entityIO_;
            bool commitEntityEdit = false;
            char name[256] = "";
            snprintf(name, sizeof(name), "%s", selEnt->targetname.c_str());
            if (ImGui::InputText("Target name", name, sizeof(name))) selEnt->targetname = name;
            commitEntityEdit = ImGui::IsItemDeactivatedAfterEdit();
            ImGui::Text("Class: %s", selEnt->className.c_str());
            ImGui::SameLine();
            const char* mode = entitySmartEdit_ ? "SmartEdit" : "Raw KeyValues";
            if (ImGui::Button(mode)) {
                entitySmartEdit_ = !entitySmartEdit_;
            }

            ImGui::SetNextItemWidth(-1.f);
            bool classChanged = false;
            if (ImGui::BeginCombo("##entityclass", selEnt->className.c_str())) {
                static const char* presets[] = {
                    "info_null", "info_player_start", "prop_weighted_cube", "prop_floor_button",
                    "prop_button", "prop_testchamber_door", "prop_door_rotating",
                    "trigger_multiple", "trigger_catapult", "prop_portal", "weapon_portalgun"
                };
                auto choose = [&](const std::string& name) {
                    if (ImGui::Selectable(name.c_str(), name == selEnt->className)) {
                        ChangeEntityClass(selectedEntityId_, name);
                        classChanged = true;
                    }
                };
                for (const char* name : presets) choose(name);
                if (fgdLoaded_) {
                    ImGui::Separator();
                    for (const auto& entry : fgdDoc_.entities) choose(entry.classType);
                }
                ImGui::EndCombo();
            }
            commitEntityEdit = commitEntityEdit || classChanged;
            // Changing into trigger_catapult adds its visual prop, which may
            // reallocate the entity vector. Rebind before drawing the rest of
            // the properties panel.
            selEnt = nullptr;
            for (auto& entity : entities_) if (entity.id == selectedEntityId_) {
                selEnt = &entity;
                break;
            }
            if (!selEnt) return;
            if (selEnt->className == "prop_weighted_cube" || selEnt->className == "prop_monster_box") {
                static const char* cubeTypes[] = {
                    "Weighted Storage Cube", "Weighted Companion Cube",
                    "Discouragement Redirection Cube", "Frankenturret"
                };
                static const int cubeTypeIds[] = {0, 1, 2, 5};
                auto& cubeKvs = entityKeyValues_[selectedEntityId_];
                int currentType = selEnt->className == "prop_monster_box" ? 5 : 0;
                for (const auto& kv : cubeKvs) if (kv.first == "cube_type") {
                    currentType = std::atoi(kv.second.c_str());
                    break;
                }
                int currentIndex = 0;
                for (int i = 0; i < IM_ARRAYSIZE(cubeTypeIds); ++i)
                    if (cubeTypeIds[i] == currentType) currentIndex = i;
                if (ImGui::Combo("Cube type", &currentIndex, cubeTypes, IM_ARRAYSIZE(cubeTypes))) {
                    if (currentIndex == 3 && selEnt->className != "prop_monster_box") {
                        ChangeEntityClass(selectedEntityId_, "prop_monster_box");
                    } else if (currentIndex != 3 && selEnt->className != "prop_weighted_cube") {
                        ChangeEntityClass(selectedEntityId_, "prop_weighted_cube");
                    }
                    selEnt = nullptr;
                    for (auto& entity : entities_) if (entity.id == selectedEntityId_) { selEnt = &entity; break; }
                    if (!selEnt) return;
                    auto& updatedCubeKvs = entityKeyValues_[selectedEntityId_];
                    const std::string typeValue = std::to_string(cubeTypeIds[currentIndex]);
                    bool foundType = false, foundSkinMode = false;
                    for (auto& kv : updatedCubeKvs) {
                        if (kv.first == "cube_type") { kv.second = typeValue; foundType = true; }
                        if (kv.first == "use_new_skin_method") { kv.second = "1"; foundSkinMode = true; }
                    }
                    if (!foundType) updatedCubeKvs.emplace_back("cube_type", typeValue);
                    if (!foundSkinMode && currentIndex != 3) updatedCubeKvs.emplace_back("use_new_skin_method", "1");
                    commitEntityEdit = true;
                }
            }
            RenderConnections(selEnt->id);
            if (selEnt->className == "trigger_catapult") {
                const uint32_t targetId = FaithPlateTargetId(entities_, entityKeyValues_, selEnt->id);
                for (auto& target : entities_) if (target.id == targetId && target.className == "info_target") {
                    glm::vec3 offset = target.origin - selEnt->origin;
                    ImGui::TextUnformatted("Launch target");
                    ImGui::SetNextItemWidth(-1.f);
                    if (ImGui::DragFloat3("Offset XYZ##faithplate_target", &offset.x, 8.f, -4096.f, 4096.f, "%.0f")) {
                        target.origin = selEnt->origin + offset;
                        char origin[96];
                        std::snprintf(origin, sizeof(origin), "%.2f %.2f %.2f",
                            target.origin.x, target.origin.y, target.origin.z);
                        auto& targetKvs = entityKeyValues_[target.id];
                        bool foundOrigin = false;
                        for (auto& kv : targetKvs) if (kv.first == "origin") {
                            kv.second = origin;
                            foundOrigin = true;
                            break;
                        }
                        if (!foundOrigin) targetKvs.emplace_back("origin", origin);
                    }
                    commitEntityEdit = ImGui::IsItemDeactivatedAfterEdit() || commitEntityEdit;
                    ImGui::TextDisabled("Move the destination relative to the plate. The 3D marker and VMF target follow.");
                    break;
                }
            }
            auto& kvs = entityKeyValues_[selectedEntityId_];

            if (entitySmartEdit_ && fgdLoaded_ && FindEntity(fgdDoc_, selEnt->className)) {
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
                        commitEntityEdit = ImGui::IsItemDeactivatedAfterEdit() || commitEntityEdit;
                        if (!f.description.empty() && ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", f.description.c_str());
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
                    commitEntityEdit = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear")) { kvs.clear(); commitEntityEdit = true; }

                for (size_t i = 0; i < kvs.size(); ) {
                    auto& kv = kvs[i];
                    ImGui::PushID((int)i);
                    char kb[256] = "", vb[512] = "";
                    strncpy(kb, kv.first.c_str(), sizeof(kb) - 1);
                    strncpy(vb, kv.second.c_str(), sizeof(vb) - 1);
                    ImGui::InputText("##k", kb, IM_ARRAYSIZE(kb));
                    commitEntityEdit = ImGui::IsItemDeactivatedAfterEdit() || commitEntityEdit;
                    ImGui::SameLine();
                    ImGui::InputText("##v", vb, IM_ARRAYSIZE(vb));
                    commitEntityEdit = ImGui::IsItemDeactivatedAfterEdit() || commitEntityEdit;
                    kv.first = kb;
                    kv.second = vb;
                    ImGui::SameLine();
                    if (ImGui::Button("X")) {
                        kvs.erase(kvs.begin() + i);
                        commitEntityEdit = true;
                        ImGui::PopID();
                        continue;
                    }
                    ImGui::PopID();
                    ++i;
                }
            }

            if (commitEntityEdit) {
                const PlacedEntity entityAfter = *selEnt;
                const auto keyValuesAfter = kvs;
                const bool changed = entityBefore.className != entityAfter.className ||
                    entityBefore.targetname != entityAfter.targetname ||
                    keyValuesBefore != keyValuesAfter || classChanged ||
                    entitiesBefore.size() != entities_.size() ||
                    allKeyValuesBefore != entityKeyValues_;
                if (changed) {
                    const auto entitiesAfter = entities_;
                    const auto allKeyValuesAfter = entityKeyValues_;
                    const EntityIO linksAfter = entityIO_;
                    auto apply = [this](const std::vector<PlacedEntity>& entities,
                                        const std::map<uint32_t, std::vector<std::pair<std::string, std::string>>>& values,
                                        const EntityIO& links) {
                        entities_ = entities;
                        entityKeyValues_ = values;
                        entityIO_ = links;
                        bool selectionExists = false;
                        for (const auto& current : entities_) if (current.id == selectedEntityId_) {
                            selectedEntityClass_ = current.className;
                            selectionExists = true;
                            break;
                        }
                        if (!selectionExists) {
                            selectedEntityId_ = 0;
                            selectedEntityClass_.clear();
                        }
                    };
                    undoStack_.Push(std::make_unique<LambdaCommand<
                        std::function<void()>, std::function<void()>>>(
                        [apply, entitiesAfter, allKeyValuesAfter, linksAfter]() {
                            apply(entitiesAfter, allKeyValuesAfter, linksAfter);
                        },
                        [apply, entitiesBefore, allKeyValuesBefore, linksBefore]() {
                            apply(entitiesBefore, allKeyValuesBefore, linksBefore);
                        },
                        "Edit Entity Properties"));
                }
            }
        }
    }

}

void App::RenderConnections(uint32_t sourceId) {
    auto findEntity = [this](uint32_t id) -> PlacedEntity* {
        for (auto& e : entities_) if (e.id == id) return &e;
        return nullptr;
    };
    PlacedEntity* source = findEntity(sourceId);
    if (!source) return;

    ImGui::Separator();
    ImGui::TextUnformatted("Connections");
    if (ImGui::Button("Open visual graph")) connectionGraphOpen_ = true;
    ImGui::TextWrapped("Choose an event, a destination, and an action.");
    for (size_t i = 0; i < entityIO_.links().size(); ++i) {
        const auto link = entityIO_.links()[i];
        if (link.srcEntityId != sourceId) continue;
        const auto* dest = findEntity(link.dstEntityId);
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextWrapped("%s → %s: %s", link.srcOutput.c_str(),
            dest ? dest->targetname.c_str() : link.externalTarget.c_str(), link.dstInput.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) {
            EntityIO before = entityIO_;
            EntityIO after = before;
            after.RemoveLink(i);
            undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                [this, after]() { entityIO_ = after; },
                [this, before]() { entityIO_ = before; }, "Remove Connection"));
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }

    static uint32_t editingSource = 0, targetId = 0;
    static std::string editingClass;
    static char output[128] = "", input[128] = "", parameter[128] = "";
    static float delay = 0.f;
    if (editingSource != sourceId || editingClass != source->className) {
        editingSource = sourceId;
        editingClass = source->className;
        targetId = 0;
        parameter[0] = 0;
        delay = 0.f;
        const char* initial = source->className.find("button") != std::string::npos ? "OnPressed" :
            source->className == "trigger_multiple" ? "OnStartTouch" : "OnTrigger";
        snprintf(output, sizeof(output), "%s", initial);
        snprintf(input, sizeof(input), "%s", "Open");
    }
    auto chooseEvent = [](const char* label, char* buffer, size_t capacity,
                          const std::vector<std::string>& choices) {
        ImGui::SetNextItemWidth(-1.f);
        if (ImGui::BeginCombo(label, buffer[0] ? buffer : "Choose")) {
            for (const auto& choice : choices) {
                if (ImGui::Selectable(choice.c_str(), choice == buffer))
                    snprintf(buffer, capacity, "%s", choice.c_str());
            }
            ImGui::EndCombo();
        }
    };
    std::vector<std::string> outputs = {"OnPressed", "OnUnPressed", "OnStartTouch", "OnEndTouch", "OnTrigger"};
    if (const auto* fgd = FindEntity(fgdDoc_, source->className); fgd && !fgd->outputs.empty()) {
        outputs.clear();
        for (const auto& io : fgd->outputs) outputs.push_back(io.name);
    }
    ImGui::TextUnformatted("When");
    chooseEvent("##output", output, sizeof(output), outputs);
    ImGui::TextUnformatted("Send to");
    const auto* currentTarget = findEntity(targetId);
    ImGui::SetNextItemWidth(-1.f);
    if (ImGui::BeginCombo("##target", currentTarget ? currentTarget->targetname.c_str() : "Choose entity")) {
        for (const auto& e : entities_) {
            if (e.id == sourceId) continue;
            std::string label = e.targetname.empty() ? e.className + " #" + std::to_string(e.id) : e.targetname;
            if (ImGui::Selectable(label.c_str(), targetId == e.id)) {
                targetId = e.id;
                snprintf(input, sizeof(input), "%s",
                    e.className.find("door") != std::string::npos ? "Open" : "Trigger");
            }
        }
        ImGui::EndCombo();
    }
    std::vector<std::string> inputs = {"Open", "Close", "Trigger", "Enable", "Disable", "Toggle"};
    if (const auto* target = findEntity(targetId)) {
        if (const auto* fgd = FindEntity(fgdDoc_, target->className); fgd && !fgd->inputs.empty()) {
            inputs.clear();
            for (const auto& io : fgd->inputs) inputs.push_back(io.name);
        }
    }
    ImGui::TextUnformatted("Action");
    chooseEvent("##input", input, sizeof(input), inputs);
    if (ImGui::TreeNode("Advanced connection settings")) {
        ImGui::InputText("Event name", output, sizeof(output));
        ImGui::InputText("Action name", input, sizeof(input));
        ImGui::InputText("Parameter", parameter, sizeof(parameter));
        ImGui::DragFloat("Delay", &delay, 0.1f, 0.f, 60.f);
        ImGui::TreePop();
    }
    ImGui::BeginDisabled(!findEntity(targetId) || !output[0] || !input[0]);
    if (ImGui::Button("Add connection")) {
        auto* target = findEntity(targetId);
        if (target->targetname.empty()) target->targetname = target->className + "_" + std::to_string(target->id);
        IOLink link;
        link.srcEntityId = sourceId;
        link.srcOutput = output;
        link.dstEntityId = targetId;
        link.dstInput = input;
        link.parameter = parameter;
        link.delay = delay;
        EntityIO before = entityIO_;
        EntityIO after = before;
        after.AddLink(link);
        undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
            [this, after]() { entityIO_ = after; },
            [this, before]() { entityIO_ = before; }, "Add Connection"));
    }
    ImGui::EndDisabled();
}

void App::RenderConnectionGraph() {
    if (!connectionGraphOpen_) return;
    ImGui::SetNextWindowSize(ImVec2(850, 550), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Entity connection graph", &connectionGraphOpen_)) { ImGui::End(); return; }
    ImGui::TextWrapped("Drag an output pin to an input pin to connect entities. Drag node headers to arrange them. Middle-drag pans.");
    static std::unordered_map<uint32_t, ImVec2> positions;
    static std::unordered_map<uint32_t, std::vector<std::string>> customInputs, customOutputs;
    static uint32_t inspected = 0;
    static char pinName[128] = "";
    static ImVec2 pan(20, 20);
    static uint32_t draggingNode = 0, wireSource = 0;
    static std::string wireOutput;
    static ImVec2 dragOffset;
    if (ImGui::Button("Reset layout")) { positions.clear(); pan = ImVec2(20, 20); }
    ImGui::SameLine();
    ImGui::TextDisabled("Select entities in the map to edit their properties.");
    if (inspected) {
        ImGui::PushID("pinInspector");
        ImGui::Text("Node #%u", inspected);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160);
        ImGui::InputText("##pinname", pinName, sizeof(pinName));
        ImGui::SameLine();
        if (ImGui::Button("Add input") && pinName[0]) {
            customInputs[inspected].push_back(pinName); pinName[0] = 0;
        }
        ImGui::SameLine();
        if (ImGui::Button("Add output") && pinName[0]) {
            customOutputs[inspected].push_back(pinName); pinName[0] = 0;
        }
        ImGui::PopID();
    }
    ImGui::BeginChild("GraphCanvas", ImVec2(0, 0), true,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImVec2 start = ImGui::GetCursorScreenPos();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("canvas", avail, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    bool hovered = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) {
        pan.x += io.MouseDelta.x; pan.y += io.MouseDelta.y;
    }
    auto* draw = ImGui::GetWindowDrawList();
    auto plus = [](ImVec2 a, ImVec2 b) { return ImVec2(a.x+b.x, a.y+b.y); };
    auto wire = [&](ImVec2 a, ImVec2 b, ImU32 color) {
        float bend = std::max(45.f, std::abs(b.x-a.x)*0.45f);
        draw->AddBezierCubic(a, ImVec2(a.x+bend,a.y), ImVec2(b.x-bend,b.y), b, color, 2.5f);
    };
    struct Pin { uint32_t id; std::string name; ImVec2 pos; bool output; };
    std::vector<Pin> pins;
    struct Node { ImVec2 p, end; std::string title; };
    std::vector<Node> nodes;
    const ImU32 outColor = IM_COL32(255, 170, 65, 255), inColor = IM_COL32(90, 190, 255, 255);
    size_t index = 0;
    for (const auto& e : entities_) {
        if (!positions.count(e.id)) {
            positions[e.id] = ImVec2(float(index)*300, 0);
        }
        ++index;
        std::vector<std::string> outs, ins;
        if (const auto* f = FindEntity(fgdDoc_, e.className)) {
            for (const auto& p : f->outputs) outs.push_back(p.name);
            for (const auto& p : f->inputs) ins.push_back(p.name);
        }
        if (outs.empty()) outs.push_back(e.className.find("button") != std::string::npos ? "OnPressed" : "OnTrigger");
        if (ins.empty()) ins.push_back(e.className.find("door") != std::string::npos ? "Open" : "Trigger");
        for (const auto& name : customInputs[e.id])
            if (std::find(ins.begin(), ins.end(), name) == ins.end()) ins.push_back(name);
        for (const auto& name : customOutputs[e.id])
            if (std::find(outs.begin(), outs.end(), name) == outs.end()) outs.push_back(name);
        // Include custom names already used by saved connections.
        for (const auto& link : entityIO_.links()) {
            auto add = [](std::vector<std::string>& list, const std::string& value) {
                if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
            };
            if (link.srcEntityId == e.id) add(outs, link.srcOutput);
            if (link.dstEntityId == e.id) add(ins, link.dstInput);
        }
        ImVec2 p = plus(plus(start, pan), positions[e.id]);
        size_t rows = std::max(outs.size(), ins.size());
        ImVec2 end(p.x+240, p.y+40+float(rows)*22);
        nodes.push_back({p, end, e.className + " #" + std::to_string(e.id)});
        for (size_t j=0; j<ins.size(); ++j) pins.push_back({e.id, ins[j], ImVec2(p.x,p.y+36+float(j)*22), false});
        for (size_t j=0; j<outs.size(); ++j) pins.push_back({e.id, outs[j], ImVec2(end.x,p.y+36+float(j)*22), true});
    }
    if (hovered && ImGui::IsMouseClicked(0)) {
        for (const auto& pin : pins) {
            if (pin.output && std::hypot(io.MousePos.x-pin.pos.x, io.MousePos.y-pin.pos.y)<10) {
                wireSource = pin.id; wireOutput = pin.name; break;
            }
        }
        if (!wireSource) {
            size_t n = 0;
            for (const auto& e : entities_) {
                const auto& node = nodes[n++];
                if (io.MousePos.x >= node.p.x && io.MousePos.x <= node.end.x &&
                    io.MousePos.y >= node.p.y && io.MousePos.y <= node.p.y+24) {
                    draggingNode = e.id;
                    inspected = e.id;
                    dragOffset = ImVec2(io.MousePos.x-node.p.x, io.MousePos.y-node.p.y);
                    break;
                }
            }
        }
    }
    if (draggingNode && ImGui::IsMouseDown(0))
        positions[draggingNode] = ImVec2(io.MousePos.x-start.x-pan.x-dragOffset.x, io.MousePos.y-start.y-pan.y-dragOffset.y);
    auto findPin = [&](uint32_t id, const std::string& name, bool output) -> const Pin* {
        for (const auto& pin : pins) if (pin.id == id && pin.name == name && pin.output == output) return &pin;
        return nullptr;
    };
    draw->PushClipRect(start, plus(start, avail), true);
    for (const auto& link : entityIO_.links()) {
        auto* a = findPin(link.srcEntityId, link.srcOutput, true);
        auto* b = findPin(link.dstEntityId, link.dstInput, false);
        if (a && b) wire(a->pos, b->pos, outColor);
    }
    for (const auto& node : nodes) {
        draw->AddRectFilled(node.p, node.end, IM_COL32(38,42,49,255), 6);
        draw->AddRectFilled(node.p, ImVec2(node.end.x,node.p.y+24), IM_COL32(57,78,100,255), 5);
        draw->AddText(ImVec2(node.p.x+8,node.p.y+4), IM_COL32_WHITE, node.title.c_str());
    }
    const Pin* drop = nullptr;
    for (const auto& pin : pins) {
        ImU32 color = pin.output ? outColor : inColor;
        draw->AddCircleFilled(pin.pos, 5, color);
        ImVec2 label = pin.pos;
        label.x += pin.output ? -ImGui::CalcTextSize(pin.name.c_str()).x-9 : 9;
        label.y -= 8;
        draw->AddText(label, color, pin.name.c_str());
        if (!pin.output && pin.id != wireSource && std::hypot(io.MousePos.x-pin.pos.x, io.MousePos.y-pin.pos.y)<12) drop = &pin;
    }
    if (wireSource) {
        if (auto* a = findPin(wireSource, wireOutput, true)) wire(a->pos, io.MousePos, outColor);
        if (ImGui::IsMouseReleased(0) && drop && hovered) {
            for (auto& entity : entities_) {
                if (entity.id == drop->id && entity.targetname.empty())
                    entity.targetname = entity.className + "_" + std::to_string(entity.id);
            }
            IOLink link;
            link.srcEntityId = wireSource; link.srcOutput = wireOutput;
            link.dstEntityId = drop->id; link.dstInput = drop->name;
            EntityIO before = entityIO_, after = before;
            after.AddLink(link);
            undoStack_.Push(std::make_unique<LambdaCommand<std::function<void()>, std::function<void()>>>(
                [this, after]() { entityIO_ = after; }, [this, before]() { entityIO_ = before; }, "Connect Nodes"));
        }
    }
    if (!ImGui::IsMouseDown(0)) { draggingNode = 0; wireSource = 0; wireOutput.clear(); }
    draw->PopClipRect();
    ImGui::EndChild();
    ImGui::End();
}

void App::RenderStatusBar() {
    ImGuiViewport* main = ImGui::GetMainViewport();
    ImGui::SetNextWindowViewport(main->ID);
    ImGui::SetNextWindowPos(ImVec2(main->Pos.x, main->Pos.y + main->Size.y - 22.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(main->Size.x, 22.f), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.f, 2.f));
    ImGui::Begin("StatusBar", nullptr, flags);
    const char* modeName = (editorMode_ == EditorMode::Beginner) ? "BEGINNER" : "ADVANCED";
    const char* toolName = "";
    if (placement_.active) {
        toolName = placement_.label.c_str();
    } else {
        switch (activeTool_) {
            case ToolType::Selection: toolName = "Selection"; break;
            case ToolType::Block: toolName = "Block Tool"; break;
            case ToolType::Clip: toolName = "Clipping Tool"; break;
            case ToolType::Vertex: toolName = "Vertex Tool"; break;
            case ToolType::Entity: toolName = "Entity Tool"; break;
            default: toolName = "Selection"; break;
        }
    }
    const char* vpName = "";
    if (Viewport* hv = HoveredViewport()) {
        switch (hv->type()) {
            case Viewport::Type::Perspective3D: vpName = "3D"; break;
            case Viewport::Type::TopXY: vpName = "Top X/Y"; break;
            case Viewport::Type::FrontYZ: vpName = "Front Y/Z"; break;
            case Viewport::Type::SideXZ: vpName = "Side X/Z"; break;
        }
    }
    if (placement_.active) {
        ImGui::TextColored(ImVec4(0.4f, 0.95f, 0.95f, 1.f),
                           "Mode: %s   |   Placing: %s%s%s   |   Snap: %d   |   Brushes: %zu   |   Entities: %zu   |   FPS: %.1f",
                           modeName, toolName,
                           placement_.entityClass.empty() ? "" : " -> ",
                           placement_.entityClass.empty() ? "" : placement_.entityClass.c_str(),
                           gridSnap_, brushes_.size(), entities_.size(), ImGui::GetIO().Framerate);
    } else {
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.f),
                           "Mode: %s   |   Tool: %s   |   Snap: %d   |   View: %s   |   Brushes: %zu   |   Entities: %zu   |   Selected: %zu   |   FPS: %.1f",
                           modeName, toolName, gridSnap_, vpName[0] ? vpName : "-",
                           brushes_.size(), entities_.size(), selection_.Count(), ImGui::GetIO().Framerate);
    }
    if (!mapStatus_.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("|  %s", mapStatus_.c_str());
    }
    if (compiling_) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.9f, 0.95f, 1.f), "|  Compiling map in background...");
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void App::ShowOpenDialog() {
#ifdef _WIN32
    OPENFILENAME ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = EditorDialogOwner(window_);
    ofn.lpstrFilter = "VMF Files (*.vmf)\0*.vmf\0FGD Files (*.fgd)\0*.fgd\0All Files (*.*)\0*.*\0";
    char selected[4096] = {};
    ofn.lpstrFile = selected;
    ofn.nMaxFile = sizeof(selected);
    ofn.lpstrDefExt = "vmf";
    ofn.lpstrTitle = "Open";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        std::string ext = selected;
        size_t dot = ext.rfind('.');
        if (dot != std::string::npos) {
            std::string extension = ext.substr(dot);
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (extension == ".vmf") RequestOpenMap(selected);
            else if (extension == ".fgd") {
                fgdDoc_ = ParseFGD(selected);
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
    ofn.hwndOwner = EditorDialogOwner(window_);
    ofn.lpstrFilter = "VMF Files (*.vmf)\0*.vmf\0All Files (*.*)\0*.*\0";
    char selected[4096] = {};
    const std::string initialPath = currentMapPath_.empty() ? std::string(filePath_) : currentMapPath_.string();
    snprintf(selected, sizeof(selected), "%s", initialPath.c_str());
    ofn.lpstrFile = selected;
    ofn.nMaxFile = sizeof(selected);
    ofn.lpstrDefExt = "vmf";
    ofn.lpstrTitle = "Save VMF";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetSaveFileNameA(&ofn)) {
        if (SaveVMF(selected)) {
            SetCurrentMapPath(selected);
            mapStatus_ = "Saved " + currentMapPath_.filename().string();
        } else {
            mapStatus_ = "Save failed: " + std::string(selected);
        }
    }
#else
    if (!currentMapPath_.empty()) snprintf(filePath_, sizeof(filePath_), "%s", currentMapPath_.string().c_str());
    saveFileDialog_ = true;
    ImGui::OpenPopup("Save VMF");
#endif
}

void App::RequestNewMap() {
    pendingOpenPath_.clear();
    if (brushes_.empty() && entities_.empty()) {
        NewMap();
        return;
    }
    pendingMapAction_ = PendingMapAction::New;
    replaceMapPrompt_ = true;
}

void App::RequestOpenMap(const std::filesystem::path& path) {
    if (brushes_.empty() && entities_.empty()) {
        if (!LoadVMF(path)) mapStatus_ = "Could not open " + path.string();
        return;
    }
    pendingMapAction_ = PendingMapAction::Open;
    pendingOpenPath_ = path;
    replaceMapPrompt_ = true;
}

void App::ConfirmPendingMapAction() {
    const PendingMapAction action = pendingMapAction_;
    const std::filesystem::path path = pendingOpenPath_;
    pendingMapAction_ = PendingMapAction::None;
    pendingOpenPath_.clear();
    replaceMapPrompt_ = false;
    ImGui::CloseCurrentPopup();
    if (action == PendingMapAction::New) NewMap();
    else if (action == PendingMapAction::Open && !LoadVMF(path))
        mapStatus_ = "Could not open " + path.string();
}

void App::NewMap() {
    brushes_.clear();
    entities_.clear();
    entityIO_.Clear();
    selection_.Clear();
    entityKeyValues_.clear();
    selectedEntityId_ = 0;
    selectedBrushId_ = 0;
    nextBrushId_ = 1;
    undoStack_.Clear();
    CancelPlacement();
    gizmo_ = GizmoState{};
    snprintf(compileMapName_, sizeof(compileMapName_), "%s", "chapter0");
    SetCurrentMapPath({});
    mapStatus_ = "New map";
    CreateStarterRoom();
}

void App::SetCurrentMapPath(const std::filesystem::path& path) {
    currentMapPath_ = path.empty() ? std::filesystem::path{} : path.lexically_normal();
    if (currentMapPath_.empty()) {
        snprintf(filePath_, sizeof(filePath_), "%s", "untitled.vmf");
        if (window_) SDL_SetWindowTitle(window_, "Untitled - EasyHammer");
        return;
    }
    const std::string value = currentMapPath_.string();
    snprintf(filePath_, sizeof(filePath_), "%s", value.c_str());
    const std::string title = currentMapPath_.filename().string() + " - EasyHammer";
    if (window_) SDL_SetWindowTitle(window_, title.c_str());
}

void App::SaveCurrentMap() {
    if (currentMapPath_.empty()) {
        saveFileDialog_ = true;
        return;
    }
    if (SaveVMF(currentMapPath_)) {
        mapStatus_ = "Saved " + currentMapPath_.filename().string();
    } else {
        mapStatus_ = "Save failed: " + currentMapPath_.string();
    }
}

void App::CreateBoxBrush(const glm::vec3& minPIn, const glm::vec3& maxPIn, const std::string& material) {
    glm::vec3 minP = glm::min(minPIn, maxPIn);
    glm::vec3 maxP = glm::max(minPIn, maxPIn);
    if (glm::any(glm::lessThanEqual(maxP - minP, glm::vec3(0.01f)))) return;

    auto brush = std::make_shared<Brush>(nextBrushId_++);
    brush->planes.push_back(Plane(glm::vec3(-1.f, 0.f, 0.f), -minP.x));
    brush->planes.push_back(Plane(glm::vec3(1.f, 0.f, 0.f),  maxP.x));
    brush->planes.push_back(Plane(glm::vec3(0.f, -1.f, 0.f), -minP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 1.f, 0.f),  maxP.y));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, -1.f), -minP.z));
    brush->planes.push_back(Plane(glm::vec3(0.f, 0.f, 1.f),  maxP.z));
    std::string mat = material.empty() ? DefaultMaterial() : material;
    for (int i = 0; i < 6; ++i) brush->faceTextures.push_back(mat);

    uint32_t brushId = brush->id;
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>,
        std::function<void()>>>(
        [this, brush]() {
            brushes_.push_back(*brush);
            selection_.Clear();
            selection_.Select(brush->id);
        },
        [this, brushId]() {
            for (auto it = brushes_.begin(); it != brushes_.end(); ++it) {
                if (it->id == brushId) { brushes_.erase(it); break; }
            }
            selection_.Deselect(brushId);
        },
        "Create Brush"));
}

void App::CreateStarterRoom() {
    // A compact, sealed Portal 2-sized chamber keeps the first launch useful
    // and gives the user a safe map to learn the four-view workflow on.
    const std::string material = "concrete/concrete_bts_modular_wall001a";
    undoStack_.BeginGroup("Create Starter Chamber");
    CreateBoxBrush(glm::vec3(-256.f, -256.f, -16.f), glm::vec3(256.f, 256.f, 0.f), material);
    CreateBoxBrush(glm::vec3(-256.f, -256.f, 256.f), glm::vec3(256.f, 256.f, 272.f), material);
    CreateBoxBrush(glm::vec3(-256.f, -256.f, 0.f), glm::vec3(-240.f, 256.f, 256.f), material);
    CreateBoxBrush(glm::vec3(240.f, -256.f, 0.f), glm::vec3(256.f, 256.f, 256.f), material);
    CreateBoxBrush(glm::vec3(-240.f, -256.f, 0.f), glm::vec3(240.f, -240.f, 256.f), material);
    CreateBoxBrush(glm::vec3(-240.f, 240.f, 0.f), glm::vec3(240.f, 256.f, 256.f), material);
    const uint32_t playerStartId = AddEntity(glm::vec3(0.f, 0.f, 64.f), "info_player_start");
    const uint32_t lightId = AddEntity(glm::vec3(0.f, 0.f, 220.f), "light");
    AddEntity(glm::vec3(-144.f, 0.f, 8.f), "prop_floor_button");
    AddEntity(glm::vec3(0.f, 144.f, 20.f), "prop_physics");
    AddEntity(glm::vec3(0.f, -144.f, 64.f), "prop_testchamber_door");
    AddEntity(glm::vec3(144.f, 0.f, 8.f), "trigger_catapult");
    AddEntity(glm::vec3(-144.f, 144.f, 64.f), "env_portal_laser");
    AddEntity(glm::vec3(144.f, 144.f, 64.f), "prop_tractor_beam");
    AddEntity(glm::vec3(-144.f, -144.f, 64.f), "prop_wall_projector");
    // Keep the starter faith plate's automatically generated target inside
    // this small sealed chamber so the default map remains leak-free.
    for (auto& entity : entities_) {
        if (entity.className != "info_target" ||
            entity.targetname.rfind("faithplate_", 0) != 0) continue;
        entity.origin.z = 192.f;
        if (auto kvs = entityKeyValues_.find(entity.id); kvs != entityKeyValues_.end()) {
            for (auto& kv : kvs->second) {
                if (kv.first == "origin") kv.second =
                    std::to_string((int)entity.origin.x) + " " +
                    std::to_string((int)entity.origin.y) + " " +
                    std::to_string((int)entity.origin.z);
            }
        }
    }
    std::vector<PlacedEntity> starterEntities;
    std::map<uint32_t, std::vector<std::pair<std::string, std::string>>> starterKeyValues;
    std::vector<uint32_t> starterIds;
    for (const auto& entity : entities_) {
        starterEntities.push_back(entity);
        starterIds.push_back(entity.id);
        if (auto it = entityKeyValues_.find(entity.id); it != entityKeyValues_.end())
            starterKeyValues.emplace(entity.id, it->second);
    }
    auto firstApply = std::make_shared<bool>(true);
    undoStack_.Push(std::make_unique<LambdaCommand<
        std::function<void()>, std::function<void()>>>(
        [this, starterEntities, starterKeyValues, firstApply]() {
            // AddEntity above applies the initial state. Later executions restore
            // these exact entities and defaults after an Undo.
            if (*firstApply) {
                *firstApply = false;
                return;
            }
            for (const auto& entity : starterEntities) {
                const bool present = std::any_of(entities_.begin(), entities_.end(),
                    [&entity](const PlacedEntity& existing) { return existing.id == entity.id; });
                if (!present) entities_.push_back(entity);
                if (auto it = starterKeyValues.find(entity.id); it != starterKeyValues.end())
                    entityKeyValues_[entity.id] = it->second;
            }
            if (!starterEntities.empty()) {
                selectedEntityId_ = starterEntities.back().id;
                selection_.Clear();
                selection_.Select(selectedEntityId_);
            }
        },
        [this, starterIds]() {
            for (uint32_t id : starterIds) RemoveEntity(id);
        },
        "Add Starter Entities"));
    undoStack_.EndGroup();
    FrameMap();
    fprintf(stderr, "Created starter chamber with all curated testing entities.\n");
}

void App::FrameSelection() {
    if (!vp3D_ || selection_.Count() == 0) return;
    glm::vec3 center(0.f);
    float radius = 64.f;
    bool found = false;
    const uint32_t id = *selection_.GetSelected().begin();
    for (const auto& brush : brushes_) if (brush.id == id) {
        AABB bounds = brush.ComputeBounds();
        if (!bounds.IsEmpty()) { center = bounds.Center(); radius = glm::length(bounds.max - bounds.min) * 0.5f; found = true; }
        break;
    }
    if (!found) for (const auto& ent : entities_) if (ent.id == id) { center = ent.origin; found = true; break; }
    if (!found) return;
    glm::vec3 forward = vp3D_->target - vp3D_->eye;
    if (glm::length(forward) < 0.001f) forward = glm::vec3(1.f, 1.f, -0.5f);
    forward = glm::normalize(forward);
    float distance = std::clamp(radius * 2.8f, 256.f, 4096.f);
    vp3D_->target = center;
    vp3D_->eye = center - forward * distance;
    vp3D_->yaw = glm::degrees(std::atan2(forward.y, forward.x));
    vp3D_->pitch = glm::degrees(std::asin(forward.z));
}

void App::FrameMap() {
    if (!vp3D_) return;
    AABB bounds;
    for (const auto& brush : brushes_) {
        const AABB brushBounds = brush.ComputeBounds();
        if (!brushBounds.IsEmpty()) {
            bounds.AddPoint(brushBounds.min);
            bounds.AddPoint(brushBounds.max);
        }
    }
    for (const auto& entity : entities_) {
        for (const auto& corner : EntityPreviewCorners(entity, EntityAngles(entity, entityKeyValues_), EntityLocalBounds(entity)))
            bounds.AddPoint(corner);
        for (const auto& solid : entity.solids) {
            const AABB solidBounds = solid.ComputeBounds();
            if (!solidBounds.IsEmpty()) {
                bounds.AddPoint(solidBounds.min);
                bounds.AddPoint(solidBounds.max);
            }
        }
    }
    if (bounds.IsEmpty()) return;

    const glm::vec3 center = bounds.Center();
    const glm::vec3 size = glm::max(bounds.Size(), glm::vec3(64.f));
    glm::vec3 forward = vp3D_->target - vp3D_->eye;
    if (glm::length(forward) < 0.001f) forward = glm::vec3(1.f, 1.f, -0.5f);
    forward = glm::normalize(forward);
    const float distance = std::clamp(glm::length(size) * 0.9f, 256.f, 12000.f);
    vp3D_->target = center;
    vp3D_->eye = center - forward * distance;
    vp3D_->yaw = glm::degrees(std::atan2(forward.y, forward.x));
    vp3D_->pitch = glm::degrees(std::asin(forward.z));

    auto frameOrtho = [](Viewport* vp, float centerX, float centerY,
                         float spanX, float spanY) {
        if (!vp) return;
        const ImVec2 content = vp->contentSize();
        const float aspect = content.y > 1.f ? content.x / content.y : 1.f;
        vp->pan = glm::vec2(centerX, centerY);
        vp->orthoSize = std::clamp(std::max(spanY, spanX / std::max(aspect, 0.1f)) * 1.2f,
                                   128.f, 8192.f);
    };
    frameOrtho(vpTop_.get(), center.x, center.y, size.x, size.y);
    frameOrtho(vpFront_.get(), center.y, center.z, size.y, size.z);
    frameOrtho(vpSide_.get(), center.x, center.z, size.x, size.z);
}

void App::CommitBlockBrush() {
    if (!blockTool_.active) return;

    glm::vec3 lo = glm::min(blockTool_.dragStart, blockTool_.dragEnd);
    glm::vec3 hi = glm::max(blockTool_.dragStart, blockTool_.dragEnd);
    if (blockTool_.viewType == Viewport::Type::TopXY) {
        lo.z = blockTool_.minZ.z;
        hi.z = blockTool_.maxZ.z;
    } else if (blockTool_.viewType == Viewport::Type::FrontYZ) {
        lo.x = blockTool_.minZ.x;
        hi.x = blockTool_.maxZ.x;
    } else {
        lo.y = blockTool_.minZ.y;
        hi.y = blockTool_.maxZ.y;
    }
    blockTool_.active = false;
    if (glm::any(glm::lessThanEqual(hi - lo, glm::vec3(0.01f)))) return;

    CreateBoxBrush(lo, hi, DefaultMaterial());
    fprintf(stderr, "Created brush: (%.0f %.0f %.0f)-(%.0f %.0f %.0f) mat=%s\n",
            lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, DefaultMaterial().c_str());
}

static bool ParsePlaneTriple(const std::string& s, glm::vec3& p1, glm::vec3& p2, glm::vec3& p3) {
    float v[9];
    int count = 0;
    const char* c = s.c_str();
    while (*c && count < 9) {
        if (*c == '(') {
            ++c;
            for (int k = 0; k < 3 && count < 9; ++k) {
                while (*c == ' ' || *c == '\t') ++c;
                char* end = nullptr;
                float val = std::strtof(c, &end);
                if (end == c) break;
                v[count++] = val;
                c = end;
            }
            while (*c && *c != ')') ++c;
            if (*c == ')') ++c;
        } else {
            ++c;
        }
    }
    if (count < 9) return false;
    p1 = glm::vec3(v[0], v[1], v[2]);
    p2 = glm::vec3(v[3], v[4], v[5]);
    p3 = glm::vec3(v[6], v[7], v[8]);
    return true;
}

void App::LoadBaseMap() {
    brushes_.clear();
    entities_.clear();
    entityIO_.Clear();
    selection_.Clear();
    entityKeyValues_.clear();
    selectedEntityId_ = 0;
    undoStack_.Clear();
    CancelPlacement();
    nextBrushId_ = 1;

    const std::string mat = DefaultMaterial();
    // A simple enclosed starter room: 512 x 512 footprint, 128 units high.
    // Floor
    CreateBoxBrush(glm::vec3(-256.f, -256.f, 0.f), glm::vec3(256.f, 256.f, 16.f), mat);
    // Ceiling
    CreateBoxBrush(glm::vec3(-256.f, -256.f, 112.f), glm::vec3(256.f, 256.f, 128.f), mat);
    // West wall (-X)
    CreateBoxBrush(glm::vec3(-256.f, -256.f, 16.f), glm::vec3(-240.f, 256.f, 112.f), mat);
    // East wall (+X)
    CreateBoxBrush(glm::vec3(240.f, -256.f, 16.f), glm::vec3(256.f, 256.f, 112.f), mat);
    // South wall (-Y)
    CreateBoxBrush(glm::vec3(-240.f, -256.f, 16.f), glm::vec3(240.f, -240.f, 112.f), mat);
    // North wall (+Y)
    CreateBoxBrush(glm::vec3(-240.f, 240.f, 16.f), glm::vec3(240.f, 256.f, 112.f), mat);

    // Player start at the centre of the room
    AddEntity(glm::vec3(0.f, 0.f, 8.f), "info_player_start");

    fprintf(stderr, "Loaded default base map\n");
}

void App::SaveSettings() {
    if (settingsPath_.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(settingsPath_, ec);
    std::ofstream out(settingsPath_ / "settings.ini");
    if (out) {
        out << "first_run=0\n";
        out << "version=1\n";
    }
}

void App::LoadSettings() {
    if (settingsPath_.empty()) return;
    std::filesystem::path settingsFile = settingsPath_ / "settings.ini";
    std::error_code ec;
    if (!std::filesystem::exists(settingsFile, ec)) {
        firstLaunch_ = true;
        return;
    }
    firstLaunch_ = false;
    std::ifstream in(settingsFile);
    if (!in) {
        firstLaunch_ = true;
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("first_run=", 0) == 0) {
            std::string val = line.substr(10);
            firstLaunch_ = (val != "0");
        }
    }
}

bool App::LoadVMF(const std::filesystem::path& path) {
    KVDocument doc;
    if (!::LoadVMF(path, doc)) return false;

    brushes_.clear();
    entities_.clear();
    entityIO_.Clear();
    selection_.Clear();
    entityKeyValues_.clear();
    selectedEntityId_ = 0;
    undoStack_.Clear();
    CancelPlacement();
    uint32_t maxId = 0;

    const KVElement* world = nullptr;
    for (const auto& elem : doc.root) {
        if (elem.key == "world") { world = &elem; break; }
    }
    if (!world) {
        nextBrushId_ = 1;
        SetCurrentMapPath(path);
        mapStatus_ = "Opened " + currentMapPath_.filename().string();
        FrameMap();
        return true;
    }

    uint32_t nextId = 1;
    for (const auto& solid : FindChildren(*world, "solid")) {
        Brush brush(nextId);
        std::vector<Plane> planes;
        std::vector<std::string> mats;
        for (const auto& side : FindChildren(*solid, "side")) {
            std::string planeStr = side->value;
            if (const KVElement* pe = FindChild(*side, "plane")) {
                if (!pe->value.empty()) planeStr = pe->value;
            }
            glm::vec3 a, b, c;
            if (!ParsePlaneTriple(planeStr, a, b, c)) continue;
            glm::vec3 n = glm::cross(c - a, b - a);
            if (glm::length(n) < 1e-8f) continue;
            n = glm::normalize(n);
            float d = glm::dot(n, a);
            planes.push_back(Plane(n, d));
            std::string mat = "tools/toolstrigger";
            if (const KVElement* me = FindChild(*side, "material")) {
                if (!me->value.empty()) mat = me->value;
            }
            mats.push_back(mat);
        }
        if (planes.size() < 4) continue;
        brush.planes = planes;
        brush.faceTextures = mats;
        if (brush.ComputeBounds().IsEmpty()) {
            // Try flipping all planes (VMF winding conventions vary)
            for (auto& pl : brush.planes) {
                pl.normal = -pl.normal;
                pl.dist = -pl.dist;
            }
            if (brush.ComputeBounds().IsEmpty()) continue;
        }
        brushes_.push_back(std::move(brush));
        nextId++;
    }

    std::vector<const KVElement*> entityElements = FindChildren(*world, "entity");
    for (const auto& root : doc.root) if (root.key == "entity") entityElements.push_back(&root);
    std::vector<IOLink> pendingLinks;
    auto readSolid = [this](const KVElement& solid, uint32_t id) {
        Brush brush(id);
        for (const auto* side : FindChildren(solid, "side")) {
            std::string planeStr = side->value;
            if (const KVElement* pe = FindChild(*side, "plane"); pe && !pe->value.empty()) planeStr = pe->value;
            glm::vec3 a, b, c;
            if (!ParsePlaneTriple(planeStr, a, b, c)) continue;
            glm::vec3 n = glm::cross(c - a, b - a);
            if (glm::length(n) < 1e-8f) continue;
            n = glm::normalize(n);
            brush.planes.emplace_back(n, glm::dot(n, a));
            std::string material = "tools/toolstrigger";
            if (const KVElement* me = FindChild(*side, "material"); me && !me->value.empty()) material = me->value;
            brush.faceTextures.push_back(std::move(material));
        }
        if (brush.planes.size() >= 4 && brush.ComputeBounds().IsEmpty()) {
            for (auto& plane : brush.planes) { plane.normal = -plane.normal; plane.dist = -plane.dist; }
        }
        return brush;
    };
    for (const auto& entElem : entityElements) {
        PlacedEntity ent;
        ent.id = nextId++;
        std::string originStr;
        bool hasOrigin = false;
        auto& kvs = entityKeyValues_[ent.id];
        for (const auto& kv : entElem->children) {
            if (kv.key == "solid") {
                Brush solid = readSolid(kv, nextId++);
                if (!solid.ComputeBounds().IsEmpty()) ent.solids.push_back(std::move(solid));
                continue;
            }
            if (kv.key == "connections") {
                for (const auto& output : kv.children) {
                    IOLink link;
                    link.srcEntityId = ent.id;
                    link.srcOutput = output.key;
                    if (DecodeConnection(output.value, link)) pendingLinks.push_back(std::move(link));
                }
                continue;
            }
            kvs.emplace_back(kv.key, kv.value);
            if (kv.key == "classname") ent.className = kv.value;
            else if (kv.key == "targetname") ent.targetname = kv.value;
            else if (kv.key == "origin") { originStr = kv.value; hasOrigin = true; }
            else if (kv.key == "id") {
                uint32_t givenId = (uint32_t)std::strtoul(kv.value.c_str(), nullptr, 10);
                if (givenId > 0) { /* keep our sequential id to avoid collisions */ }
            }
        }
        if (ent.className.empty()) continue;
        if (hasOrigin) {
            std::sscanf(originStr.c_str(), "%f %f %f", &ent.origin.x, &ent.origin.y, &ent.origin.z);
        }
        // Keep stored id in sync with the entity's actual id
        for (auto& kv : kvs) {
            if (kv.first == "id") { kv.second = std::to_string(ent.id); break; }
        }
        entities_.push_back(std::move(ent));
    }

    for (auto& link : pendingLinks) {
        for (const auto& ent : entities_) {
            if (ent.targetname == link.externalTarget) { link.dstEntityId = ent.id; break; }
        }
        entityIO_.AddLink(link);
    }
    nextBrushId_ = nextId;
    maxId = nextId;
    (void)maxId;
    std::vector<uint32_t> catapultIds;
    for (const auto& entity : entities_)
        if (entity.className == "trigger_catapult") catapultIds.push_back(entity.id);
    size_t repairedFaithPlates = 0;
    for (uint32_t id : catapultIds)
        if (EnsureFaithPlateAssembly(id)) ++repairedFaithPlates;
    fprintf(stderr, "Loaded VMF: %zu brushes, %zu entities from %s\n",
            brushes_.size(), entities_.size(), path.string().c_str());
    SetCurrentMapPath(path);
    mapStatus_ = "Opened " + currentMapPath_.filename().string();
    if (repairedFaithPlates > 0)
        mapStatus_ += " (repaired " + std::to_string(repairedFaithPlates) +
            " Faith Plate(s); press Ctrl+S to keep the repairs)";
    FrameMap();
    return true;
}

bool App::SaveVMF(const std::filesystem::path& path) {
    KVDocument doc;
    auto addSolidSides = [this](KVElement& owner, const Brush& brush, uint32_t& sideId) {
        KVElement solid("solid", "");
        solid.children.emplace_back("id", std::to_string(brush.id));
        for (size_t i = 0; i < brush.planes.size(); ++i) {
            auto face = brush.FaceVertices(i);
            if (face.size() < 3) continue;
            const auto& a = face[0]; const auto& b = face[2]; const auto& c = face[1];
            char plane[256];
            snprintf(plane, sizeof(plane), "(%.4f %.4f %.4f) (%.4f %.4f %.4f) (%.4f %.4f %.4f)",
                a.x,a.y,a.z,b.x,b.y,b.z,c.x,c.y,c.z);
            KVElement side("side", "");
            side.children.emplace_back("id", std::to_string(sideId++));
            side.children.emplace_back("plane", plane);
            side.children.emplace_back("material", i < brush.faceTextures.size() && !brush.faceTextures[i].empty()
                ? brush.faceTextures[i] : DefaultMaterial());
            glm::vec3 n = glm::abs(brush.planes[i].normal);
            side.children.emplace_back("uaxis", n.x > n.y && n.x > n.z ? "[0 1 0 0] 0.25" : "[1 0 0 0] 0.25");
            side.children.emplace_back("vaxis", n.z >= n.x && n.z >= n.y ? "[0 1 0 0] 0.25" : "[0 0 1 0] 0.25");
            side.children.emplace_back("rotation", "0");
            side.children.emplace_back("lightmapscale", "16");
            side.children.emplace_back("smoothing", "0");
            solid.children.push_back(std::move(side));
        }
        owner.children.push_back(std::move(solid));
    };

    KVElement worldElem("world", "");
    worldElem.children.emplace_back("id", std::to_string(nextBrushId_));
    worldElem.children.emplace_back("classname", "worldspawn");
    worldElem.children.emplace_back("mapversion", "100");
    worldElem.children.emplace_back("worldlight", "0");
    worldElem.children.emplace_back("skybox", "sky_dust/01");
    worldElem.children.emplace_back("clipnode", "0");

    uint32_t sideId = nextBrushId_ + 1;
    for (const auto& brush : brushes_) {
        addSolidSides(worldElem, brush, sideId);
    }
    doc.root.push_back(std::move(worldElem));

    for (const auto& ent : entities_) {
        KVElement elem("entity", "");
        elem.children.emplace_back("id", std::to_string(ent.id));
        elem.children.emplace_back("classname", ent.className);
        if (!ent.targetname.empty()) elem.children.emplace_back("targetname", ent.targetname);
        char origin[128];
        snprintf(origin, sizeof(origin), "%.2f %.2f %.2f", ent.origin.x, ent.origin.y, ent.origin.z);
        elem.children.emplace_back("origin", origin);
        if (auto it = entityKeyValues_.find(ent.id); it != entityKeyValues_.end()) {
            for (const auto& kv : it->second) {
                if (kv.first.empty() || kv.first == "id" || kv.first == "classname" ||
                    kv.first == "targetname" || kv.first == "origin" || kv.first == "connections") continue;
                elem.children.emplace_back(kv.first, kv.second);
            }
        }
        for (const auto& solid : ent.solids) addSolidSides(elem, solid, sideId);
        KVElement connections("connections", "");
        for (const auto& link : entityIO_.links()) {
            if (link.srcEntityId != ent.id || !link.enabled) continue;
            std::string target = link.externalTarget;
            for (const auto& dest : entities_) if (dest.id == link.dstEntityId) target = dest.targetname;
            if (!target.empty()) connections.children.emplace_back(link.srcOutput, EncodeConnection(link, target));
        }
        if (!connections.children.empty()) elem.children.push_back(std::move(connections));
        doc.root.push_back(std::move(elem));
    }
    return ::SaveVMF(path, doc);
}

void App::Run() {
    while (running_) {
        ProcessInput();
        ProcessMCPRequests();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        RenderTopBar();
        RenderSettingsWindow();
        RenderViewports();
        UpdateInteractions();
        RenderStatusBar();
        RenderCompileDialog();
        RenderConnectionGraph();
        RenderTextureApplier();

        if (replaceMapPrompt_ && !ImGui::IsPopupOpen("Replace Current Map"))
            ImGui::OpenPopup("Replace Current Map");
        ImGui::SetNextWindowSize(ImVec2(430.f, 0.f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Replace Current Map", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            if (pendingMapAction_ == PendingMapAction::Open)
                ImGui::TextWrapped("The current map has content. Save it with Ctrl+S first, or discard it to open:\n%s",
                                   pendingOpenPath_.string().c_str());
            else
                ImGui::TextWrapped("The current map has content. Save it with Ctrl+S first, or discard it and start a new map.");
            if (ImGui::Button("Save map", ImVec2(90.f, 0.f))) {
                pendingMapAction_ = PendingMapAction::None;
                pendingOpenPath_.clear();
                replaceMapPrompt_ = false;
                ImGui::CloseCurrentPopup();
                SaveCurrentMap();
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard and continue", ImVec2(170.f, 0.f))) {
                ConfirmPendingMapAction();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(100.f, 0.f))) {
                pendingMapAction_ = PendingMapAction::None;
                pendingOpenPath_.clear();
                replaceMapPrompt_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        } else if (!replaceMapPrompt_) {
            pendingMapAction_ = PendingMapAction::None;
            pendingOpenPath_.clear();
        }

#ifdef _WIN32
        if (openFileDialog_) { openFileDialog_ = false; ShowOpenDialog(); }
        if (saveFileDialog_) { saveFileDialog_ = false; ShowSaveDialog(); }
#else
        // File dialogs.  OpenPopup is only called when the popup is not already
        // open - calling it every frame would steal keyboard focus from the
        // path InputText and make typing impossible.
        if (openFileDialog_) {
            if (!ImGui::IsPopupOpen("Open File")) ImGui::OpenPopup("Open File");
        }
        ImGui::SetNextWindowSize(ImVec2(460.f, 0.f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Open File", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("VMF / FGD file path:");
            ImGui::SetNextItemWidth(430.f);
            ImGui::InputText("##openpath", filePath_, IM_ARRAYSIZE(filePath_));
            bool enter = ImGui::IsWindowAppearing() == false && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
            if (ImGui::Button("Open", ImVec2(100, 0)) || enter) {
                std::string p = filePath_;
                size_t dot = p.rfind('.');
                if (dot != std::string::npos) {
                    std::string ext = p.substr(dot);
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                if (ext == ".vmf") {
                    RequestOpenMap(p);
                }
                    else if (ext == ".fgd") {
                        fgdDoc_ = ParseFGD(p);
                        fgdLoaded_ = !fgdDoc_.entities.empty();
                    }
                }
                openFileDialog_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(100, 0))) { openFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        } else {
            openFileDialog_ = false;
        }
        if (saveFileDialog_) {
            if (!ImGui::IsPopupOpen("Save VMF")) ImGui::OpenPopup("Save VMF");
        }
        ImGui::SetNextWindowSize(ImVec2(460.f, 0.f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Save VMF", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("VMF file path:");
            ImGui::SetNextItemWidth(430.f);
            ImGui::InputText("##savepath", filePath_, IM_ARRAYSIZE(filePath_));
            bool enter = ImGui::IsWindowAppearing() == false && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
            if (ImGui::Button("Save", ImVec2(100, 0)) || enter) {
                std::filesystem::path targetPath(filePath_);
                if (targetPath.extension().empty()) targetPath += ".vmf";
                if (SaveVMF(targetPath)) {
                    SetCurrentMapPath(targetPath);
                    mapStatus_ = "Saved " + currentMapPath_.filename().string();
                } else {
                    mapStatus_ = "Save failed: " + targetPath.string();
                }
                saveFileDialog_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(100, 0))) { saveFileDialog_ = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        } else {
            saveFileDialog_ = false;
        }

#endif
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
