#pragma once

#include <SDL2/SDL.h>
#include "EasyHammer/GLLoader.h"
#include <imgui.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <string>
#include <vector>
#include <memory>
#include <array>
#include <functional>

// Global editor mode: Beginner vs Advanced. Persists map state across toggles.
enum class EditorMode { Beginner, Advanced };

struct ViewportSize {
    int width = 0;
    int height = 0;
};

// A single Hammer-style viewport rendered to an offscreen FBO.
// Resized strictly on ImGui::GetContentRegionAvail() changes.
class Viewport {
public:
    enum class Type { Perspective3D, TopXY, FrontYZ, SideXZ };
    enum class DrawMode { Textured, Shaded, Wireframe };

    Viewport(Type type, const char* name);
    ~Viewport();

    // Renders the viewport into its FBO (grid + axes + optional scene callback)
    // and displays it inside the current ImGui window.  overlayDraw runs inside
    // the viewport window after the image, so labels stay below floating windows.
    void RenderUI(const std::function<void(Viewport&)>& sceneDraw = {},
                  const std::function<void(Viewport&)>& overlayDraw = {});

    // Render this viewport offscreen at an arbitrary size and read back
    // top-down RGBA8 pixels. Used by the MCP screenshot tool for AI visual
    // inspection without disturbing the interactive UI layout.
    bool RenderToPixels(int width, int height,
                        const std::function<void(Viewport&)>& sceneDraw,
                        std::vector<unsigned char>& rgba);

    Type type() const { return type_; }
    DrawMode drawMode() const { return drawMode_; }
    void setDrawMode(DrawMode m) { drawMode_ = m; }
    GLuint fboTexture() const { return fboTex_; }
    ViewportSize size() const { return lastSize_; }

    // Content rectangle in ImGui screen coordinates (updated every frame)
    ImVec2 screenPos() const { return screenPos_; }
    ImVec2 contentSize() const { return contentSize_; }
    bool hovered() const { return hovered_; }

    // Camera state
    glm::vec3 eye = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 target = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 up = glm::vec3(0.f, 0.f, 1.f);
    float fov = 60.f;
    float orthoSize = 512.f;  // world units visible vertically in 2D views

    // Toggles (set by App from View menu)
    bool showGrid = true;
    bool showAxes = true;
    float gridSize = 16.f;

    // Last frame's view / projection matrices
    glm::mat4 view = glm::mat4(1.f);
    glm::mat4 proj = glm::mat4(1.f);

    // 3D fly controls
    float yaw = 0.f;
    float pitch = 0.f;

    const glm::mat4& GetViewMatrix() const { return view; }
    const glm::mat4& GetProjMatrix() const { return proj; }

    // 2D navigation (pan by local pixel delta, zoom by wheel steps)
    // pan is the in-plane centre of the 2D view:
    //   Top  = (x, y), Front = (y, z), Side = (x, z).
    glm::vec2 pan = glm::vec2(0.f, 0.f);
    void PanByPixels(float dx, float dy);
    void ZoomBy(float wheel);
    void ZoomAt(const glm::vec2& localMouse, float wheel);

    // World point -> viewport-local pixel coordinates
    glm::vec2 ProjectLocal(const glm::vec3& world) const;

private:
    Type type_;
    const char* name_;
    DrawMode drawMode_ = DrawMode::Textured;

    GLuint fbo_ = 0;
    GLuint fboTex_ = 0;
    GLuint fboDepth_ = 0;
    ViewportSize lastSize_;
    ImVec2 screenPos_{0.f, 0.f};
    ImVec2 contentSize_{0.f, 0.f};
    bool hovered_ = false;

    void RebuildFBO(int w, int h);
    void Setup3DMatrices();
    void Setup2DMatrices();
    void DrawGrid3D();
    void DrawGrid2D();
    void DrawAxes();
    void DrawPerspective3D();
    void Draw2DOrtho();
    void HandleInput();
};
