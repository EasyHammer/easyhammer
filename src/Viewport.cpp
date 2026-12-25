#include "EasyHammer/Viewport.h"

#include <SDL2/SDL.h>
#include <imgui.h>

#include "EasyHammer/GLLoader.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>

// Hammer dark charcoal #1E1E1E
static const ImVec4 kBgColor{0.118f, 0.118f, 0.118f, 1.0f};
// #141414 2D grids
static const ImVec4 kGridColor{0.078f, 0.078f, 0.078f, 1.0f};
// RGB X/Y/Z axes
static const glm::vec3 kAxisX{1.f, 0.f, 0.f};
static const glm::vec3 kAxisY{0.f, 1.f, 0.f};
static const glm::vec3 kAxisZ{0.f, 0.f, 1.f};

static GLuint CreateQuadVAO() {
    static GLuint vao = 0;
    if (vao == 0) {
        float verts[] = {
            -1.f, -1.f, 0.f, 0.f, 1.f,
             1.f, -1.f, 0.f, 1.f, 1.f,
             1.f,  1.f, 0.f, 1.f, 0.f,
            -1.f,  1.f, 0.f, 0.f, 0.f,
        };
        unsigned int idx[] = {0, 1, 2, 2, 3, 0};
        GLuint vbo, ebo;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
        glBindVertexArray(0);
    }
    return vao;
}

Viewport::Viewport(Type type, const char* name)
    : type_(type), name_(name) {}

Viewport::~Viewport() {
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (fboTex_) glDeleteTextures(1, &fboTex_);
    if (fboDepth_) glDeleteRenderbuffers(1, &fboDepth_);
}

void Viewport::RebuildFBO(int w, int h) {
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    if (w == lastSize_.width && h == lastSize_.height) return;

    lastSize_.width = w;
    lastSize_.height = h;

    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (fboTex_) glDeleteTextures(1, &fboTex_);
    if (fboDepth_) glDeleteRenderbuffers(1, &fboDepth_);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);

    glGenTextures(1, &fboTex_);
    glBindTexture(GL_TEXTURE_2D, fboTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex_, 0);

    glGenRenderbuffers(1, &fboDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, fboDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fboDepth_);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        // fall back to default framebuffer
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

void Viewport::Begin() {
    // Resize strictly on content region availability changes.
    // The caller (RenderUI) queries ImGui::GetContentRegionAvail() before calling Begin.
}

void Viewport::End() {
    // No-op here; FBO binding handled in RenderUI.
}

