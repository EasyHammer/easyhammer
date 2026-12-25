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

    // Camera state
    glm::vec3 eye = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 target = glm::vec3(0.f, 0.f, 0.f);
    glm::vec3 up = glm::vec3(0.f, 0.f, 1.f);
    float fov = 60.f;
    float orthoSize = 256.f;

    // 3D fly controls
    float yaw = 0.f;
    float pitch = 0.f;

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
