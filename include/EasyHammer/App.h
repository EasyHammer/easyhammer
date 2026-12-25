#pragma once

#include "EasyHammer/Viewport.h"
#include "EasyHammer/Brush.h"
#include "EasyHammer/UndoStack.h"
#include "EasyHammer/Selection.h"
#include "EasyHammer/VMF.h"
#include "EasyHammer/SteamDetection.h"
#include "EasyHammer/VPKMount.h"
#include "EasyHammer/FGDParse.h"
#include "EasyHammer/EntityIO.h"
#include "EasyHammer/Compile.h"
#include "EasyHammer/Pointfile.h"

#include <SDL2/SDL.h>
#include "EasyHammer/GLLoader.h"
#include <imgui.h>

#include <memory>
#include <vector>
#include <map>
#include <string>
#include <filesystem>
#include <glm/glm.hpp>

// Active editing tool
enum class ToolType { Selection, Block, Clip, Vertex };

// In-progress block creation state (2D drag in an orthographic viewport)
struct BlockToolState {
    bool active = false;
    Viewport::Type viewType = Viewport::Type::TopXY;
    glm::vec3 dragStart = glm::vec3(0.f);
    glm::vec3 dragEnd = glm::vec3(0.f);
    glm::vec3 minZ = glm::vec3(0.f, 0.f, -64.f);
    glm::vec3 maxZ = glm::vec3(0.f, 0.f, 64.f);
};

// Clip tool state (drag line in 2D view defines a clip plane)
// The line, extended into 3D, becomes a plane that splits the selected brush.
struct ClipToolState {
    bool active = false;
    Viewport::Type viewType = Viewport::Type::TopXY;
    glm::vec3 dragStart = glm::vec3(0.f);  // 3D point at drag start
    glm::vec3 dragEnd = glm::vec3(0.f);    // 3D point at drag end
    bool keepFront = true;                 // keep front side of clip plane
};

// Top-level EasyHammer application.
// Owns the SDL window, OpenGL context, ImGui context, world brushes,
// undo/redo stack, selection, and the four viewports.
class App {
public:
    App();
    ~App();

    bool Init();
    void Run();
    void Shutdown();

    EditorMode editorMode() const { return editorMode_; }
    void setEditorMode(EditorMode m);

    // VMF read/write (lossless, kvpp-compatible KeyValues)
    bool LoadVMF(const std::filesystem::path& path);
    bool SaveVMF(const std::filesystem::path& path);

    // World brushes
    std::vector<Brush>& brushes() { return brushes_; }
    const std::vector<Brush>& brushes() const { return brushes_; }

    // Undo / Redo
    UndoStack& undoStack() { return undoStack_; }

    // Selection
    Selection& selection() { return selection_; }

    // Active tool
    ToolType activeTool() const { return activeTool_; }
    void setActiveTool(ToolType t);

    // Block tool state
    BlockToolState& blockTool() { return blockTool_; }

private:
    void ProcessInput();
    void RenderDockLayout();
    void RenderTopBar();
    void RenderToolPalette();
    void RenderRightSidebar();
    void RenderStatusBar();
    void RenderViewports();

    // World geometry rendering
    void RenderBrushInViewport(Brush& brush, Viewport& vp);

    // File dialogs
    void ShowOpenDialog();
    void ShowSaveDialog();

    // Block tool: create a brush from the current drag rectangle
    void CommitBlockBrush();

    // Portal 2 asset loading
    void AutoDetectPortal2();
    void LoadFGD();
    void LoadTextures();
    void RenderAssetBrowser();

    // Milestone 4: entity I/O, helpers, compile
    void RenderEntityLinks(Viewport& vp);
    void RenderTrajectoryArcs(Viewport& vp);
    void RenderLaserBeams(Viewport& vp);
    void RenderFunnelBridgePreviews(Viewport& vp);
    void RenderPointfileLeaks(Viewport& vp);
    void RenderCordonBounds(Viewport& vp);
    void RenderCompileDialog();
    void PlaceEntityAt(const glm::vec3& origin, const std::string& className);
    void HandleCompileKey(const SDL_Keysym& key);

    // Transform gizmo (translate) -- Milestone 2
    enum class GizmoAxis { None, X, Y, Z };
    bool UpdateGizmoInteraction();
    void RenderTransformGizmo(Viewport& vp);
    glm::vec2 ProjectToScreen(const glm::vec3& world, const Viewport& vp) const;
    bool ScreenPointToAxisDistance(const glm::vec2& p0, const glm::vec2& p1,
                                   const glm::vec2& mouse, float threshold,
                                   float& outT) const;
    static glm::vec3 GizmoAxisDir(GizmoAxis axis);

    // Clip tool (Milestone 2)
    glm::vec3 UnprojectToViewportPlane(const glm::vec2& screen, const Viewport& vp);
    Plane MakeClipPlane(const glm::vec3& p1, const glm::vec3& p2,
                        Viewport::Type viewType, bool keepFront);
    Brush ClipBrushByPlane(const Brush& brush, const Plane& clip, bool keepFront);