void Viewport::DrawGrid() {
    // Draw a floor grid in 2D orthographic / top-down space
    const float step = 16.f;
    const float half = 512.f;
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    glBegin(GL_LINES);
    glColor4f(kGridColor.x, kGridColor.y, kGridColor.z, kGridColor.w);
    for (float i = -half; i <= half; i += step) {
        glVertex3f(i, -half, 0.f); glVertex3f(i, half, 0.f);
        glVertex3f(-half, i, 0.f); glVertex3f(half, i, 0.f);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::DrawAxes() {
    glDisable(GL_DEPTH_TEST);
    glLineWidth(2.f);
    glBegin(GL_LINES);
    // X axis - red
    glColor3f(kAxisX.x, kAxisX.y, kAxisX.z);
    glVertex3f(0.f, 0.f, 0.f); glVertex3f(64.f, 0.f, 0.f);
    // Y axis - green
    glColor3f(kAxisY.x, kAxisY.y, kAxisY.z);
    glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 64.f, 0.f);
    // Z axis - blue
    glColor3f(kAxisZ.x, kAxisZ.y, kAxisZ.z);
    glVertex3f(0.f, 0.f, 0.f); glVertex3f(0.f, 0.f, 64.f);
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::DrawPerspective3D() {
    glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glm::mat4 proj = glm::perspective(glm::radians(fov),
                                      (float)lastSize_.width / (float)lastSize_.height,
                                      0.1f, 4096.f);
    glm::mat4 view = glm::lookAt(eye, target, up);

    // Draw axes at origin
    DrawAxes();

    // Draw a simple wireframe cube placeholder (world geometry comes in Milestone 2)
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    glBegin(GL_LINES);
    glColor3f(0.4f, 0.4f, 0.4f);
    const float s = 64.f;
    float c[8][3] = {
        {-s,-s,-s},{ s,-s,-s},{ s, s,-s},{-s, s,-s},
        {-s,-s, s},{ s,-s, s},{ s, s, s},{-s, s, s},
    };
    int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7},
    };
    for (auto& e : edges) {
        glVertex3fv(c[e[0]]); glVertex3fv(c[e[1]]);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);

    // Draw floor grid aligned to camera
    glm::mat4 model = glm::mat4(1.f);
    // Simple grid on Z=0 plane
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.f);
    glBegin(GL_LINES);
    glColor4f(kGridColor.x, kGridColor.y, kGridColor.z, 0.5f);
    const float gstep = 32.f;
    const float ghalf = 512.f;
    for (float i = -ghalf; i <= ghalf; i += gstep) {
        glVertex3f(i, -ghalf, 0.f); glVertex3f(i, ghalf, 0.f);
        glVertex3f(-ghalf, i, 0.f); glVertex3f(ghalf, i, 0.f);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::Draw2DOrtho() {
    glClearColor(kBgColor.x, kBgColor.y, kBgColor.z, kBgColor.w);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    // Build an orthographic projection matching the viewport type
    float half = orthoSize * 0.5f;
    glm::mat4 proj;
    if (type_ == Type::TopXY) {
        proj = glm::ortho(-half, half, -half, half, -1.f, 1.f);
        // camera looks down -Z; X right, Y up on screen
    } else if (type_ == Type::FrontYZ) {
        proj = glm::ortho(-half, half, -half, half, -1.f, 1.f);
        // Y right? Front view: X right on screen, Z up
    } else { // SideXZ
        proj = glm::ortho(-half, half, -half, half, -1.f, 1.f);
    }

    glm::mat4 view = glm::lookAt(eye, target, up);

    DrawGrid();
    DrawAxes();

    // Placeholder brush outline (world brushes in Milestone 2)
    glLineWidth(1.f);
    glBegin(GL_LINES);
    glColor3f(0.6f, 0.6f, 0.6f);
    const float s = 64.f;
    // draw a square centered on origin in the view plane
    glVertex3f(-s,-s,0.f); glVertex3f( s,-s,0.f);
    glVertex3f( s,-s,0.f); glVertex3f( s, s,0.f);
    glVertex3f( s, s,0.f); glVertex3f(-s, s,0.f);
    glVertex3f(-s, s,0.f); glVertex3f(-s,-s,0.f);
    glEnd();

    glEnable(GL_DEPTH_TEST);
}

void Viewport::RenderUI() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.f, 4.f));  // 4px padding
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);             // 1px border
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);               // 0px rounding
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.f);

    ImVec4 col = ImVec4(0.118f, 0.118f, 0.118f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, col);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, col);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.3f, 0.3f, 0.3f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.2f, 0.2f, 0.2f, 1.0f));

    ImGui::Begin(name_, nullptr,
                 ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse);

    ImVec2 avail = ImGui::GetContentRegionAvail();
    int w = (int)avail.x;
    int h = (int)avail.y;

    // Rebuild FBO strictly on content-region size changes
    RebuildFBO(w, h);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, w, h);

    if (type_ == Type::Perspective3D) {
        DrawPerspective3D();
    } else {
        Draw2DOrtho();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, (int)ImGui::GetIO().DisplaySize.x, (int)ImGui::GetIO().DisplaySize.y);

    // Show the FBO texture inside the viewport window (flipped vertically for ImGui)
    ImGui::Image((ImTextureID)(intptr_t)fboTex_, avail, ImVec2(0, 1), ImVec2(1, 0));

    // Viewport controls: draw mode selector
    if (type_ == Type::Perspective3D) {
        const char* modes[3] = {"Textured", "Shaded", "Wireframe"};
        int cur = (int)drawMode_;
        if (ImGui::BeginCombo("##drawmode", modes[cur])) {
            for (int i = 0; i < 3; ++i) {
                bool selected = (cur == i);
                if (ImGui::Selectable(modes[i], selected)) {
                    cur = i;
                    drawMode_ = (DrawMode)cur;
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();
    ImGui::PopStyleColor();

    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar();
}
