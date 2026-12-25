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

    // Call once per frame: resizes FBO if content region changed, then renders.
    void Begin();
    void End();
    void RenderUI();

    Type type() const { return type_; }
    DrawMode drawMode() const { return drawMode_; }
    void setDrawMode(DrawMode m) { drawMode_ = m; }
    GLuint fboTexture() const { return fboTex_; }
    ViewportSize size() const { return lastSize_; }

    // Camera state
    glm::vec3 eye = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 target = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 up = glm::vec3(0.f, 0.f, 1.f);
    float fov = 60.f;
    float orthoSize = 256.f;

    // Last frame's view / projection matrices (for gizmo screen-space math)
    glm::mat4 view = glm::mat4(1.f);
    glm::mat4 proj = glm::mat4(1.f);

    // 3D fly controls
    float yaw = 0.f;
    float pitch = 0.f;

    // Access the last-computed matrices (used for gizmo screen-space projection)
    const glm::mat4& GetViewMatrix() const { return view; }
    const glm::mat4& GetProjMatrix() const { return proj; }

private:
    Type type_;
    const char* name_;
    DrawMode drawMode_ = DrawMode::Textured;

    GLuint fbo_ = 0;
    GLuint fboTex_ = 0;
    GLuint fboDepth_ = 0;
    ViewportSize lastSize_;

    void RebuildFBO(int w, int h);
    void DrawGrid();
    void DrawAxes();
    void DrawPerspective3D();
    void Draw2DOrtho();
};