    // Entity link drag-to-connect (Beginner mode)
    bool UpdateEntityLinkInteraction();
    void RenderEntityLinkDrag(Viewport& vp);
    uint32_t FindEntityUnderMouse(const glm::vec2& mouse, float threshold);

    // Clip tool (Milestone 2)
    bool UpdateClipToolInteraction();
    void RenderClipLine(Viewport& vp);
    void ApplyClip();

    // Vertex manipulation (Advanced, Milestone 2)
    bool UpdateVertexToolInteraction();
    void RenderVertexPoints(Viewport& vp);
    int FindVertexUnderMouse(const glm::vec2& mouse, float threshold);
    void ApplyVertexMove();

    SDL_Window* window_ = nullptr;
    SDL_GLContext glContext_ = nullptr;

    bool running_ = true;
    EditorMode editorMode_ = EditorMode::Beginner;

    std::vector<Brush> brushes_;
    UndoStack undoStack_{256};
    Selection selection_;

    // Selected brush id (for gizmo / transform)
    uint32_t selectedBrushId_ = 0;

    // Transform gizmo state (translate)
    struct GizmoState {
        GizmoAxis active = GizmoAxis::None;
        bool dragging = false;
        uint32_t targetId = 0;
        bool isBrush = false;
        glm::vec3 origin = glm::vec3(0.f);       // object origin at drag start
        glm::vec2 dragStartScreen = glm::vec2(0.f);
        glm::vec3 offset = glm::vec3(0.f);        // accumulated translation
    };
    GizmoState gizmo_;

    // Four viewports: TL=3D, TR=Top, BL=Front, BR=Side
    std::unique_ptr<Viewport> vp3D_;
    std::unique_ptr<Viewport> vpTop_;
    std::unique_ptr<Viewport> vpFront_;
    std::unique_ptr<Viewport> vpSide_;

    ToolType activeTool_ = ToolType::Selection;
    BlockToolState blockTool_;
    ClipToolState clipTool_;

    // Vertex manipulation state (Advanced mode)
    struct VertexToolState {
        bool active = false;
        uint32_t brushId = 0;
        int vertexIdx = -1;           // 0-7 corner index
        bool dragging = false;
        glm::vec3 dragStart = glm::vec3(0.f);
        glm::vec3 dragOffset = glm::vec3(0.f);
    };
    VertexToolState vertexTool_;

    // --- Portal 2 assets (Milestone 3) ---
    std::filesystem::path portal2Dir_;         // auto-detected or manually set
    VPKMount vpkMount_;                        // mounted pak01_dir.vpk
    FGDDocument fgdDoc_;                       // parsed portal2.fgd
    bool fgdLoaded_ = false;
    bool texturesLoaded_ = false;
    char manualSteamPath_[512] = "";           // manual Steam path input
    std::vector<VPKTexture> textureList_;      // textures from VPK
    std::string selectedTexture_;              // currently selected texture
    std::string selectedEntityClass_;          // currently selected entity class
    uint32_t selectedEntityId_ = 0;            // currently selected placed entity (for properties)
    bool entitySmartEdit_ = true;              // SmartEdit (Beginner) vs Raw KeyValues (Advanced)

    // Per-entity raw keyvalue storage (key -> value)
    std::map<uint32_t, std::vector<std::pair<std::string, std::string>>> entityKeyValues_;

    // --- Placed entities (Milestone 4) ---
    struct PlacedEntity {
        uint32_t id = 0;
        std::string className;
        glm::vec3 origin = glm::vec3(0.f);
        std::string targetname;
    };
    std::vector<PlacedEntity> entities_;
    EntityIO entityIO_;

    // Entity link drag-to-connect state (Beginner mode)
    uint32_t linkSourceId_ = 0;
    bool linkDragging_ = false;
    glm::vec2 linkStartScreen_ = glm::vec2(0.f);

    uint32_t nextBrushId_ = 1;

    // --- Compile / Run Map (Milestone 4) ---
    MapCompiler mapCompiler_;
    bool compileDialogOpen_ = false;
    bool compiling_ = false;
    std::vector<CompileResult> compileResults_;
    std::string compileLog_;
    char compileMapName_[64] = "chapter0";
    int compilePresetIdx_ = 1;  // 0=Fast, 1=Full, 2=HDR
    bool runVbsp_ = true, runVvis_ = true, runVrad_ = true;
    char pointfilePath_[512] = "";   // .lin pointfile path (leak visualizer)
    Pointfile pointfile_;            // parsed leak paths

    // Cordon bounds
    glm::vec3 cordonMin = glm::vec3(-512.f);
    glm::vec3 cordonMax = glm::vec3(512.f);
    bool cordonEnabled_ = false;

    // UI state
    bool showWireframe_ = false;
    bool showGrid_ = true;
    bool showAxes_ = true;
    bool openFileDialog_ = false;
    bool saveFileDialog_ = false;
    char filePath_[512] = "";
};
