#pragma once

#include "EasyHammer/Viewport.h"
#include "EasyHammer/Brush.h"
#include "EasyHammer/UndoStack.h"
#include "EasyHammer/Selection.h"
#include "EasyHammer/VMF.h"
#include "EasyHammer/SteamDetection.h"
#include "EasyHammer/VPKMount.h"
#include "EasyHammer/VTFLoader.h"
#include "EasyHammer/FGDParse.h"
#include "EasyHammer/EntityIO.h"
#include "EasyHammer/Compile.h"
#include "EasyHammer/Pointfile.h"
#include "EasyHammer/MCPServer.h"

#include <SDL2/SDL.h>
#include "EasyHammer/GLLoader.h"
#include <imgui.h>

#include <memory>
#include <array>
#include <vector>
#include <map>
#include <unordered_map>
#include <string>
#include <filesystem>
#include <future>
#include <mutex>
#include <deque>
#include <atomic>
#include <glm/glm.hpp>

// Active editing tool
enum class ToolType { Selection, Block, Clip, Vertex, Entity };

// Placement modes for the Beginner palette / entity tool
enum class PlacementKind { None, BrushWall, BrushCube, Entity };

struct PlacementState {
    bool active = false;
    PlacementKind kind = PlacementKind::None;
    std::string label;         // UI label e.g. "Button"
    std::string entityClass;   // resolved Portal 2 classname
    int cubeType = 0;          // prop_weighted_cube cube_type keyvalue
};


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
    // Placed map entity
    struct PlacedEntity {
        uint32_t id = 0;
        std::string className;
        glm::vec3 origin = glm::vec3(0.f);
        std::string targetname;
        // Brush entities such as trigger_catapult must export a solid VMF volume.
        std::vector<Brush> solids;
    };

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

    // Default / base map: loads a starter room on first launch, and can be
    // re-opened anytime via Help > Open Base Map.
    void LoadBaseMap();
    void SaveSettings();
    void LoadSettings();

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
    void UpdateInteractions();
    void RenderDockLayout();
    void RenderTopBar();
    void RenderSettingsWindow();
    void RenderToolPalette();
    void RenderRightSidebar();
    void RenderEntityProperties();
    void RenderConnections(uint32_t sourceId);
    void RenderConnectionGraph();
    void RenderStatusBar();
    void RenderViewports();

    // World geometry rendering
    void RenderBrushInViewport(Brush& brush, Viewport& vp);
    void RenderScene(Viewport& vp);
    void RenderViewportOverlays(Viewport& vp);
    void DrawBrush2D(Brush& brush, Viewport& vp);
    void DrawBrush3D(Brush& brush, Viewport& vp);
    void DrawEntity(Viewport& vp, const PlacedEntity& ent);
    bool DrawStudioModel(const PlacedEntity& ent, const std::string& modelOverride = {});
    std::string ResolveEntityModel(const PlacedEntity& ent) const;
    void RenderPlacementGhost(Viewport& vp);

    // File dialogs
    void ShowOpenDialog();
    void ShowSaveDialog();
    void RequestNewMap();
    void RequestOpenMap(const std::filesystem::path& path);
    void ConfirmPendingMapAction();
    void NewMap();
    void SaveCurrentMap();
    void SetCurrentMapPath(const std::filesystem::path& path);

    // Block tool: create a brush from the current drag rectangle
    void CommitBlockBrush();
    bool UpdateBlockToolInteraction();
    void CreateBoxBrush(const glm::vec3& minP, const glm::vec3& maxP, const std::string& material);
    void CreateStarterRoom();
    void FrameSelection();
    void FrameMap();

    // Portal 2 asset loading
    void AutoDetectPortal2();
    bool SetPortal2Path(const std::filesystem::path& path);
    void LoadFGD();
    void LoadTextures();
    void RenderAssetBrowser();
    void RenderTextureApplier();
    unsigned int GetTextureGL(const std::string& name);
    void ClearTextureCache();
    void ApplyTextureToSelection(int faceSel);
    std::string DefaultMaterial() const;
    std::string ResolveEntityClass(const std::vector<std::string>& candidates) const;

    // Viewport helpers
    Viewport* HoveredViewport();
    Viewport* ViewportOfType(Viewport::Type t);
    glm::vec3 MouseToWorldOnPlane(const glm::vec2& local, const Viewport& vp) const;
    glm::vec3 MouseToWorldForPlacement(const glm::vec2& local, const Viewport& vp) const;
    float HighestBrushSurfaceZ(float x, float y, float fallbackZ) const;
    glm::vec3 SnapToGrid(const glm::vec3& p) const;
    glm::vec3 PlacementPosition() const;
    uint32_t PickEntity(Viewport& vp, const glm::vec2& local, float threshold) const;
    uint32_t PickBrush(Viewport& vp, const glm::vec2& local) const;

    // Placement / selection interaction
    void BeginPlacement(PlacementKind kind, const std::string& label, const std::string& entityClass = "");
    void CancelPlacement();
    void UpdatePlacementInteraction();
    bool UpdateSelectionInteraction();
    bool UpdateEntityToolInteraction();
    void DeleteSelection();

    // Milestone 4: entity I/O, helpers, compile
    void RenderEntityLinks(Viewport& vp);
    void RenderTrajectoryArcs(Viewport& vp);
    void RenderLaserBeams(Viewport& vp);
    void RenderFunnelBridgePreviews(Viewport& vp);
    void RenderPointfileLeaks(Viewport& vp);
    void RenderCordonBounds(Viewport& vp);
    void RenderCompileDialog();
    void CompleteCompileIfReady();
    void OpenCompileDialog();
    void PlaceEntityAt(const glm::vec3& origin, const std::string& className);
    uint32_t AddEntity(const glm::vec3& origin, const std::string& className);
    bool EnsureFaithPlateAssembly(uint32_t triggerId, bool enablePlayerAndPhysics = false);
    void RemoveEntity(uint32_t id);
    // Change an existing placed entity's class (e.g. blank -> door) and
    // re-initialize its keyvalues from the FGD. Used by the blank entity
    // workflow: place a blank, then pick a class in the properties panel.
    void ChangeEntityClass(uint32_t id, const std::string& newClass);
    void HandleCompileKey(const SDL_Keysym& key);

    // Transform gizmo mode: translate (move) or rotate (spin around an axis)
    enum class GizmoMode { Translate, Rotate, Scale };
    // Transform gizmo (translate + rotate) -- Milestone 2
    enum class GizmoAxis { None, X, Y, Z, Uniform };
    bool UpdateGizmoInteraction();
    void MoveBrushTo(uint32_t id, const glm::vec3& center);
    void MoveEntityTo(uint32_t id, const glm::vec3& pos);
    void RotateBrush(uint32_t id, const glm::vec3& center, GizmoAxis axis, float angleDeg);
    void RotateEntity(uint32_t id, GizmoAxis axis, float angleDeg);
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

    // First-launch / default map state
    std::filesystem::path settingsPath_;
    bool firstLaunch_ = true;

    bool running_ = true;
    EditorMode editorMode_ = EditorMode::Beginner;
    GizmoMode gizmoMode_ = GizmoMode::Translate;
    bool rotationSnap_ = true;
    bool connectionGraphOpen_ = false;
    bool settingsWindowOpen_ = false;
    int settingsCategory_ = 0;
    char mcpTestStatus_[256] = "Not tested";
    bool mcpServerEnabled_ = true;
    int mcpServerPort_ = 8765;
    char mcpServerStatus_[256] = "Starting";
    char mcpRegistrationStatus_[384] = "Not registered";

    std::vector<Brush> brushes_;
    UndoStack undoStack_{256};
    Selection selection_;

    // Selected brush id (for gizmo / transform)
    uint32_t selectedBrushId_ = 0;

    // Transform gizmo state (translate + rotate)
    struct GizmoState {
        std::vector<Plane> originalPlanes;
        GizmoAxis active = GizmoAxis::None;
        bool dragging = false;
        uint32_t targetId = 0;
        bool isBrush = false;
        Viewport::Type view = Viewport::Type::Perspective3D;
        glm::vec3 origin = glm::vec3(0.f);       // object origin / pivot at drag start
        glm::vec2 dragStartScreen = glm::vec2(0.f);
        glm::vec3 offset = glm::vec3(0.f);        // accumulated translation (Translate mode)
                                                  // or rotation angles in degrees (Rotate mode)
    };
    GizmoState gizmo_;

    // Four viewports: TL=3D, TR=Top, BL=Front, BR=Side
    std::unique_ptr<Viewport> vp3D_;
    std::unique_ptr<Viewport> vpTop_;
    std::unique_ptr<Viewport> vpFront_;
    std::unique_ptr<Viewport> vpSide_;

    // Dock node IDs (cached so Tools/Sidebar stay pinned left/right every frame)
    ImGuiID dockLeft_ = 0;
    ImGuiID dockRight_ = 0;
    ImGuiID dock3D_ = 0;
    ImGuiID dockTop_ = 0;
    ImGuiID dockFront_ = 0;
    ImGuiID dockSide_ = 0;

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
    bool vertexUndoPushed_ = false;
    Brush vertexUndoBrush_;

    // --- Portal 2 assets (Milestone 3) ---
    std::filesystem::path portal2Dir_;         // auto-detected or manually set
    VPKMount vpkMount_;                        // mounted pak01_dir.vpk
    VPKMount dlcVpk_;                          // Portal 2 DLC assets (reflection cube model/materials)
    FGDDocument fgdDoc_;                       // parsed portal2.fgd
    bool fgdLoaded_ = false;
    bool texturesLoaded_ = false;
    char manualSteamPath_[512] = "";           // manual Steam path input
    std::vector<VPKTexture> textureList_;      // textures from VPK
    std::string selectedTexture_;              // currently selected texture
    std::string selectedEntityClass_;          // currently selected entity class
    uint32_t selectedEntityId_ = 0;            // currently selected placed entity (for properties)
    bool entityPropertiesRequested_ = false;
    bool entitySmartEdit_ = true;              // SmartEdit (Beginner) vs Raw KeyValues (Advanced)

    // Texture decoding cache (name -> GL texture, 0 = failed/missing)
    std::unordered_map<std::string, unsigned int> glTextures_;
    std::unordered_map<std::string, std::pair<int, int>> textureDims_;
    bool textureApplierOpen_ = false;
    char textureFilter_[64] = "";
    int applyFaceSel_ = 0;                     // 0 = all faces, 1..6 = specific face
    char assetTexFilter_[64] = "";
    char assetEntityFilter_[64] = "";
    std::string textureStatus_;

    // Beginner/entity placement mode
    PlacementState placement_;
    glm::vec3 placementPos_ = glm::vec3(0.f);
    Viewport::Type placementView_ = Viewport::Type::TopXY;
    bool hasPlacementPos_ = false;
    int gridSnap_ = 16;
    float blockThickness_ = 128.f;
    bool snapEntitiesToTopSurface_ = true;
    bool prevLeftDown_ = false;
    bool prevRightDown_ = false;

    // Per-entity raw keyvalue storage (key -> value)
    std::map<uint32_t, std::vector<std::pair<std::string, std::string>>> entityKeyValues_;

    struct CachedStudioModel {
        bool attempted = false;
        AABB hitboxBounds;
        struct Mesh { std::vector<uint32_t> indices; std::string textureName; std::vector<std::string> skinTextureNames; };
        struct Pose { std::vector<glm::vec3> positions; std::vector<glm::vec4> rotations; };
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<glm::vec2> texcoords;
        std::vector<std::array<float, 3>> boneWeights;
        std::vector<std::array<int8_t, 3>> vertexBones;
        std::vector<int> boneParents;
        std::vector<glm::mat4> poseToBone;
        std::unordered_map<std::string, Pose> poses;
        std::vector<Mesh> meshes;
    };
    std::unordered_map<std::string, CachedStudioModel> studioModelCache_;
    AABB EntityLocalBounds(const PlacedEntity& ent) const;

    // --- Placed entities (Milestone 4) ---
    std::vector<PlacedEntity> entities_;
    EntityIO entityIO_;

    // Entity link drag-to-connect state (Beginner mode)
    uint32_t linkSourceId_ = 0;
    bool linkDragging_ = false;
    glm::vec2 linkStartScreen_ = glm::vec2(0.f);
    Viewport::Type linkView_ = Viewport::Type::Perspective3D;

    uint32_t nextBrushId_ = 1;

    // --- MCP live editor bridge ---
    void ProcessMCPRequests();
    std::string HandleMCPTool(const std::string& tool, const std::string& argsJson);
    struct MCPPendingRequest {
        std::string tool;
        std::string argsJson;
        std::promise<std::string> promise;
    };
    std::mutex mcpQueueMutex_;
    std::deque<std::shared_ptr<MCPPendingRequest>> mcpQueue_;
    std::atomic<bool> mcpShuttingDown_{false};

    // --- Compile / Run Map (Milestone 4) ---
    MapCompiler mapCompiler_;
    std::future<std::vector<CompileResult>> compileTask_;
    bool compileDialogOpen_ = false;
    bool compiling_ = false;
    std::filesystem::path activeCompileGameDir_;
    std::filesystem::path compileWorkDir_;
    std::string activeCompileMapName_;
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
    char filePath_[512] = "untitled.vmf";
    std::filesystem::path currentMapPath_;
    std::string mapStatus_ = "New map";
    enum class PendingMapAction { None, New, Open };
    PendingMapAction pendingMapAction_ = PendingMapAction::None;
    std::filesystem::path pendingOpenPath_;
    bool replaceMapPrompt_ = false;
};
